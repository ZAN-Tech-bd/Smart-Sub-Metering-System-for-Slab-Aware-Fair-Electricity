# Smart Sub-Metering System for Slab-Aware Fair Electricity

[![Platform](https://img.shields.io/badge/Platform-ESP32-00979D?logo=espressif&logoColor=white)](firmware/smart_submeter/smart_submeter.ino)
[![Meter](https://img.shields.io/badge/Energy%20Meter-PZEM--004T%20V4.0%20(100A)-2ea44f)](docs/hardware-setup.md)
[![Display](https://img.shields.io/badge/Display-0.96%22%20I2C%20OLED-3b82f6)](docs/hardware-setup.md)
[![OTA](https://img.shields.io/badge/OTA-GitHub%20Actions%20CI%2FCD-24292e?logo=githubactions&logoColor=white)](.github/workflows/build-ota-firmware.yml)

An ESP32-based smart AC electricity sub-metering node built for **slab-aware fair electricity billing** in shared residential and multi-tenant environments. It combines real-time single-phase AC energy telemetry (**Peacefair PZEM-004T-100A V4.0**), a local **0.96" I2C OLED display**, zero-touch **Wi-Fi Captive Portal provisioning**, a **live web dashboard**, automated **GitHub-backed OTA firmware updates**, and a custom **3D-printed dual-chamber enclosure**.

---

## Prototype Showcase

| Assembled 3D-Printed Prototype | Live OLED Telemetry (IP + Load) |
| :---: | :---: |
| ![Assembled Prototype](docs/images/enclosure-assembled-live.jpg) | ![OLED Inside Enclosure](docs/images/enclosure-oled-closeup.jpg) |

### Live Web Dashboard & GitHub OTA Control Panel
![Smart Sub-Meter Web Dashboard](docs/images/web-dashboard-ota.png)

---

## System Architecture

```mermaid
flowchart LR
    AC["220–240V AC Mains + 100A Closed CT"] --> PZEM["PZEM-004T V4.0\n(Opto-Isolated Modbus-RTU)"]
    PZEM -->|"UART2 (GPIO16/17, 9600 bps)"| ESP["ESP32 DevKit\n(Dual 1.9MB OTA Slots)"]
    ESP -->|"I2C (GPIO21/22)"| OLED["0.96\" White OLED\n(Live Telemetry & OTA Progress)"]
    ESP <-->|"Wi-Fi STA / AP Captive Portal"| WEB["Phone / Browser\nLive Web Dashboard"]
    GH["GitHub main Branch"] -->|"GitHub Actions Auto-Build"| REL["ota-release Branch\n(firmware.bin + version.json)"]
    REL -->|"HTTPS OTA (Manual or Scheduled)"| ESP
```

---

## Key Features

- **Accurate AC Sub-Metering:** Measures Voltage (`80–260V AC`), Current (`0–100A` via Closed CT), Active Power (`W`), Accumulated Energy (`kWh`, retained across power outages), Frequency (`Hz`), and Power Factor (`PF`).
- **On-Device OLED Display:** Crisp `128×64` display (`JMD0.96D-1`) with automatic I2C address detection (`0x3C` / `0x3D`), displaying live IP address, electrical readings, Wi-Fi setup instructions, and real-time OTA flashing progress bars.
- **Zero-Touch Wi-Fi Provisioning (Captive Portal):**
  - Automatically reconnects to saved Wi-Fi credentials stored in ESP32 NVS (`Preferences`).
  - If unreachable for 12 seconds (or unconfigured), launches hotspot **`SmartSubMeter-Setup`** (`http://192.168.4.1`) with nearby network scanning and one-tap selection.
  - Reset Wi-Fi anytime from the web dashboard or by holding the ESP32 `BOOT` button (`GPIO 0`) for 3 seconds.
- **Automated GitHub OTA Firmware Updates:**
  - Every push or edit to `firmware/smart_submeter/` on `main` triggers **GitHub Actions** to compile and publish `firmware.bin` + `version.json` to the `ota-release` branch.
  - Update wirelessly via the dashboard's **Update Latest Firmware** button or configure automatic periodic checks (**Daily / Weekly / Monthly / Manual**) with optional **Auto-Install**.
- **Custom 3D-Printed Dual-Chamber Enclosure:** Designed in Fusion 360 (`96 × 67 × 50 mm`) with an internal `2 mm` AC/DC isolation divider wall and integrated OLED window ([SubMeter_Box_v1.stl](3D%20design/SubMeter_Box_v1.stl)).

---

## Repository Structure

```text
.
├── .github/
│   └── workflows/
│       └── build-ota-firmware.yml      # GitHub Actions CI: auto-builds & publishes OTA binaries
├── 3D design/
│   └── SubMeter_Box_v1.stl             # Custom Fusion 360 3D-printed enclosure (96×67×50 mm)
├── docs/
│   ├── hardware-setup.md               # Hardware specs, PCB pinouts, safety notes & enclosure photos
│   ├── wifi-ota-guide.md               # Wi-Fi Captive Portal, Dashboard API & GitHub OTA guide
│   └── images/                         # Benchtop, PCB, OLED, 3D enclosure & dashboard media
├── firmware/
│   ├── smart_submeter/
│   │   └── smart_submeter.ino          # Main production firmware (PZEM + OLED + Captive Portal + OTA)
│   └── pzem_oled_test/
│       └── pzem_oled_test.ino          # Minimal hardware bench-verification sketch
└── README.md
```

---

## Documentation Index

| Document | Contents |
| :--- | :--- |
| **[Hardware Setup & Enclosure Guide](docs/hardware-setup.md)** | PZEM-004T V4.0 AC/CT/TTL terminal verification, OLED wiring, safety checklist, Closed CT single-wire rule, and 3D-printed enclosure build photos |
| **[Wi-Fi Provisioning, Dashboard & OTA Guide](docs/wifi-ota-guide.md)** | Hotspot Captive Portal flow, Web Dashboard walkthrough, REST API endpoints, and GitHub Actions CI/CD OTA architecture |

---

## Quick Start

### 1. Hardware Wiring Summary
| Module | Module Pin | ESP32 DevKit Pin |
| :--- | :--- | :--- |
| **PZEM-004T V4.0** | `VCC` (`3.3–5.0V`), `GND` | `3V3` (or `VIN`), `GND` |
| **PZEM-004T V4.0** | `TX`, `RX` | `GPIO 16` (`RX2`), `GPIO 17` (`TX2`) |
| **0.96" I2C OLED** | `VCC`, `GND` | `3V3`, `GND` |
| **0.96" I2C OLED** | `SCL`, `SDA` | `GPIO 22`, `GPIO 21` |

> **Safety Reminder:** Always disconnect 220V AC mains before wiring the PZEM-004T, and pass **only one conductor (Live)** through the Closed CT ring. Full details in [docs/hardware-setup.md](docs/hardware-setup.md).

### 2. Initial USB Flash (`arduino-cli`)
Flash once over USB using the **`min_spiffs`** partition scheme (dual `1.9 MB` OTA partitions). All subsequent updates can be performed wirelessly via GitHub OTA.

```bash
arduino-cli lib install "PZEM004Tv30" "Adafruit SSD1306" "Adafruit GFX Library"

arduino-cli compile --upload \
  -p /dev/cu.wchusbserial110 \
  --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs,UploadSpeed=115200 \
  firmware/smart_submeter
```

> **macOS / CH340 Tip:** Using `UploadSpeed=115200` prevents serial framing errors encountered at `921600` baud on CH340 USB-UART adapters.

### 3. Connect Wi-Fi & Open Dashboard
1. On first boot (or when Wi-Fi is unavailable), connect your phone to hotspot **`SmartSubMeter-Setup`**.
2. Enter your Wi-Fi SSID and password in the captive portal (`http://192.168.4.1`) and click **Save & Connect**.
3. Read the assigned IP address from the top bar of the OLED display (e.g., `192.168.0.129`) and open `http://<ESP32_IP>/` in your browser.

---

## Project Roadmap

- [x] **Phase 1 — Hardware Bring-Up:** PZEM-004T V4.0 + ESP32 + 0.96" OLED live verification
- [x] **Phase 2 — 3D-Printed Enclosure:** Fusion 360 dual-chamber AC/DC housing printed & assembled
- [x] **Phase 3 — Connectivity & OTA:** Wi-Fi Captive Portal, Live Web Dashboard & GitHub Actions Auto-OTA
- [ ] **Phase 4 — Slab-Aware Billing Engine:** Bangladesh tiered tariff slab calculation & fair multi-tenant cost allocation
- [ ] **Phase 5 — Multi-Node Aggregation & Cloud Sync:** Multi-unit sub-meter telemetry aggregation and historical analytics
