#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

// Default wiring from hardware notes
static constexpr int OLED_SDA_PIN = 21;
static constexpr int OLED_SCL_PIN = 22;
static constexpr int TOUCH_DO_PIN = 27;

// Instantiate both common 1.3" / 0.96" I2C OLED drivers to test visually
U8G2_SH1106_128X64_NONAME_F_HW_I2C displaySH1106(U8G2_R0, U8X8_PIN_NONE);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C displaySSD1306(U8G2_R0, U8X8_PIN_NONE);

enum DriverMode {
  MODE_SH1106 = 0,
  MODE_SSD1306 = 1
};

bool oledFound = false;
uint8_t detectedI2CAddr = 0x3C;
int detectedSda = OLED_SDA_PIN;
int detectedScl = OLED_SCL_PIN;

DriverMode activeMode = MODE_SH1106;
bool autoCycleMode = true;
unsigned long lastModeSwitchMs = 0;
unsigned long lastDrawMs = 0;

int baselineTouchState = LOW;
int lastTouchState = LOW;
unsigned long touchCount = 0;
unsigned long lastDebounceMs = 0;
static constexpr unsigned long DEBOUNCE_MS = 40;

U8G2* getActiveDisplay() {
  return (activeMode == MODE_SH1106) ? static_cast<U8G2*>(&displaySH1106)
                                     : static_cast<U8G2*>(&displaySSD1306);
}

void applyDriverMode(DriverMode mode) {
  activeMode = mode;
  if (!oledFound) return;
  U8G2* disp = getActiveDisplay();
  disp->initDisplay();
  disp->setPowerSave(0);
  Serial.print(F("[OLED] Switched test driver to: "));
  Serial.println(activeMode == MODE_SH1106 ? F("SH1106 (common on 1.3\" OLED)")
                                           : F("SSD1306 (common on 0.96\" OLED)"));
}

bool scanI2CBus(int sda, int scl, uint8_t& firstOledAddr) {
  Wire.end();
  Wire.begin(sda, scl);
  delay(50);

  Serial.print(F("[I2C] Scanning SDA=GPIO"));
  Serial.print(sda);
  Serial.print(F(" SCL=GPIO"));
  Serial.println(scl);

  int foundCount = 0;
  firstOledAddr = 0;

  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      foundCount++;
      Serial.print(F("  -> Found I2C device at 0x"));
      if (addr < 16) Serial.print('0');
      Serial.print(addr, HEX);
      if (addr == 0x3C || addr == 0x3D) {
        Serial.print(F(" (OLED candidate)"));
        if (firstOledAddr == 0) firstOledAddr = addr;
      }
      Serial.println();
    }
  }

  if (foundCount == 0) {
    Serial.println(F("  -> No I2C devices found on these pins."));
  }
  return firstOledAddr != 0;
}

void renderDiagnosticScreen(int currentPinVal, bool isTouched) {
  if (!oledFound) return;

  U8G2* disp = getActiveDisplay();
  disp->clearBuffer();

  // Outer 1-pixel frame helps immediately verify SH1106 vs SSD1306 alignment
  disp->drawFrame(0, 0, 128, 64);

  disp->setFont(u8g2_font_6x10_tf);
  disp->setCursor(6, 13);
  disp->print(activeMode == MODE_SH1106 ? F("DRV: SH1106") : F("DRV: SSD1306"));
  disp->setCursor(86, 13);
  disp->print(F("0x"));
  disp->print(detectedI2CAddr, HEX);

  disp->drawHLine(2, 17, 124);

  disp->setCursor(6, 30);
  disp->print(F("TOUCH(G27): "));
  disp->print(isTouched ? F("TOUCHED!") : F("IDLE"));

  disp->setCursor(6, 43);
  disp->print(F("RAW PIN="));
  disp->print(currentPinVal);
  disp->print(F(" CNT="));
  disp->print(touchCount);

  disp->setFont(u8g2_font_5x7_tf);
  disp->setCursor(6, 58);
  disp->print(autoCycleMode ? F("Clean border = right driver")
                            : F("Driver locked via Serial"));

  disp->sendBuffer();
}

void setup() {
  Serial.begin(115200);
  delay(800);

  Serial.println();
  Serial.println(F("========================================="));
  Serial.println(F(" ESP32 OLED + Touch Diagnostic Firmware"));
  Serial.println(F("========================================="));

  // Sample touch sensor baseline at boot
  pinMode(TOUCH_DO_PIN, INPUT);
  delay(100);
  int highCount = 0;
  for (int i = 0; i < 10; i++) {
    if (digitalRead(TOUCH_DO_PIN) == HIGH) highCount++;
    delay(10);
  }
  baselineTouchState = (highCount >= 5) ? HIGH : LOW;
  lastTouchState = baselineTouchState;

  Serial.print(F("[TOUCH] GPIO"));
  Serial.print(TOUCH_DO_PIN);
  Serial.print(F(" idle baseline = "));
  Serial.println(baselineTouchState == HIGH ? F("HIGH (active-LOW trigger expected)")
                                            : F("LOW (active-HIGH trigger expected)"));

  // Scan primary I2C pins (21, 22); if nothing found, also test swapped (22, 21)
  uint8_t addr = 0;
  if (scanI2CBus(OLED_SDA_PIN, OLED_SCL_PIN, addr)) {
    oledFound = true;
    detectedI2CAddr = addr;
    detectedSda = OLED_SDA_PIN;
    detectedScl = OLED_SCL_PIN;
  } else if (scanI2CBus(OLED_SCL_PIN, OLED_SDA_PIN, addr)) {
    oledFound = true;
    detectedI2CAddr = addr;
    detectedSda = OLED_SCL_PIN;
    detectedScl = OLED_SDA_PIN;
    Serial.println(F("[WARN] OLED responded with SDA/SCL swapped (22/21)!"));
  }

  if (oledFound) {
    Wire.begin(detectedSda, detectedScl);
    displaySH1106.setI2CAddress(detectedI2CAddr << 1);
    displaySSD1306.setI2CAddress(detectedI2CAddr << 1);
    displaySH1106.begin();
    displaySSD1306.begin();
    applyDriverMode(MODE_SH1106);
    lastModeSwitchMs = millis();

    Serial.println(F("[INFO] Auto-cycling SH1106 <-> SSD1306 every 6s."));
    Serial.println(F("[INFO] Serial commands: '1'=SH1106, '2'=SSD1306, 'a'=auto-cycle"));
  } else {
    Serial.println(F("[ERR] No OLED detected at 0x3C or 0x3D. Check VCC/GND/SDA/SCL wiring."));
  }
}

void loop() {
  unsigned long now = millis();

  // Check Serial commands to lock or cycle driver mode
  while (Serial.available() > 0) {
    char cmd = static_cast<char>(Serial.read());
    if (cmd == '1') {
      autoCycleMode = false;
      applyDriverMode(MODE_SH1106);
    } else if (cmd == '2') {
      autoCycleMode = false;
      applyDriverMode(MODE_SSD1306);
    } else if (cmd == 'a' || cmd == 'A') {
      autoCycleMode = true;
      lastModeSwitchMs = now;
      Serial.println(F("[OLED] Auto-cycle enabled."));
    }
  }

  // Auto-cycle every 6s so user can visually spot SH1106 vs SSD1306
  if (oledFound && autoCycleMode && (now - lastModeSwitchMs >= 6000)) {
    lastModeSwitchMs = now;
    applyDriverMode(activeMode == MODE_SH1106 ? MODE_SSD1306 : MODE_SH1106);
  }

  // Monitor touch sensor on GPIO 27 with debounce
  int rawVal = digitalRead(TOUCH_DO_PIN);
  if (rawVal != lastTouchState && (now - lastDebounceMs >= DEBOUNCE_MS)) {
    lastDebounceMs = now;
    lastTouchState = rawVal;
    bool isTouched = (rawVal != baselineTouchState);
    if (isTouched) {
      touchCount++;
      Serial.print(F("[TOUCH] TOUCHED! count="));
      Serial.print(touchCount);
      Serial.print(F(" raw="));
      Serial.println(rawVal);
    } else {
      Serial.print(F("[TOUCH] RELEASED raw="));
      Serial.println(rawVal);
    }
    renderDiagnosticScreen(rawVal, isTouched);
    lastDrawMs = now;
  }

  // Periodic OLED + Serial heartbeat
  if (now - lastDrawMs >= 500) {
    lastDrawMs = now;
    bool isTouched = (lastTouchState != baselineTouchState);
    renderDiagnosticScreen(lastTouchState, isTouched);
  }
}
