# Wi-Fi Captive Portal, Live Dashboard & GitHub OTA Guide

This guide documents the software architecture of [firmware/smart_submeter/smart_submeter.ino](../firmware/smart_submeter/smart_submeter.ino) and the automated **GitHub Actions OTA release pipeline** in [.github/workflows/build-ota-firmware.yml](../.github/workflows/build-ota-firmware.yml).

---

## 1. Wi-Fi Captive Portal Provisioning

The ESP32 requires no hardcoded Wi-Fi credentials in source code:

1. **Boot & Auto-Reconnect:** On startup, the ESP32 loads saved credentials from non-volatile storage (`Preferences` namespace `wifi_cfg`) and attempts to connect for up to **12 seconds** while displaying status on the OLED.
2. **Automatic Hotspot Fallback:** If no credentials exist or the saved network is unavailable, the ESP32 launches an open SoftAP hotspot:
   - **Hotspot SSID:** `SmartSubMeter-Setup`
   - **Setup Portal URL:** `http://192.168.4.1` (auto-opens on Android/iOS via built-in DNS Captive Portal)
3. **Phone Configuration:** Connect your phone to `SmartSubMeter-Setup`, tap your Wi-Fi network from the scanned list (or enter SSID manually), enter the password, and press **Save & Connect**.
4. **Reconfiguring Wi-Fi Anytime:**
   - Click **Change / Reset Wi-Fi** on the web dashboard, **or**
   - Press and hold the ESP32 **`BOOT` button (`GPIO 0`) for 3 seconds**.

---

## 2. Live Web Dashboard & REST API

Once connected to Wi-Fi, the ESP32 displays its local IP address in the top bar of the OLED (e.g., `192.168.0.129`) and serves a responsive web dashboard at `http://<ESP32_IP>/`.

![Smart Sub-Meter Web Dashboard](images/web-dashboard-ota.png)

### HTTP Endpoints

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/` | Live Web Dashboard (STA mode) or Wi-Fi Setup Portal (AP mode) |
| `GET` | `/api/data` | JSON telemetry (`voltage`, `current`, `power`, `energy`, `freq`, `pf`, `fw_version`, `fw_commit`, `ota_status`) |
| `GET` | `/api/ota/check` | Checks GitHub `ota-release/version.json` and reports whether a newer firmware is available |
| `POST` | `/api/ota/update` | Downloads `firmware.bin` over HTTPS, flashes inactive OTA partition with OLED progress bar, and reboots |
| `POST` | `/api/ota/config?hours=<H>&auto=<0\|1>` | Saves auto-check interval (`0`, `24`, `168`, `720` hours) and auto-install flag to NVS (`ota_cfg`) |
| `POST` | `/reset-wifi` | Clears saved Wi-Fi credentials and reboots into `SmartSubMeter-Setup` hotspot mode |

---

## 3. GitHub Actions CI/CD → ESP32 OTA Pipeline

Because ESP32 devices execute compiled binaries (`.bin`) rather than raw `.ino` source code, this repository uses **GitHub Actions** to bridge source edits directly to wireless device updates:

```mermaid
sequenceDiagram
    participant Dev as Developer (GitHub / Git)
    participant CI as GitHub Actions (arduino-cli)
    participant Branch as ota-release Branch
    participant ESP as ESP32 Sub-Meter

    Dev->>CI: Edit & push firmware/smart_submeter/smart_submeter.ino to main
    CI->>CI: Compile with min_spiffs + FW_COMMIT=<short_sha>
    CI->>Branch: Force-publish firmware.bin + version.json
    ESP->>Branch: Fetch version.json (Manual button or 1d / 7d / 30d schedule)
    alt New version or commit detected
        ESP->>Branch: Stream firmware.bin over HTTPS
        ESP->>ESP: Flash inactive OTA slot (OLED 0% → 100%) & Reboot
    end
```

### Published Manifest Format (`ota-release/version.json`)
```json
{
  "version": "1.0.0",
  "commit": "a4f5bef",
  "url": "https://raw.githubusercontent.com/ZAN-Tech-bd/Smart-Sub-Metering-System-for-Slab-Aware-Fair-Electricity/ota-release/firmware.bin",
  "notes": "Commit summary",
  "built_at": "2026-12-19T19:31:45Z"
}
```

### Dual-Bank OTA Safety & Persistence
- **Partition Layout:** Uses `PartitionScheme=min_spiffs` (`1.9 MB` `app0` + `1.9 MB` `app1` + `128 KB` SPIFFS), leaving ~40% headroom in each OTA slot.
- **Fail-Safe Rollback:** Firmware streams into the inactive partition and is verified (`Update.end(true)`) before switching boot slots—if Wi-Fi drops mid-download, the existing working firmware remains intact.
- **Persistent Settings:** Wi-Fi credentials (`wifi_cfg`) and OTA schedule settings (`ota_cfg`) live in NVS and are preserved across OTA updates.
