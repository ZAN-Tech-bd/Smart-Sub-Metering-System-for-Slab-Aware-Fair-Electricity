# Hardware Setup, Wiring & 3D Enclosure Guide

This document provides complete hardware specifications, verified PCB terminal layouts, wiring tables, safety guidelines, benchtop verification notes, and 3D-printed enclosure assembly photos for the **Smart Sub-Metering System**.

> **HIGH-VOLTAGE SAFETY WARNING:** The AC input side of the PZEM-004T operates directly at **220V–240V AC mains**. Always unplug and verify mains power is disconnected before touching screw terminals, wires, or the bare PCB. Never touch the board while the red `D4` AC power LED is illuminated.

---

## 1. Bill of Materials (Core Node)

| Component | Model / Specification | Purpose |
| :--- | :--- | :--- |
| **Microcontroller** | ESP32 DevKit (`ESP32-D0WDQ6`, 4 MB Flash) | Wi-Fi, Web Dashboard, OTA & sensor orchestration |
| **Energy Meter** | Peacefair `PZEM-004T-100A (V4.0)` + 100A Closed CT | Single-phase AC voltage, current, power, kWh, Hz & PF |
| **Display** | 0.96" I2C White OLED (`JMD0.96D-1`, 128×64) | Local telemetry, IP address, hotspot & OTA progress |
| **Enclosure** | Custom 3D-Printed Housing ([SubMeter_Box_v1.stl](../3D%20design/SubMeter_Box_v1.stl)) | Dual-chamber AC/DC physical isolation (`96 × 67 × 50 mm`) |

---

## 2. PZEM-004T-100A (V4.0) Pinout & Terminal Verification

- **Operating Voltage:** `80–260V AC` (50/60 Hz)
- **Current Range:** `0–100A` via external Closed CT
- **Communication:** Optocoupler-isolated UART (`9600 bps`, 8N1, Modbus-RTU)
- **Logic Voltage:** V4.0 natively supports **`VCC = 3.3V–5.0V`** (direct safe interfacing with ESP32)

### High-Voltage Screw Terminal Block (Left Side — Green 4-Pin Block)

Oriented with the green screw terminals on the **left** and the white 4-pin TTL header on the **right** (top to bottom):

| Terminal (Top → Bottom) | Function | Visual PCB Identification |
| :--- | :--- | :--- |
| **1 (Top)** | **Closed CT Lead 1** | Traces route to low-voltage SMD sense resistors (`R18`); no isolation slot |
| **2** | **Closed CT Lead 2** | Shares low-voltage CT input side with Terminal 1 |
| **3** | **220V AC Input (L / N)** | Separated from Terminal 4 by a **milled air-gap isolation slot** on the back PCB |
| **4 (Bottom)** | **220V AC Input (N / L)** | Adjacent to fusible resistor `R14`, diode `D1`, `4.7 µF 400V` capacitor & `P4` |

> **Critical Check:** Never apply 220V AC to Terminals 1 & 2 (CT inputs). Always confirm the milled air-gap creepage slot on the underside and the `400V` capacitor / `R14` resistor on the top side before energizing.

| Front PCB (Wired & Powered — `D4` LED Lit) | Back PCB (`peacefair` Logo & HV Air-Gap Slot) |
| :---: | :---: |
| ![PZEM-004T V4.0 Front PCB](images/pzem004t-v4-pcb-front.jpg) | ![PZEM-004T V4.0 Back PCB](images/pzem004t-v4-pcb-back.jpg) |

### Low-Voltage TTL Header (Right Side — White 4-Pin Connector)

Top to bottom (with green terminals on the left):

| Pin (Top → Bottom) | Label | ESP32 DevKit Pin |
| :---: | :--- | :--- |
| 1 | `GND` | `GND` |
| 2 | `TX` | `GPIO 16` (`RX2`) |
| 3 | `RX` | `GPIO 17` (`TX2`) |
| 4 | `VCC` (`3.3–5.0V`) | `3V3` (or `VIN`) |

---

## 3. 0.96" I2C White OLED (`JMD0.96D-1`)

- **Resolution / Driver:** `128 × 64` monochrome white (`NFP1315-157B` / SSD1306-compatible)
- **I2C Address:** Firmware auto-scans both `0x3C` and `0x3D`

| OLED Pin (Left → Right) | ESP32 DevKit Pin |
| :--- | :--- |
| `GND` | `GND` |
| `VCC` | `3V3` |
| `SCL` | `GPIO 22` |
| `SDA` | `GPIO 21` |

| OLED Front (`GND VCC SCL SDA`) | OLED Back (`JMD0.96D-1` & Address Pads) |
| :---: | :---: |
| ![OLED Front](images/oled-jmd096d1-front.jpg) | ![OLED Back](images/oled-jmd096d1-back.jpg) |

---

## 4. Benchtop Bring-Up & Engineering Notes

| Benchtop Verification Setup | Bare OLED Telemetry Check |
| :---: | :---: |
| ![Benchtop Test Setup](images/bench-test-setup.jpg) | ![OLED Live Reading](images/oled-live-reading.jpg) |

### Key Hardware Lessons Verified
1. **Closed CT Single-Wire Rule:** Only **one** load conductor (typically **Live**) must pass through the Closed CT ring. Passing both Live and Neutral through the ring cancels opposing magnetic fields and reads `0.000 A`.
2. **Low-Load Current Threshold:** On a 100A CT, ultra-small loads (e.g., `~3.2 W` LED bulb ≈ `0.013 A`) sit below the `~0.02 A` current display floor while still registering active power (`3.1–3.2 W`) and energy (`kWh`).
3. **AC Mains Power Required for UART:** The PZEM-004T measurement IC is powered from the AC mains side. Without 220V AC connected (`D4` off), UART requests will time out.
4. **ESP32 Arduino Core 4.x UART2 Initialization:** Global `PZEM004Tv30` construction invokes `Serial2.begin()` before `setup()`, which can break UART2 reception on ESP32 Core 4.0. Initializing `Serial2.begin(9600, SERIAL_8N1, 16, 17)` and instantiating `new PZEM004Tv30(...)` inside `setup()` resolves this reliably.

---

## 5. Custom 3D-Printed Enclosure (v1)

A custom 3D-printed enclosure ([SubMeter_Box_v1.stl](../3D%20design/SubMeter_Box_v1.stl)) was modeled in **Fusion 360** (`96.0 × 67.0 × 50.0 mm`, `2.0 mm` walls) with an internal `2.0 mm` vertical divider wall separating the high-voltage AC chamber (PZEM-004T) from the low-voltage DC chamber (ESP32), a top-mounted OLED display cutout, snap-fit lid retention, and side cable access.

| Assembled Enclosure Under Live Load | Close-Up: Live IP & Telemetry on OLED |
| :---: | :---: |
| ![Assembled Prototype](images/enclosure-assembled-live.jpg) | ![Enclosure OLED Close-Up](images/enclosure-oled-closeup.jpg) |
