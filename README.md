# Smart Sub-Metering System for Slab-Aware Fair Electricity

ESP32-based smart AC energy sub-metering prototype using **Peacefair PZEM-004T-100A (V4.0)** with a **100A Closed CT** and a **0.96" I2C White OLED display (`JMD0.96D-1`)**.

![Live OLED Sub-Meter Reading](docs/images/oled-live-reading.jpg)

---

## Current Milestone (Hardware Verification)

- [x] Verified **PZEM-004T-100A (V4.0)** AC voltage, current, active power, energy (kWh), frequency, and power factor readings over UART2 (`9600 bps`, Modbus-RTU).
- [x] Integrated **0.96" 128×64 I2C OLED (`JMD0.96D-1`)** with automatic I2C address detection (`0x3C` / `0x3D`) displaying live telemetry.
- [x] Resolved ESP32 Arduino Core `4.0.0` `Serial2` initialization ordering by constructing `PZEM004Tv30` inside `setup()`.

---

## Repository Structure

```text
.
├── README.md
├── docs/
│   ├── hardware-setup.md              # Full wiring guide, pinouts, safety notes & photos
│   └── images/
│       ├── pzem004t-v4-pcb-front.jpg  # PZEM-004T V4.0 top PCB & wiring
│       ├── pzem004t-v4-pcb-back.jpg   # PZEM-004T V4.0 back PCB & HV isolation slot
│       ├── bench-test-setup.jpg       # Benchtop ESP32 + PZEM + CT + load test
│       ├── oled-jmd096d1-front.jpg    # 0.96" OLED front pin labels
│       ├── oled-jmd096d1-back.jpg     # 0.96" OLED back PCB & I2C address pads
│       └── oled-live-reading.jpg      # Verified live display output
└── firmware/
    └── pzem_oled_test/
        └── pzem_oled_test.ino         # ESP32 + PZEM-004T + OLED verification sketch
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

See [docs/hardware-setup.md](docs/hardware-setup.md) for the AC mains terminal layout, Closed CT rules, safety precautions, and step-by-step hardware photos.

---

## Build & Upload (`arduino-cli`)

### Required Libraries
- `PZEM004Tv30` (Jakub Mandula)
- `Adafruit SSD1306`
- `Adafruit GFX Library`

```bash
arduino-cli lib install "PZEM004Tv30" "Adafruit SSD1306" "Adafruit GFX Library"
```

### Compile & Flash
> **Note:** On CH340 USB-to-serial ESP32 boards (`/dev/cu.wchusbserial*` on macOS), flashing at `115200` baud avoids serial corruption seen at `921600`.

```bash
arduino-cli compile --upload \
  -p /dev/cu.wchusbserial110 \
  --fqbn esp32:esp32:esp32:UploadSpeed=115200 \
  firmware/pzem_oled_test
```

### Verified Serial Output (`115200 baud`)
```text
[STATUS] OLED: OK | PZEM: OK
  V: 230.0 V | I: 0.000 A | P: 3.1 W | E: 0.003 kWh | F: 49.9 Hz | PF: 1.00
```
