# Smart Sub-Metering System for Slab-Aware Fair Electricity

ESP32-based smart AC energy sub-metering prototype using **Peacefair PZEM-004T-100A (V4.0)** with a **100A Closed CT**, **0.96" I2C White OLED display (`JMD0.96D-1`)**, **Wi-Fi Captive Portal provisioning**, and **GitHub-backed OTA auto-updates**.

![Live OLED Sub-Meter Reading](docs/images/oled-live-reading.jpg)

---

## Features Implemented

- **Live AC Energy Metering:** Reads Voltage, Current, Active Power, Energy (kWh), Frequency, and Power Factor from PZEM-004T V4.0 over UART2 (`9600 bps`, Modbus-RTU).
- **0.96" I2C OLED Display:** Auto-detects I2C address (`0x3C` / `0x3D`) and displays live telemetry, Wi-Fi IP address, Hotspot setup instructions, and live OTA flash progress bar.
- **Wi-Fi Captive Portal Provisioning:**
  - Automatically connects to saved Wi-Fi (stored in ESP32 NVS `Preferences`).
  - If no Wi-Fi is saved or connection fails within 12 seconds, opens hotspot **`SmartSubMeter-Setup`** (`http://192.168.4.1`) with nearby Wi-Fi scan and password entry.
  - Hold ESP32 `BOOT` (`GPIO 0`) for 3 seconds or click **Change / Reset Wi-Fi** on the dashboard to reconfigure anytime.
- **GitHub OTA Firmware Auto-Update:**
  - **GitHub Actions CI** (`.github/workflows/build-ota-firmware.yml`) automatically compiles `firmware/smart_submeter` on every push/edit to `main` and publishes `firmware.bin` + `version.json` to the `ota-release` branch.
  - **One-Click Dashboard Update:** Click **Check GitHub** or **Update Latest Firmware** from `http://<ESP32_IP>/` to download and flash the latest release over HTTPS (with OLED progress bar).
  - **Scheduled Auto-Updates:** Configurable right from the dashboard — **Every 1 Day (default)**, **Every 7 Days**, **Every 1 Month (30d)**, or **Manual Only**, with an **Auto-Install** toggle saved in NVS.

---

## Repository Structure

```text
.
├── .github/workflows/
│   └── build-ota-firmware.yml         # Auto-builds & publishes OTA binary on push to main
├── README.md
├── docs/
│   ├── hardware-setup.md              # Full wiring guide, pinouts, safety notes & photos
│   └── images/                        # PCB, OLED, and benchtop verification photos
└── firmware/
    ├── smart_submeter/
    │   └── smart_submeter.ino         # Main firmware (PZEM + OLED + Captive Portal + GitHub OTA)
    └── pzem_oled_test/
        └── pzem_oled_test.ino         # Minimal bench test sketch (PZEM + OLED only)
```

---

## Quick Wiring Summary (ESP32 DevKit)

### PZEM-004T-100A (V4.0) ↔ ESP32
| PZEM-004T Pin | Wire Color (Bench) | ESP32 Pin |
| :--- | :--- | :--- |
| `VCC` (`3.3–5.0V`) | Light Grey / Purple | `3V3` or `VIN` |
| `GND` | Black | `GND` |
| `TX` | Green | `GPIO 16` (`RX2`) |
| `RX` | White | `GPIO 17` (`TX2`) |

### 0.96" I2C OLED (`JMD0.96D-1`) ↔ ESP32
| OLED Pin | ESP32 Pin |
| :--- | :--- |
| `GND` | `GND` |
| `VCC` | `3V3` |
| `SCL` | `GPIO 22` |
| `SDA` | `GPIO 21` |

See [docs/hardware-setup.md](docs/hardware-setup.md) for AC mains terminal layout, Closed CT single-wire rules, safety precautions, and hardware photos.

---

## Initial USB Flash (`arduino-cli`)

After flashing once over USB with `PartitionScheme=min_spiffs` (dual 1.9 MB OTA slots), all future firmware updates can be done wirelessly over GitHub OTA!

```bash
arduino-cli lib install "PZEM004Tv30" "Adafruit SSD1306" "Adafruit GFX Library"

arduino-cli compile --upload \
  -p /dev/cu.wchusbserial110 \
  --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs,UploadSpeed=115200 \
  firmware/smart_submeter
```

> **Note:** On CH340 USB-to-serial ESP32 boards (`/dev/cu.wchusbserial*` on macOS), flashing at `115200` baud avoids serial corruption seen at `921600`.
