#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <PZEM004Tv30.h>

// ESP32 Serial2 pins for PZEM-004T
#define PZEM_RX_PIN 16
#define PZEM_TX_PIN 17

// ESP32 I2C pins for 0.96" OLED
#define OLED_SDA_PIN 21
#define OLED_SCL_PIN 22
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
PZEM004Tv30* pzem = nullptr;

bool oledReady = false;
uint8_t oledAddr = 0x3C;

bool initOLED() {
  uint8_t candidates[2] = {0x3C, 0x3D};
  for (int i = 0; i < 2; i++) {
    Wire.beginTransmission(candidates[i]);
    if (Wire.endTransmission() == 0) {
      oledAddr = candidates[i];
      if (display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
        display.clearDisplay();
        display.setTextColor(SSD1306_WHITE);
        display.setTextSize(1);
        display.setCursor(10, 20);
        display.println("SMART SUB-METER");
        display.setCursor(18, 36);
        display.println("Initializing...");
        display.display();
        return true;
      }
    }
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(800);

  Serial.println("========================================");
  Serial.println("  ESP32 + PZEM-004T + 0.96\" OLED Test");
  Serial.println("========================================");

  // Initialize I2C & OLED
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
  oledReady = initOLED();
  if (oledReady) {
    Serial.print("[OLED] OK! Found at I2C address 0x");
    Serial.println(oledAddr, HEX);
  } else {
    Serial.println("[OLED] Not detected yet (check SDA=GPIO21, SCL=GPIO22, VCC=3.3V, GND)");
  }

  // Initialize Serial2 & PZEM inside setup() (safe for ESP32 Core 4.x)
  Serial2.begin(9600, SERIAL_8N1, PZEM_RX_PIN, PZEM_TX_PIN);
  delay(200);
  pzem = new PZEM004Tv30(Serial2, PZEM_RX_PIN, PZEM_TX_PIN);

  Serial.print("[PZEM] Address: 0x");
  Serial.println(pzem->readAddress(), HEX);
}

void loop() {
  // Retry OLED detection automatically if it wasn't connected at boot
  if (!oledReady) {
    oledReady = initOLED();
    if (oledReady) {
      Serial.print("[OLED] Connected! Address: 0x");
      Serial.println(oledAddr, HEX);
    }
  }

  float voltage = pzem->voltage();
  float current = pzem->current();
  float power   = pzem->power();
  float energy  = pzem->energy();
  float freq    = pzem->frequency();
  float pf      = pzem->pf();

  bool pzemOk = !isnan(voltage);

  // Print to Serial Monitor
  Serial.print("[STATUS] OLED: ");
  Serial.print(oledReady ? "OK" : "NOT FOUND");
  Serial.print(" | PZEM: ");
  Serial.println(pzemOk ? "OK" : "NO DATA");

  if (pzemOk) {
    Serial.printf("  V: %.1f V | I: %.3f A | P: %.1f W | E: %.3f kWh | F: %.1f Hz | PF: %.2f\n",
                  voltage, current, power, energy, freq, pf);
  }

  // Render on OLED
  if (oledReady) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);

    // Header
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("SMART SUB-METER");
    display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

    if (!pzemOk) {
      display.setCursor(0, 22);
      display.println("PZEM: NO DATA!");
      display.setCursor(0, 36);
      display.println("Check 220V AC");
      display.setCursor(0, 48);
      display.println("and TX/RX pins");
    } else {
      // Row 1: Voltage & Frequency
      display.setCursor(0, 14);
      display.printf("V:%5.1fV", voltage);
      display.setCursor(68, 14);
      display.printf("F:%4.1fHz", freq);

      // Row 2: Current & PF
      display.setCursor(0, 26);
      display.printf("I:%5.3fA", current);
      display.setCursor(68, 26);
      display.printf("PF:%4.2f", pf);

      // Row 3: Power (highlighted larger font)
      display.setTextSize(2);
      display.setCursor(0, 38);
      display.printf("%.1f W", power);

      // Row 4: Energy
      display.setTextSize(1);
      display.setCursor(0, 56);
      display.printf("Energy: %.3f kWh", energy);
    }

    display.display();
  }

  delay(1500);
}
