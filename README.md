# ESP32 OLED & Touch Sensor Hardware Test

A straightforward bring-up diagnostic sketch for testing a fresh ESP32 + I2C OLED + capacitive touch sensor setup. It scans the I2C bus, detects your OLED address, lets you visually compare `SH1106` (`1.3"`) vs `SSD1306` (`0.96"`) drivers, and counts touch events with debouncing.

## What It Checks
- Scans the I2C bus (`SDA = GPIO 21`, `SCL = GPIO 22`) and reports the detected address (typically `0x3C`) over Serial.
- Cycles between `SH1106` and `SSD1306` U8g2 drivers so you can immediately tell which controller your screen actually uses (no more shifted 2-pixel column guesswork).
- Reads the active-HIGH touch sensor on `GPIO 27`, tracks baseline vs pressed state, and displays a live touch counter on the OLED.

## Wiring

| Component | Pin | ESP32 Pin |
| :--- | :--- | :--- |
| **OLED** | `VCC` | `3.3V` |
| **OLED** | `GND` | `GND` |
| **OLED** | `SDA` | `GPIO 21` |
| **OLED** | `SCL` | `GPIO 22` |
| **Touch Sensor** | `VCC` | `3.3V` |
| **Touch Sensor** | `GND` | `GND` |
| **Touch Sensor** | `DO` | `GPIO 27` |

## Library Dependencies
- `U8g2` (by olikraus)

## Build & Upload

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

Open the Serial Monitor at `115200` baud to see the I2C scan results and touch logs.
