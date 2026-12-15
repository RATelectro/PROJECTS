/*
 * oled_i2c_test.ino -- standalone I2C scan + OLED bring-up for ESP32-C3
 *
 * 1. Scans the I2C bus at 100 kHz, prints every address that ACKs to Serial.
 * 2. Tries to initialize an SSD1306 (128x32 and 128x64) -- but ONLY at the
 *    addresses an SSD1306 can actually have: 0x3C or 0x3D.
 *
 * Why the address check matters:
 *   Adafruit_SSD1306::begin() just writes the init command sequence and
 *   trusts that the bytes get ACKed -- the SSD1306 has no readable ID
 *   register over I2C. ANY device that ACKs writes (e.g. the PCF8574 LCD
 *   backpack at 0x27) makes begin() return true, so the previous version
 *   of this sketch "found" an OLED at 0x27 with the OLED unplugged.
 *   That ACK was the LCD, not the OLED.
 *
 * Wiring (same as heater_controller):
 *   SDA -> GPIO20, SCL -> GPIO21, VCC -> 3.3V (some modules want 5V - try both)
 *
 * Serial: native USB ("USB CDC On Boot: Enabled"), 115200, because
 * GPIO20/21 are also UART0 RX/TX.
 *
 * Library: Adafruit SSD1306 (+ Adafruit GFX).
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define PIN_SDA   20
#define PIN_SCL   21

// SSD1306 OLEDs only ever ship at these two addresses.
const uint8_t OLED_ADDRS[] = {0x3C, 0x3D};

// Small SSD1306 OLEDs come in both heights; try both if the panel is blank.
const int HEIGHTS[] = {32, 64};
const int N_HEIGHTS = sizeof(HEIGHTS) / sizeof(HEIGHTS[0]);

bool displayFound = false;
uint8_t foundAddr = 0;
int  foundH       = 0;
unsigned long lastScan = 0;

void setup() {
  Serial.begin(115200);
  delay(1500);   // give USB CDC time to attach
  Serial.println("\n--- OLED I2C test: 100 kHz scan ---");
  Serial.println("(OLED = 0x3C/0x3D; 0x27 is the LCD backpack, not the OLED)");

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);   // 100 kHz, as requested
}

bool i2cAcked(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

bool isOledAddr(uint8_t addr) {
  for (uint8_t i = 0; i < sizeof(OLED_ADDRS); i++)
    if (OLED_ADDRS[i] == addr) return true;
  return false;
}

void showOnOled(Adafruit_SSD1306& d, uint8_t addr, int h) {
  d.clearDisplay();
  d.setTextSize(1);
  d.setTextColor(SSD1306_WHITE);
  d.setCursor(0, 0);
  d.println("OLED found!");
  d.print("addr 0x");
  d.println(addr, HEX);
  d.print("128x");
  d.print(h);
  d.println(" SSD1306");
  d.println("working :)");
  d.display();
}

bool tryOled(uint8_t addr) {
  for (int i = 0; i < N_HEIGHTS; i++) {
    Adafruit_SSD1306 d(128, HEIGHTS[i], &Wire, -1);
    if (d.begin(addr)) {
      Serial.printf("  -> SSD1306 128x%d init OK!\n", HEIGHTS[i]);
      showOnOled(d, addr, HEIGHTS[i]);
      displayFound = true;
      foundAddr = addr;
      foundH    = HEIGHTS[i];
      lastScan  = millis();
      return true;
    }
  }
  return false;
}

void loop() {
  if (displayFound) {
    // Keep alive: re-show the address; if the OLED vanishes, resume scanning.
    if (millis() - lastScan >= 3000) {
      lastScan = millis();
      Adafruit_SSD1306 d(128, foundH, &Wire, -1);
      if (i2cAcked(foundAddr) && d.begin(foundAddr)) {
        showOnOled(d, foundAddr, foundH);
        Serial.printf("OLED OK at 0x%02X (128x%d)\n", foundAddr, foundH);
      } else {
        Serial.printf("OLED at 0x%02X stopped answering, rescanning...\n", foundAddr);
        displayFound = false;
      }
    }
    return;
  }

  Serial.println("Scanning 0x03..0x77 ...");
  bool anyAck = false;

  for (uint8_t addr = 0x03; addr < 0x78; addr++) {
    if (i2cAcked(addr)) {
      anyAck = true;
      Serial.printf("ACK at 0x%02X", addr);

      if (!isOledAddr(addr)) {
        if (addr >= 0x20 && addr <= 0x27)
          Serial.println("  -> PCF8574 LCD backpack (NOT the OLED)");
        else
          Serial.println("  (other I2C device, not an SSD1306 address)");
        continue;
      }
      if (tryOled(addr)) return;
      Serial.println("  (ACKs at an OLED address, but SSD1306 init failed)");
    }
  }

  if (!anyAck) {
    Serial.println("Nothing ACKed. Check wiring (SDA=20/SCL=21),");
    Serial.println("pull-ups, and whether the module needs 5V on VCC.");
  }
  Serial.println("Rescanning in 3 s ...\n");
  delay(3000);
}
