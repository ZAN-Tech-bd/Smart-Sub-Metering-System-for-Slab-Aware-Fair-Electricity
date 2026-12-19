#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <PZEM004Tv30.h>

// ---------------- Firmware Version ----------------
#define FW_VERSION "1.0.0"
#ifndef FW_COMMIT
#define FW_COMMIT  "local"
#endif

// ---------------- GitHub OTA Source ----------------
const char* OTA_VERSION_URL =
  "https://raw.githubusercontent.com/ZAN-Tech-bd/Smart-Sub-Metering-System-for-Slab-Aware-Fair-Electricity/ota-release/version.json";
const char* OTA_DEFAULT_BIN_URL =
  "https://raw.githubusercontent.com/ZAN-Tech-bd/Smart-Sub-Metering-System-for-Slab-Aware-Fair-Electricity/ota-release/firmware.bin";

// ---------------- Pin Configuration ----------------
#define PZEM_RX_PIN    16
#define PZEM_TX_PIN    17
#define OLED_SDA_PIN   21
#define OLED_SCL_PIN   22
#define RESET_BTN_PIN  0   // Built-in ESP32 BOOT button (hold 3s to reset Wi-Fi)

#define SCREEN_WIDTH   128
#define SCREEN_HEIGHT  64

// ---------------- Wi-Fi / Portal Config ----------------
const char* AP_SSID = "SmartSubMeter-Setup";
const uint32_t WIFI_CONNECT_TIMEOUT_MS = 12000;
const byte DNS_PORT = 53;

// ---------------- Globals ----------------
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
PZEM004Tv30* pzem = nullptr;
WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

bool oledReady = false;
uint8_t oledAddr = 0x3C;

bool isApMode = false;
String savedSsid = "";
String savedPass = "";
String cachedScanHtml = "";

bool pendingRestart = false;
uint32_t restartAtMs = 0;

uint32_t lastSensorReadMs = 0;
uint32_t btnPressStartMs = 0;
bool btnWasPressed = false;

// ---------------- OTA State & Schedule ----------------
// Interval stored in hours: 0 = Manual only, 24 = Daily (default), 168 = Weekly, 720 = Monthly (30 days)
uint32_t otaIntervalHours = 24;
bool otaAutoInstall = true;
uint64_t lastOtaCheckMs = 0;
uint64_t uptimeMs64 = 0;
uint32_t prevMillis32 = 0;

bool pendingOtaUpdate = false;
String pendingOtaUrl = "";
String lastOtaStatus = "Idle";
String remoteVersion = "";
String remoteCommit = "";
String remoteNotes = "";
String remoteBinUrl = "";
bool updateAvailable = false;

// Latest PZEM telemetry
struct MeterData {
  bool valid = false;
  float voltage = 0;
  float current = 0;
  float power = 0;
  float energy = 0;
  float freq = 0;
  float pf = 0;
} meter;

// ---------------- Time Helper (64-bit millis safe past 49 days) ----------------
uint64_t millis64() {
  uint32_t now = millis();
  uptimeMs64 += (uint32_t)(now - prevMillis32);
  prevMillis32 = now;
  return uptimeMs64;
}

// ---------------- Helpers ----------------
String htmlEscape(const String& s) {
  String out;
  out.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else if (c == '\'') out += "&#39;";
    else out += c;
  }
  return out;
}

String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "";
    else if (c == '\t') out += " ";
    else out += c;
  }
  return out;
}

// Minimal JSON string-field extractor (avoids external JSON dependency)
String extractJsonString(const String& json, const String& key) {
  String pattern = "\"" + key + "\"";
  int kpos = json.indexOf(pattern);
  if (kpos < 0) return "";
  int colon = json.indexOf(':', kpos + pattern.length());
  if (colon < 0) return "";
  int q1 = json.indexOf('"', colon + 1);
  if (q1 < 0) return "";
  String val = "";
  for (int i = q1 + 1; i < (int)json.length(); i++) {
    char c = json[i];
    if (c == '\\' && i + 1 < (int)json.length()) {
      val += json[++i];
    } else if (c == '"') {
      break;
    } else {
      val += c;
    }
  }
  return val;
}

bool initOLED() {
  uint8_t candidates[2] = {0x3C, 0x3D};
  for (int i = 0; i < 2; i++) {
    Wire.beginTransmission(candidates[i]);
    if (Wire.endTransmission() == 0) {
      oledAddr = candidates[i];
      if (display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
        display.clearDisplay();
        display.setTextColor(SSD1306_WHITE);
        display.display();
        return true;
      }
    }
  }
  return false;
}

void showOledMessage(const char* title, const String& l1, const String& l2 = "", const String& l3 = "") {
  if (!oledReady) return;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(title);
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  display.setCursor(0, 16);
  display.println(l1);
  if (l2.length()) {
    display.setCursor(0, 30);
    display.println(l2);
  }
  if (l3.length()) {
    display.setCursor(0, 44);
    display.println(l3);
  }
  display.display();
}

void showOledOtaProgress(int pct, const String& sub) {
  if (!oledReady) return;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("FIRMWARE OTA UPDATE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  display.setCursor(0, 18);
  display.println(sub);
  display.drawRect(0, 34, 128, 12, SSD1306_WHITE);
  int barW = (pct * 124) / 100;
  if (barW > 0) display.fillRect(2, 36, barW, 8, SSD1306_WHITE);
  display.setCursor(48, 52);
  display.printf("%d%%", pct);
  display.display();
}

// ---------------- OTA Config Storage ----------------
void loadOtaSettings() {
  prefs.begin("ota_cfg", true);
  otaIntervalHours = prefs.getUInt("interval_h", 24);
  otaAutoInstall = prefs.getBool("auto_inst", true);
  prefs.end();
}

void saveOtaSettings(uint32_t hours, bool autoInst) {
  otaIntervalHours = hours;
  otaAutoInstall = autoInst;
  prefs.begin("ota_cfg", false);
  prefs.putUInt("interval_h", otaIntervalHours);
  prefs.putBool("auto_inst", otaAutoInstall);
  prefs.end();
}

// ---------------- GitHub OTA Check & Flash ----------------
bool checkGitHubUpdate() {
  if (isApMode || WiFi.status() != WL_CONNECTED) {
    lastOtaStatus = "Wi-Fi not connected";
    return false;
  }

  Serial.println("[OTA] Checking GitHub for latest firmware...");
  lastOtaStatus = "Checking GitHub...";

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  String url = String(OTA_VERSION_URL) + "?t=" + String(millis());
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(12000);

  if (!http.begin(client, url)) {
    lastOtaStatus = "Failed to start HTTPS check";
    Serial.println("[OTA] " + lastOtaStatus);
    return false;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    lastOtaStatus = "Check failed (HTTP " + String(code) + ")";
    Serial.println("[OTA] " + lastOtaStatus);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  String ver = extractJsonString(payload, "version");
  String sha = extractJsonString(payload, "commit");
  String binUrl = extractJsonString(payload, "url");
  String notes = extractJsonString(payload, "notes");

  if (ver.length() == 0 && sha.length() == 0) {
    lastOtaStatus = "Invalid version.json format";
    Serial.println("[OTA] " + lastOtaStatus);
    return false;
  }

  remoteVersion = ver;
  remoteCommit = sha;
  remoteNotes = notes;
  remoteBinUrl = binUrl.length() ? binUrl : String(OTA_DEFAULT_BIN_URL);

  bool differentVersion = (remoteVersion.length() > 0 && remoteVersion != String(FW_VERSION));
  bool differentCommit  = (remoteCommit.length() > 0 && remoteCommit != String(FW_COMMIT));
  updateAvailable = (differentVersion || differentCommit);

  if (updateAvailable) {
    lastOtaStatus = "Update available: v" + remoteVersion + " (" + remoteCommit + ")";
  } else {
    lastOtaStatus = "Up to date: v" + String(FW_VERSION) + " (" + String(FW_COMMIT) + ")";
  }
  Serial.println("[OTA] " + lastOtaStatus);
  return true;
}

bool performOtaUpdate(const String& binUrl) {
  if (isApMode || WiFi.status() != WL_CONNECTED) {
    lastOtaStatus = "Cannot update: Wi-Fi offline";
    return false;
  }

  String targetUrl = binUrl.length() ? binUrl : String(OTA_DEFAULT_BIN_URL);
  targetUrl += (targetUrl.indexOf('?') >= 0 ? "&t=" : "?t=") + String(millis());

  Serial.println("[OTA] Downloading firmware from: " + targetUrl);
  lastOtaStatus = "Downloading firmware...";
  showOledOtaProgress(0, "Downloading...");

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(25000);

  if (!http.begin(client, targetUrl)) {
    lastOtaStatus = "HTTPS init failed";
    showOledMessage("OTA FAILED", lastOtaStatus);
    return false;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    lastOtaStatus = "Download HTTP " + String(code);
    Serial.println("[OTA] " + lastOtaStatus);
    showOledMessage("OTA FAILED", lastOtaStatus);
    http.end();
    return false;
  }

  int totalLen = http.getSize();
  Serial.printf("[OTA] Firmware size: %d bytes\n", totalLen);

  bool canBegin = (totalLen > 0) ? Update.begin(totalLen) : Update.begin(UPDATE_SIZE_UNKNOWN);
  if (!canBegin) {
    lastOtaStatus = "Not enough OTA space";
    Serial.println("[OTA] " + lastOtaStatus);
    showOledMessage("OTA FAILED", lastOtaStatus);
    http.end();
    return false;
  }

  WiFiClient* stream = http.getStreamPtr();
  uint8_t buff[1024];
  size_t written = 0;
  int lastPct = -1;
  uint32_t lastDataMs = millis();

  while (http.connected() && (totalLen <= 0 || (int)written < totalLen)) {
    size_t avail = stream->available();
    if (avail) {
      size_t toRead = avail > sizeof(buff) ? sizeof(buff) : avail;
      int c = stream->readBytes(buff, toRead);
      if (c > 0) {
        if (Update.write(buff, c) != (size_t)c) {
          lastOtaStatus = "Flash write error";
          Serial.println("[OTA] " + lastOtaStatus);
          Update.abort();
          http.end();
          showOledMessage("OTA FAILED", lastOtaStatus);
          return false;
        }
        written += c;
        lastDataMs = millis();
        if (totalLen > 0) {
          int pct = (int)((written * 100ULL) / totalLen);
          if (pct >= lastPct + 5 || pct == 100) {
            lastPct = pct;
            Serial.printf("[OTA] Progress: %d%% (%u / %d)\n", pct, (unsigned)written, totalLen);
            showOledOtaProgress(pct, "Flashing...");
          }
        }
      }
    } else {
      if (millis() - lastDataMs > 15000) {
        lastOtaStatus = "Download timeout";
        Serial.println("[OTA] " + lastOtaStatus);
        Update.abort();
        http.end();
        showOledMessage("OTA FAILED", lastOtaStatus);
        return false;
      }
      delay(5);
    }
  }

  http.end();

  if (Update.end(true)) {
    Serial.println("[OTA] SUCCESS! Rebooting into new firmware...");
    lastOtaStatus = "Update successful! Rebooting...";
    showOledOtaProgress(100, "Done! Rebooting...");
    delay(1200);
    ESP.restart();
    return true;
  } else {
    lastOtaStatus = "Update verify failed: " + String(Update.errorString());
    Serial.println("[OTA] " + lastOtaStatus);
    showOledMessage("OTA FAILED", Update.errorString());
    return false;
  }
}

// ---------------- Wi-Fi Scan ----------------
void scanWifiNetworks() {
  Serial.println("[WiFi] Scanning nearby networks...");
  int n = WiFi.scanNetworks();
  cachedScanHtml = "";
  if (n <= 0) {
    cachedScanHtml = "<p class='muted'>No Wi-Fi networks found. Tap Rescan or type SSID manually.</p>";
  } else {
    int limit = n > 12 ? 12 : n;
    for (int i = 0; i < limit; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.length() == 0) continue;
      int rssi = WiFi.RSSI(i);
      bool locked = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
      String esc = htmlEscape(ssid);
      cachedScanHtml += "<button type='button' class='net' onclick=\"pick('" + esc + "')\">";
      cachedScanHtml += "<span>" + esc + (locked ? " &#128274;" : "") + "</span>";
      cachedScanHtml += "<span class='rssi'>" + String(rssi) + " dBm</span></button>";
    }
  }
  WiFi.scanDelete();
}

// ---------------- Captive Portal Handlers ----------------
void handlePortalRoot() {
  String page = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Sub-Meter Wi-Fi Setup</title>
<style>
  body{font-family:system-ui,-apple-system,sans-serif;background:#0f172a;color:#e2e8f0;margin:0;padding:18px;}
  .card{max-width:420px;margin:0 auto;background:#1e293b;border-radius:14px;padding:20px;box-shadow:0 10px 25px rgba(0,0,0,.35);}
  h2{margin:0 0 6px;font-size:20px;color:#38bdf8;}
  p.sub{margin:0 0 16px;font-size:13px;color:#94a3b8;}
  label{display:block;font-size:13px;margin:10px 0 4px;color:#cbd5e1;}
  input{width:100%;box-sizing:border-box;padding:11px 12px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#fff;font-size:15px;}
  button.primary{width:100%;margin-top:16px;padding:12px;border:none;border-radius:9px;background:#0ea5e9;color:#fff;font-weight:600;font-size:15px;cursor:pointer;}
  button.secondary{width:100%;margin-top:8px;padding:10px;border:1px solid #475569;border-radius:9px;background:transparent;color:#cbd5e1;font-size:14px;cursor:pointer;}
  .nets{margin:12px 0;max-height:210px;overflow-y:auto;}
  .net{width:100%;display:flex;justify-content:space-between;align-items:center;padding:10px 12px;margin-bottom:6px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#f1f5f9;font-size:14px;cursor:pointer;text-align:left;}
  .net:hover{border-color:#38bdf8;}
  .rssi{font-size:12px;color:#94a3b8;}
  .muted{font-size:13px;color:#94a3b8;}
</style>
</head>
<body>
<div class="card">
  <h2>Smart Sub-Meter Setup</h2>
  <p class="sub">Select your Wi-Fi network and enter the password to connect.</p>
  <div class="nets">)rawliteral";

  page += cachedScanHtml;

  page += R"rawliteral(</div>
  <form method="POST" action="/save">
    <label for="ssid">Wi-Fi Name (SSID)</label>
    <input id="ssid" name="ssid" required placeholder="Enter Wi-Fi SSID" value=")rawliteral";
  page += htmlEscape(savedSsid);
  page += R"rawliteral(">
    <label for="pass">Wi-Fi Password</label>
    <input id="pass" name="pass" type="password" placeholder="Enter Wi-Fi password">
    <button type="submit" class="primary">Save &amp; Connect</button>
  </form>
  <form method="GET" action="/scan">
    <button type="submit" class="secondary">Rescan Wi-Fi Networks</button>
  </form>
</div>
<script>
function pick(name){
  document.getElementById('ssid').value = name;
  document.getElementById('pass').focus();
}
</script>
</body>
</html>)rawliteral";

  server.send(200, "text/html", page);
}

void handlePortalScan() {
  scanWifiNetworks();
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "Rescanned");
}

void handlePortalSave() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  ssid.trim();

  if (ssid.length() == 0) {
    server.send(400, "text/plain", "SSID cannot be empty");
    return;
  }

  prefs.begin("wifi_cfg", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();

  Serial.println("[WiFi] Saved new credentials -> SSID: " + ssid);

  String resp = R"rawliteral(<!DOCTYPE html>
<html><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wi-Fi Saved</title>
<style>body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;display:flex;align-items:center;justify-content:center;min-height:100vh;margin:0;padding:16px;}
.card{max-width:380px;background:#1e293b;padding:24px;border-radius:14px;text-align:center;}h2{color:#4ade80;margin-top:0;}</style>
</head><body><div class="card">
<h2>Wi-Fi Saved!</h2>
<p>Connecting to <b>)rawliteral" + htmlEscape(ssid) + R"rawliteral(</b>...</p>
<p style="color:#94a3b8;font-size:13px;">The device is restarting. Check the OLED display for the IP address.</p>
</div></body></html>)rawliteral";

  server.send(200, "text/html", resp);
  showOledMessage("WIFI SAVED!", "Connecting to:", ssid, "Restarting...");

  pendingRestart = true;
  restartAtMs = millis() + 1800;
}

void handleCaptiveRedirect() {
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

// ---------------- Dashboard & OTA API Handlers ----------------
void handleDashboardRoot() {
  String page = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Sub-Meter Dashboard</title>
<style>
  body{font-family:system-ui,-apple-system,sans-serif;background:#0f172a;color:#e2e8f0;margin:0;padding:16px;}
  .wrap{max-width:460px;margin:0 auto;display:flex;flex-direction:column;gap:14px;}
  .card{background:#1e293b;border-radius:14px;padding:18px;box-shadow:0 8px 20px rgba(0,0,0,.3);}
  h2{margin:0 0 4px;color:#38bdf8;font-size:20px;}
  h3{margin:0 0 10px;color:#e2e8f0;font-size:15px;}
  .meta{font-size:12px;color:#94a3b8;margin-bottom:14px;}
  .grid{display:grid;grid-template-columns:1fr 1fr;gap:10px;}
  .box{background:#0f172a;border-radius:10px;padding:12px;border:1px solid #334155;}
  .lbl{font-size:12px;color:#94a3b8;}
  .val{font-size:21px;font-weight:700;margin-top:4px;color:#f8fafc;}
  .row{display:flex;gap:8px;margin-top:10px;align-items:center;}
  .btn{flex:1;padding:11px 12px;border:none;border-radius:9px;font-weight:600;font-size:14px;cursor:pointer;}
  .btn-blue{background:#0ea5e9;color:#fff;}
  .btn-green{background:#10b981;color:#fff;}
  .btn-outline{background:transparent;border:1px solid #475569;color:#cbd5e1;}
  .btn-danger{width:100%;background:transparent;border:1px solid #ef4444;color:#fca5a5;padding:10px;border-radius:9px;cursor:pointer;font-size:14px;}
  select{flex:1;padding:9px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#fff;font-size:14px;}
  .ota-box{background:#0f172a;border:1px solid #334155;border-radius:10px;padding:12px;font-size:13px;line-height:1.5;}
  .badge{display:inline-block;padding:2px 8px;border-radius:999px;font-size:11px;font-weight:600;background:#1e3a8a;color:#93c5fd;}
  .chk{display:flex;align-items:center;gap:8px;margin-top:10px;font-size:13px;color:#cbd5e1;}
  .chk input{width:16px;height:16px;}
</style>
</head>
<body>
<div class="wrap">
  <div class="card">
    <h2>Smart Sub-Meter <span class="badge">v)rawliteral" + String(FW_VERSION) + R"rawliteral(</span></h2>
    <div class="meta">Wi-Fi: )rawliteral" + htmlEscape(WiFi.SSID()) + " | IP: " + WiFi.localIP().toString() + " | Build: " + htmlEscape(FW_COMMIT) + R"rawliteral(</div>
    <div class="grid">
      <div class="box"><div class="lbl">Voltage</div><div class="val" id="v">--</div></div>
      <div class="box"><div class="lbl">Current</div><div class="val" id="i">--</div></div>
      <div class="box"><div class="lbl">Active Power</div><div class="val" id="p">--</div></div>
      <div class="box"><div class="lbl">Energy</div><div class="val" id="e">--</div></div>
      <div class="box"><div class="lbl">Frequency</div><div class="val" id="f">--</div></div>
      <div class="box"><div class="lbl">Power Factor</div><div class="val" id="pf">--</div></div>
    </div>
  </div>

  <div class="card">
    <h3>GitHub OTA Firmware Update</h3>
    <div class="ota-box">
      <div><b>Installed:</b> v)rawliteral" + String(FW_VERSION) + " (" + htmlEscape(FW_COMMIT) + R"rawliteral()</div>
      <div><b>Status:</b> <span id="otaStatus">)rawliteral" + htmlEscape(lastOtaStatus) + R"rawliteral(</span></div>
      <div id="otaNotes" style="color:#94a3b8;margin-top:4px;"></div>
    </div>
    <div class="row">
      <button type="button" class="btn btn-outline" onclick="checkOta()">Check GitHub</button>
      <button type="button" class="btn btn-green" onclick="triggerOta()">Update Latest Firmware</button>
    </div>
    <div class="row">
      <span style="font-size:13px;color:#94a3b8;">Auto-check:</span>
      <select id="intervalSel">
        <option value="24">Every 1 Day (24h)</option>
        <option value="168">Every 7 Days</option>
        <option value="720">Every 1 Month (30d)</option>
        <option value="0">Manual Only (Off)</option>
      </select>
    </div>
    <label class="chk">
      <input type="checkbox" id="autoInstallChk"> Automatically install when update is found
    </label>
    <div class="row">
      <button type="button" class="btn btn-blue" onclick="saveOtaCfg()">Save Auto-Update Schedule</button>
    </div>
  </div>

  <div class="card">
    <form method="POST" action="/reset-wifi" onsubmit="return confirm('Reset saved Wi-Fi and open hotspot setup?');">
      <button type="submit" class="btn-danger">Change / Reset Wi-Fi</button>
    </form>
  </div>
</div>

<script>
document.getElementById('intervalSel').value = ')rawliteral" + String(otaIntervalHours) + R"rawliteral(';
document.getElementById('autoInstallChk').checked = )rawliteral" + String(otaAutoInstall ? "true" : "false") + R"rawliteral(;

async function loadData(){
  try{
    const r = await fetch('/api/data');
    const d = await r.json();
    if(!d.valid){
      ['v','i','p','e','f','pf'].forEach(k=>document.getElementById(k).textContent='NO DATA');
    } else {
      document.getElementById('v').textContent = d.voltage.toFixed(1) + ' V';
      document.getElementById('i').textContent = d.current.toFixed(3) + ' A';
      document.getElementById('p').textContent = d.power.toFixed(1) + ' W';
      document.getElementById('e').textContent = d.energy.toFixed(3) + ' kWh';
      document.getElementById('f').textContent = d.freq.toFixed(1) + ' Hz';
      document.getElementById('pf').textContent = d.pf.toFixed(2);
    }
    if(d.ota_status) document.getElementById('otaStatus').textContent = d.ota_status;
  }catch(e){}
}

async function checkOta(){
  document.getElementById('otaStatus').textContent = 'Checking GitHub...';
  try{
    const r = await fetch('/api/ota/check');
    const d = await r.json();
    document.getElementById('otaStatus').textContent = d.status;
    document.getElementById('otaNotes').textContent = d.notes ? ('Notes: ' + d.notes) : '';
  }catch(e){
    document.getElementById('otaStatus').textContent = 'Check request failed';
  }
}

async function triggerOta(){
  if(!confirm('Download and flash the latest firmware from GitHub now?')) return;
  document.getElementById('otaStatus').textContent = 'Starting OTA update... Watch OLED for progress!';
  try{
    const r = await fetch('/api/ota/update', {method:'POST'});
    const d = await r.json();
    document.getElementById('otaStatus').textContent = d.status;
  }catch(e){
    document.getElementById('otaStatus').textContent = 'Updating... Device will reboot shortly.';
  }
}

async function saveOtaCfg(){
  const hours = document.getElementById('intervalSel').value;
  const autoInst = document.getElementById('autoInstallChk').checked ? '1' : '0';
  const r = await fetch('/api/ota/config?hours=' + hours + '&auto=' + autoInst, {method:'POST'});
  const d = await r.json();
  document.getElementById('otaStatus').textContent = d.status;
}

loadData(); setInterval(loadData, 2000);
</script>
</body></html>)rawliteral";

  server.send(200, "text/html", page);
}

void handleApiData() {
  String json = "{";
  json += "\"valid\":" + String(meter.valid ? "true" : "false") + ",";
  json += "\"voltage\":" + String(meter.voltage, 2) + ",";
  json += "\"current\":" + String(meter.current, 3) + ",";
  json += "\"power\":" + String(meter.power, 2) + ",";
  json += "\"energy\":" + String(meter.energy, 4) + ",";
  json += "\"freq\":" + String(meter.freq, 2) + ",";
  json += "\"pf\":" + String(meter.pf, 2) + ",";
  json += "\"fw_version\":\"" + String(FW_VERSION) + "\",";
  json += "\"fw_commit\":\"" + String(FW_COMMIT) + "\",";
  json += "\"ota_status\":\"" + jsonEscape(lastOtaStatus) + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void handleApiOtaCheck() {
  checkGitHubUpdate();
  lastOtaCheckMs = millis64();
  String json = "{";
  json += "\"available\":" + String(updateAvailable ? "true" : "false") + ",";
  json += "\"remote_version\":\"" + jsonEscape(remoteVersion) + "\",";
  json += "\"remote_commit\":\"" + jsonEscape(remoteCommit) + "\",";
  json += "\"notes\":\"" + jsonEscape(remoteNotes) + "\",";
  json += "\"status\":\"" + jsonEscape(lastOtaStatus) + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void handleApiOtaUpdate() {
  // Check latest manifest first to get exact URL, then queue update right after sending HTTP response
  checkGitHubUpdate();
  pendingOtaUrl = remoteBinUrl.length() ? remoteBinUrl : String(OTA_DEFAULT_BIN_URL);
  pendingOtaUpdate = true;
  lastOtaStatus = "OTA started! Downloading from GitHub...";
  server.send(200, "application/json", "{\"ok\":true,\"status\":\"" + jsonEscape(lastOtaStatus) + "\"}");
}

void handleApiOtaConfig() {
  uint32_t hrs = server.arg("hours").toInt();
  bool autoInst = (server.arg("auto") == "1");
  if (hrs != 0 && hrs != 24 && hrs != 168 && hrs != 720) hrs = 24;
  saveOtaSettings(hrs, autoInst);
  lastOtaCheckMs = millis64();
  String msg = (hrs == 0)
    ? "Schedule saved: Manual only"
    : ("Schedule saved: Every " + String(hrs / 24) + " day(s), Auto-install " + (autoInst ? "ON" : "OFF"));
  lastOtaStatus = msg;
  server.send(200, "application/json", "{\"ok\":true,\"status\":\"" + jsonEscape(msg) + "\"}");
}

void clearWifiAndRestart() {
  Serial.println("[WiFi] Clearing saved credentials & rebooting into Hotspot Setup Mode...");
  prefs.begin("wifi_cfg", false);
  prefs.clear();
  prefs.end();
  showOledMessage("WIFI RESET", "Credentials cleared", "Opening Hotspot...");
  pendingRestart = true;
  restartAtMs = millis() + 1200;
}

void handleResetWifi() {
  server.send(200, "text/html", "<h3>Wi-Fi reset! Reconnect to hotspot: SmartSubMeter-Setup</h3>");
  clearWifiAndRestart();
}

// ---------------- Wi-Fi Modes ----------------
bool tryConnectSavedWifi() {
  prefs.begin("wifi_cfg", true);
  savedSsid = prefs.getString("ssid", "");
  savedPass = prefs.getString("pass", "");
  prefs.end();

  if (savedSsid.length() == 0) {
    Serial.println("[WiFi] No saved Wi-Fi credentials found.");
    return false;
  }

  Serial.println("[WiFi] Trying saved Wi-Fi -> SSID: " + savedSsid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(savedSsid.c_str(), savedPass.c_str());

  uint32_t start = millis();
  int dots = 0;
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_CONNECT_TIMEOUT_MS) {
    String dotStr = "";
    for (int i = 0; i < (dots % 4); i++) dotStr += ".";
    showOledMessage("CONNECTING WIFI", savedSsid, "Please wait" + dotStr);
    dots++;
    Serial.print(".");
    delay(400);
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[WiFi] Connected! IP: " + WiFi.localIP().toString());
    return true;
  }

  Serial.println("[WiFi] Failed to connect to saved Wi-Fi within timeout.");
  WiFi.disconnect(true);
  return false;
}

void startHotspotPortal() {
  isApMode = true;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID);
  delay(200);

  IPAddress apIP = WiFi.softAPIP();
  Serial.println("========================================");
  Serial.println("[HOTSPOT] Wi-Fi Setup Mode ACTIVE!");
  Serial.print("  Hotspot SSID: "); Serial.println(AP_SSID);
  Serial.print("  Portal URL:   http://"); Serial.println(apIP);
  Serial.println("========================================");

  scanWifiNetworks();
  dnsServer.start(DNS_PORT, "*", apIP);

  server.on("/", HTTP_GET, handlePortalRoot);
  server.on("/scan", HTTP_GET, handlePortalScan);
  server.on("/save", HTTP_POST, handlePortalSave);
  server.on("/generate_204", HTTP_GET, handleCaptiveRedirect);
  server.on("/hotspot-detect.html", HTTP_GET, handleCaptiveRedirect);
  server.on("/connecttest.txt", HTTP_GET, handleCaptiveRedirect);
  server.onNotFound(handleCaptiveRedirect);
  server.begin();

  showOledMessage("WIFI SETUP MODE", String("AP: ") + AP_SSID, String("IP: ") + apIP.toString(), "Open in Phone");
}

void startNormalDashboard() {
  isApMode = false;
  server.on("/", HTTP_GET, handleDashboardRoot);
  server.on("/api/data", HTTP_GET, handleApiData);
  server.on("/api/ota/check", HTTP_GET, handleApiOtaCheck);
  server.on("/api/ota/update", HTTP_POST, handleApiOtaUpdate);
  server.on("/api/ota/config", HTTP_POST, handleApiOtaConfig);
  server.on("/reset-wifi", HTTP_POST, handleResetWifi);
  server.begin();

  lastOtaCheckMs = millis64();
  showOledMessage("WIFI CONNECTED!", WiFi.SSID(), "IP: " + WiFi.localIP().toString(), "FW v" + String(FW_VERSION));
  delay(1500);
}

// ---------------- Meter Reading & Display ----------------
void updateMeterAndDisplay() {
  if (!oledReady) {
    oledReady = initOLED();
  }

  float v = pzem->voltage();
  if (isnan(v)) {
    meter.valid = false;
  } else {
    meter.valid = true;
    meter.voltage = v;
    meter.current = pzem->current();
    meter.power   = pzem->power();
    meter.energy  = pzem->energy();
    meter.freq    = pzem->frequency();
    meter.pf      = pzem->pf();
  }

  Serial.print("[STATUS] FW: v"); Serial.print(FW_VERSION);
  Serial.print("("); Serial.print(FW_COMMIT); Serial.print(")");
  Serial.print(" | Mode: "); Serial.print(isApMode ? "HOTSPOT" : "WIFI_OK");
  if (!isApMode && WiFi.status() == WL_CONNECTED) {
    Serial.print(" ("); Serial.print(WiFi.localIP()); Serial.print(")");
  }
  Serial.print(" | OLED: "); Serial.print(oledReady ? "OK" : "NO");
  Serial.print(" | PZEM: "); Serial.println(meter.valid ? "OK" : "NO DATA");

  if (meter.valid) {
    Serial.printf("  V: %.1f V | I: %.3f A | P: %.1f W | E: %.3f kWh | F: %.1f Hz | PF: %.2f\n",
                  meter.voltage, meter.current, meter.power, meter.energy, meter.freq, meter.pf);
  }

  if (!oledReady) return;

  if (isApMode) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("WIFI SETUP MODE");
    display.drawLine(0, 10, 127, 10, SSD1306_WHITE);
    display.setCursor(0, 15);
    display.println("Hotspot:");
    display.setCursor(0, 25);
    display.println(AP_SSID);
    display.setCursor(0, 38);
    display.print("IP: ");
    display.println(WiFi.softAPIP());
    display.setCursor(0, 53);
    if (meter.valid) {
      display.printf("V:%.0fV  P:%.1fW", meter.voltage, meter.power);
    } else {
      display.print("Connect via Phone");
    }
    display.display();
    return;
  }

  // Normal STA Connected OLED Screen
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  if (WiFi.status() == WL_CONNECTED) {
    display.print(WiFi.localIP());
  } else {
    display.print("WiFi Reconnecting");
  }
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  if (!meter.valid) {
    display.setCursor(0, 22);
    display.println("PZEM: NO DATA!");
    display.setCursor(0, 36);
    display.println("Check 220V AC");
    display.setCursor(0, 48);
    display.println("and TX/RX pins");
  } else {
    display.setCursor(0, 14);
    display.printf("V:%5.1fV", meter.voltage);
    display.setCursor(68, 14);
    display.printf("F:%4.1fHz", meter.freq);

    display.setCursor(0, 26);
    display.printf("I:%5.3fA", meter.current);
    display.setCursor(68, 26);
    display.printf("PF:%4.2f", meter.pf);

    display.setTextSize(2);
    display.setCursor(0, 38);
    display.printf("%.1f W", meter.power);

    display.setTextSize(1);
    display.setCursor(0, 56);
    display.printf("Energy: %.3f kWh", meter.energy);
  }
  display.display();
}

void checkResetButton() {
  bool pressed = (digitalRead(RESET_BTN_PIN) == LOW);
  if (pressed && !btnWasPressed) {
    btnWasPressed = true;
    btnPressStartMs = millis();
  } else if (pressed && btnWasPressed) {
    if (millis() - btnPressStartMs >= 3000) {
      btnWasPressed = false;
      clearWifiAndRestart();
    }
  } else {
    btnWasPressed = false;
  }
}

void checkScheduledOta() {
  if (isApMode || otaIntervalHours == 0 || WiFi.status() != WL_CONNECTED) return;
  uint64_t intervalMs = (uint64_t)otaIntervalHours * 3600000ULL;
  uint64_t now = millis64();
  if (now - lastOtaCheckMs >= intervalMs) {
    lastOtaCheckMs = now;
    if (checkGitHubUpdate() && updateAvailable && otaAutoInstall) {
      performOtaUpdate(remoteBinUrl);
    }
  }
}

// ---------------- Arduino Lifecycle ----------------
void setup() {
  Serial.begin(115200);
  delay(600);
  pinMode(RESET_BTN_PIN, INPUT_PULLUP);
  prevMillis32 = millis();
  loadOtaSettings();

  Serial.println("\n==========================================");
  Serial.print("  Smart Sub-Meter v"); Serial.print(FW_VERSION);
  Serial.print(" ("); Serial.print(FW_COMMIT); Serial.println(")");
  Serial.println("==========================================");

  // Init OLED
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
  oledReady = initOLED();
  Serial.println(oledReady ? "[OLED] OK" : "[OLED] Not detected yet");

  // Init PZEM-004T on Serial2 inside setup()
  Serial2.begin(9600, SERIAL_8N1, PZEM_RX_PIN, PZEM_TX_PIN);
  delay(150);
  pzem = new PZEM004Tv30(Serial2, PZEM_RX_PIN, PZEM_TX_PIN);

  if (tryConnectSavedWifi()) {
    startNormalDashboard();
  } else {
    startHotspotPortal();
  }
}

void loop() {
  millis64(); // keep 64-bit uptime updated

  if (pendingRestart && millis() >= restartAtMs) {
    ESP.restart();
  }

  if (pendingOtaUpdate) {
    pendingOtaUpdate = false;
    delay(400); // allow HTTP response to flush cleanly
    performOtaUpdate(pendingOtaUrl);
  }

  if (isApMode) {
    dnsServer.processNextRequest();
  }
  server.handleClient();
  checkResetButton();
  checkScheduledOta();

  if (millis() - lastSensorReadMs >= 2000) {
    lastSensorReadMs = millis();
    updateMeterAndDisplay();
  }
}
