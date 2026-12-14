# Hardware Setup & Bench Verification Documentation

This document records the exact hardware components, PCB terminal identification, wiring, safety precautions, and benchtop verification photos for the **Smart Sub-Metering System** prototype.

> **HIGH-VOLTAGE SAFETY WARNING:** The AC side of the PZEM-004T operates directly at **220V–240V AC mains**. Always disconnect mains power before touching any screw terminals, wiring, or the PCB. Never hold the bare PCB with bare hands while the `D4` AC power LED is lit.

---

## 1. PZEM-004T-100A (V4.0) with Closed CT

- **Board:** Genuine Peacefair `PZEM-004T-100A(V4.0)`
- **Measurements:** Voltage (80–260V AC), Current (0–100A via external Closed CT), Active Power, Accumulated Energy (kWh, non-volatile), Frequency (Hz), Power Factor (PF)
- **TTL Interface:** Optocoupler-isolated UART (`9600 bps`, 8N1, Modbus-RTU), natively supports **`VCC = 3.3V–5.0V`** on V4.0.

### Screw Terminal Identification (Left Side — Green 4-Pin Block)

Looking at the component side with the green 4-pin terminal block on the **left** and the white 4-pin TTL header on the **right** (top to bottom):

| Position (Top → Bottom) | Function | Visual PCB Identifier |
| :--- | :--- | :--- |
| **1 (Top)** | **Closed CT Lead 1** | Connected to small SMD sense resistors (`R18`), no HV isolation slot |
| **2** | **Closed CT Lead 2** | Shares low-voltage CT input side with Terminal 1 |
| **3** | **220V AC Input (L / N)** | Separated from Terminal 4 by a **milled air-gap isolation slot** on the back PCB |
| **4 (Bottom)** | **220V AC Input (N / L)** | Directly adjacent to fusible resistor `R14`, `D1`, `4.7µF 400V` capacitor, and `P4` |

> **Important:** Never connect 220V AC mains to the top two CT terminals—always verify the milled air-gap slot on the underside and the `400V` capacitor / `R14` fusible resistor on the top side before applying mains power.

#### PZEM-004T V4.0 Front PCB (Wired & Powered — `D4` LED Lit)
![PZEM-004T V4.0 Front PCB](images/pzem004t-v4-pcb-front.jpg)

#### PZEM-004T V4.0 Back PCB (Peacefair Logo & HV Air-Gap Isolation Slot)
![PZEM-004T V4.0 Back PCB](images/pzem004t-v4-pcb-back.jpg)

### TTL Serial Header (Right Side — White 4-Pin Connector)

Top to bottom (with green screw terminals on the left):
1. `GND` → ESP32 `GND`
2. `TX` → ESP32 `GPIO 16` (`RX2`)
3. `RX` → ESP32 `GPIO 17` (`TX2`)
4. `VCC` (`3.3–5.0V`) → ESP32 `3V3` or `VIN`

---

## 2. 0.96" I2C White OLED Display (`JMD0.96D-1`)

- **Model:** `JMD0.96D-1` (128×64 monochrome white, `NFP1315-157B` / SSD1306-compatible)
- **Pin Order (Left → Right):** `GND`, `VCC`, `SCL`, `SDA`
- **I2C Address:** Firmware automatically probes both `0x3C` and `0x3D`.

| OLED Pin | ESP32 Pin |
| :--- | :--- |
| `GND` | `GND` |
| `VCC` | `3V3` |
| `SCL` | `GPIO 22` |
| `SDA` | `GPIO 21` |

#### OLED Front (Pin Labels)
![OLED Front Pin Labels](images/oled-jmd096d1-front.jpg)

#### OLED Back (`JMD0.96D-1` & I2C Address Pads)
![OLED Back PCB](images/oled-jmd096d1-back.jpg)

---

## 3. Benchtop Test Setup & Verification Notes

![Benchtop Test Setup](images/bench-test-setup.jpg)

### Key Lessons Verified During Testing
1. **Closed CT Single-Wire Rule:** Only **one** load conductor (Live *or* Neutral, typically Live) must pass through the Closed CT ring. Passing both Live and Neutral through the CT ring cancels their magnetic fields and causes the current reading to drop to `0.000 A`.
2. **Minimum Current Threshold:** With a 100A CT, very small loads (e.g., ~3W LED bulb ≈ `0.013 A`) fall below the ~`0.02 A` starting current display threshold while still registering active power (`~3.1 W`).
3. **ESP32 Arduino Core 4.x UART Initialization:** Instantiating `PZEM004Tv30` as a global object calls `Serial2.begin()` before `setup()`, which can prevent UART2 from receiving frames on ESP32 Core 4.0. Constructing `new PZEM004Tv30(Serial2, 16, 17)` inside `setup()` after `Serial2.begin(9600, SERIAL_8N1, 16, 17)` resolves this reliably.
4. **AC Mains Required for Serial Response:** The PZEM-004T measurement IC is powered from the 220V AC side; without AC mains applied (`D4` off), UART queries will time out.

---

## 4. Verified Live OLED Output

![Live OLED Output](images/oled-live-reading.jpg)

Confirmed readings matching Serial Monitor (`115200 baud`):
- **Voltage:** `230.0 V`
- **Frequency:** `49.9 Hz`
- **Active Power:** `3.2 W`
- **Energy:** `0.003 kWh`
- **Power Factor:** `1.00`
