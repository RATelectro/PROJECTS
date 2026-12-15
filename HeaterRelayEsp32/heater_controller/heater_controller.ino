/*
 * heater_controller.ino  --  ESP32-C3 room heater controller
 *
 * Peripherals (identified from photos):
 *  - 1602 LCD, PCF8574 I2C backpack "LCM IIC V2"     (default addr 0x27)
 *  - 0.91" 128x32 SSD1306 I2C OLED                    (default addr 0x3C)
 *  - DS18B20 temperature module (YWRobot, DAT/VCC/GND)
 *  - DHT11 humidity sensor ("moisture", DAT/VCC/GND)
 *  - Relay module, ACTIVE LOW: GPIO LOW = heater ON, HIGH = heater OFF
 *  - 8x WS2812B LED strip (temperature color indicator)
 *
 * Libraries to install from Library Manager:
 *  - LiquidCrystal_I2C      (Frank de Brabander)
 *  - Adafruit SSD1306       (+ Adafruit GFX, installed automatically)
 *  - DHT sensor library     (Adafruit)
 *  - DallasTemperature      (Miles Burton)
 *  - OneWire                (Paul Stoffregen / Jim Studt)
 *  - PID                    (Brett Beauregard, "PID_v1")
 *  - NimBLE-Arduino         (h2zero)   <-- needed because ESP32-C3 has BLE
 *                                          only, no Bluetooth Classic
 *  - FastLED                (Daniel Garcia)
 *
 * PIN NOTES (ESP32-C3):
 *  - GPIO20/21 double as UART0 RX/TX. The I2C bus lives there, so the serial
 *    console must go over native USB: build with "USB CDC On Boot: Enabled".
 *  - GPIO2 is a strapping pin too; the WS2812B data input is high-Z and does
 *    not disturb boot.
 *
 * Settings are changed over BLE only (see commands below); there is no keypad.
 *
 * BLE UART commands (Nordic UART service, write to RX / read from TX):
 *   STATUS            -> immediate telemetry reply (no flash write)
 *   RELAY:ON          -> manual override, heater on
 *   RELAY:OFF         -> manual override, heater off
 *   RELAY:AUTO        -> back to automatic (thresholds / PID)
 *   PID:1 / PID:0     -> enable / disable PID
 *   TLOW:20.5         -> temperature LOW threshold (heater ON below this)
 *   THIGH:24.0        -> temperature HIGH threshold (heater OFF above this)
 *   HLOW:35.0 HHIGH:60.0   -> humidity thresholds
 *   KP:50.0 KI:0.3 KD:15.0 -> PID coefficients
 *   SAVE              -> write settings to flash (mutating commands auto-save)
 *   LOG               -> stream the 7-day history log (see below)
 *
 * History log: every 5 min a sample (temp, humidity, heater output) is stored
 *  in a ring buffer of 2016 samples = 7 days, persisted to NVS in 1 KB chunks
 *  (one chunk rewrite per sample, so flash wear stays low). Samples carry no
 *  absolute time (no RTC): the phone anchors the newest sample to "now" and
 *  steps back in 5-minute increments, so power-off gaps are silently absorbed.
 *  LOG answers with "LOG:BEGIN;N:n;CAP:2016;STEP:300", then lines
 *  "L:t,h,o;t,h,o;..." (8 samples per line, oldest first, 'x' = invalid),
 *  then "LOG:END".
 *
 * Telemetry also carries the PID internals: PP / II / DD = proportional,
 * integral and derivative contributions to OUT (mirrored from PID_v1 math).
 *
 * Heater control (600 W heater, ~5 m2 balcony, winter):
 *  - Bang-bang mode: heater ON below TEMP LOW, OFF above TEMP HIGH, with a
 *    minimum ON time of 5 min and minimum OFF time of 2 min so the heater
 *    never short-cycles. A deferred change is shown as '*' on the displays.
 *  - Overheat ceiling: temperature above TEMP HIGH + 1.5 C forces the heater
 *    OFF even inside the minimum-ON window.
 *  - PID mode: time-proportioned over a 60 s window (kind to mechanical
 *    relays), shortest pulse clamped to 15 s. Setpoint = mid-band.
 *  - Fail-safe: heater OFF if the DS18B20 goes missing or reads >45 C.
 */

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>
#include <PID_v1.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <FastLED.h>

// ------------------------------ Pin map ------------------------------
#define PIN_SDA      20     // I2C bus: LCD + OLED share it (= UART0 RX, see notes)
#define PIN_SCL      21     //                            (= UART0 TX, see notes)
#define PIN_DS18B20  4      // OneWire temperature
#define PIN_DHT      3      // DHT11 humidity
#define PIN_RELAY    1      // ACTIVE LOW: LOW = heater ON
#define LED_DATA     2      // WS2812B strip data

#define NUM_LEDS        8
#define LED_BRIGHTNESS  15    // 0..255 global dimmer, 15 = night-friendly
#define LED_COLD_C      3.0f  // at/below this: full blue
#define LED_WARM_C      20.0f // at/above this: full warm orange

#define LCD_ADDR     0x27
#define OLED_ADDR    0x3C
#define OLED_W       128
#define OLED_H       32

#define SAFETY_MAX_C       45.0f   // hard cutoff, deg C
#define OVERHEAT_MARGIN_C  1.5f    // soft cutoff = tempHigh + this
#define MIN_HEAT_ON_MS     (5UL*60*1000)  // anti short-cycle: min heater ON
#define MIN_HEAT_OFF_MS    (2UL*60*1000)  //                 and min OFF
#define PID_WINDOW_MS      60000UL        // time-proportioning window
#define MIN_PID_PULSE_MS   15000UL        // shortest burst inside a window

#define LOG_INTERVAL_MS    300000UL       // 5 min between history samples
#define LOG_CAP            2016           // 7 days * 24 h * 12 samples/h
#define LOG_CHUNK          252            // samples per NVS blob (1008 bytes)
#define LOG_CHUNKS         (LOG_CAP / LOG_CHUNK)
#define LOG_T_INVALID      0x7FFF         // int16 marker: sensor read failed
#define LOG_H_INVALID      0xFF           // uint8 marker

// --------------------------- Settings / NVS --------------------------
struct Settings {
  float tempLow   = 20.0f;   // heater ON below this
  float tempHigh  = 24.0f;   // heater OFF above this
  float humLow    = 35.0f;
  float humHigh   = 60.0f;
  bool  pidOn     = false;
  // For a 600 W heater in a ~5 m2 balcony (~12-13 m3, very fast process):
  // Kp=50 gives full output ~5 C below setpoint, Ki=0.3 walks the output to
  // the steady-state duty in a few minutes, Kd=15 mildly damps the approach.
  double Kp = 50.0, Ki = 0.3, Kd = 15.0;
  bool  relayManual     = false;
  bool  relayManualHeat = false;
} S;

Preferences prefs;

// defined further below, used earlier:
void blePrint(const char* s);
void sendBleStatus();
extern bool bleConnected;
void loadSettings() {
  prefs.begin("heater", true);
  size_t len = prefs.getBytesLength("cfg");
  if (len == sizeof(S)) prefs.getBytes("cfg", &S, sizeof(S));
  prefs.end();
}
void saveSettings() {
  prefs.begin("heater", false);
  prefs.putBytes("cfg", &S, sizeof(S));
  prefs.end();
}

// ------------------------------ Displays -----------------------------
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
Adafruit_SSD1306  oled(OLED_W, OLED_H, &Wire, -1);

// ------------------------------- Sensors -----------------------------
OneWire           oneWire(PIN_DS18B20);
DallasTemperature tempSensor(&oneWire);
DHT               dht(PIN_DHT, DHT11);

float temperature = NAN, humidity = NAN;
bool  tempValid = false, humValid = false;
unsigned long lastSensorRead = 0;

// ------------------------- Relay + anti short-cycle ------------------
bool heaterOn = false;
bool pendingHeat = false, hasPending = false;  // deferred automatic change
// Starts "long ago" (unsigned wraparound) so the first automatic switch at
// boot is not blocked by the minimum OFF time.
unsigned long lastRelaySwitch = 0 - MIN_HEAT_ON_MS;

void applyRelay(bool heatOn) {
  if (heatOn == heaterOn) return;
  heaterOn = heatOn;
  digitalWrite(PIN_RELAY, heatOn ? LOW : HIGH);  // module is active-low
  lastRelaySwitch = millis();
}

void setRelay(bool heatOn) {          // immediate: boot, manual, safety
  applyRelay(heatOn);
  hasPending = false;
}

// Automatic path: a state change is applied only once the minimum ON/OFF
// time of the current state has elapsed; otherwise it stays pending.
void requestHeat(bool heatOn) {
  if (heatOn == heaterOn) { hasPending = false; return; }
  unsigned long minWait = heaterOn ? MIN_HEAT_ON_MS : MIN_HEAT_OFF_MS;
  if (millis() - lastRelaySwitch >= minWait) { applyRelay(heatOn); hasPending = false; }
  else { pendingHeat = heatOn; hasPending = true; }
}

void servicePendingHeat() {
  if (!hasPending) return;
  if (pendingHeat == heaterOn) { hasPending = false; return; }
  unsigned long minWait = heaterOn ? MIN_HEAT_ON_MS : MIN_HEAT_OFF_MS;
  if (millis() - lastRelaySwitch >= minWait) { applyRelay(pendingHeat); hasPending = false; }
}

// ------------------------------ LED strip -----------------------------
CRGB leds[NUM_LEDS];

void setupLeds() {
  FastLED.addLeds<WS2812B, LED_DATA, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(LED_BRIGHTNESS);
  fill_solid(leds, NUM_LEDS, CRGB::Black);   // LEDs off at boot
  FastLED.show();
}

// Blue at <= LED_COLD_C, warm orange at >= LED_WARM_C, blended in between.
void updateLeds() {
  if (!tempValid) {
    fill_solid(leds, NUM_LEDS, CRGB::Black);
  } else {
    float t = constrain(temperature, LED_COLD_C, LED_WARM_C);
    fract8 amt = (uint8_t)((t - LED_COLD_C) * 255.0f / (LED_WARM_C - LED_COLD_C));
    fill_solid(leds, NUM_LEDS, blend(CRGB(0, 0, 255), CRGB(255, 80, 0), amt));
  }
  FastLED.show();
}

// ------------------------------- PID ---------------------------------
// PID over a 0..255 output; the relay is time-proportioned inside
// PID_WINDOW_MS so a mechanical relay sees very slow PWM.
double pidIn = 0, pidOut = 0, pidSp = 22.0;
PID myPID(&pidIn, &pidOut, &pidSp, S.Kp, S.Ki, S.Kd, DIRECT);
unsigned long pidWindowStart = 0;

// Mirror of PID_v1's internal terms (same math, same clamps), for telemetry.
double pTerm = 0, iTerm = 0, dTerm = 0, lastPidIn = 0;

// Tune in this order: raise Kp until it oscillates, halve it, then raise
// Ki to kill the residual offset, then add Kd if it overshoots.

void runPidControl() {
  pidIn = temperature;
  pidSp = (S.tempLow + S.tempHigh) / 2.0f;   // hold mid-band
  if (myPID.Compute()) {                     // keep the mirror in lock-step
    double err = pidSp - pidIn;              // (sample time is 1 s, so
    pTerm = S.Kp * err;                      //  ki = Ki, kd = Kd)
    iTerm = constrain(iTerm + S.Ki * err, 0.0, 255.0);
    dTerm = -S.Kd * (pidIn - lastPidIn);
    lastPidIn = pidIn;
  }

  unsigned long now = millis();
  if (now - pidWindowStart >= PID_WINDOW_MS) {
    pidWindowStart += PID_WINDOW_MS;
    if (now - pidWindowStart > PID_WINDOW_MS) pidWindowStart = now; // sync lost
  }
  double onMs = pidOut / 255.0 * (double)PID_WINDOW_MS;   // duty -> ms
  if (onMs > 0.0 && onMs < (double)MIN_PID_PULSE_MS) onMs = MIN_PID_PULSE_MS;
  if (onMs > (double)(PID_WINDOW_MS - MIN_PID_PULSE_MS)) onMs = PID_WINDOW_MS;
  applyRelay((double)(now - pidWindowStart) < onMs);
}

// --------------------------- History log -----------------------------
// Ring buffer of 4-byte samples: int16 temp*100 (LE), uint8 humidity,
// uint8 heater output (PID duty, or 0/255 in bang-bang).
uint8_t  logBuf[LOG_CAP * 4];
uint16_t logWritePos = 0, logCount = 0;

void persistLogChunk(uint16_t chunk) {
  prefs.begin("heaterlog", false);
  char key[6];
  snprintf(key, sizeof(key), "log%u", chunk);
  prefs.putBytes(key, logBuf + chunk * LOG_CHUNK * 4, LOG_CHUNK * 4);
  uint32_t meta[2] = { logWritePos, logCount };
  prefs.putBytes("meta", meta, sizeof(meta));
  prefs.end();
}

void loadLog() {
  prefs.begin("heaterlog", true);
  uint32_t meta[2] = { 0, 0 };
  if (prefs.getBytes("meta", meta, sizeof(meta)) == sizeof(meta) &&
      meta[0] < LOG_CAP && meta[1] <= LOG_CAP) {
    logWritePos = (uint16_t)meta[0];
    logCount    = (uint16_t)meta[1];
    for (uint16_t c = 0; c < LOG_CHUNKS; c++) {
      char key[6];
      snprintf(key, sizeof(key), "log%u", c);
      prefs.getBytes(key, logBuf + c * LOG_CHUNK * 4, LOG_CHUNK * 4);
    }
  }
  prefs.end();
}

void logAddSample() {
  uint16_t idx = logWritePos;
  int16_t t100 = tempValid ? (int16_t)roundf(temperature * 100.0f)
                           : (int16_t)LOG_T_INVALID;
  uint8_t h = humValid ? (uint8_t)constrain((int)roundf(humidity), 0, 254)
                       : (uint8_t)LOG_H_INVALID;
  uint8_t o = S.pidOn ? (uint8_t)constrain((int)pidOut, 0, 255)
                      : (heaterOn ? 255 : 0);
  logBuf[idx*4+0] = (uint8_t)((uint16_t)t100 & 0xFF);
  logBuf[idx*4+1] = (uint8_t)((uint16_t)t100 >> 8);
  logBuf[idx*4+2] = h;
  logBuf[idx*4+3] = o;
  logWritePos = (logWritePos + 1) % LOG_CAP;
  if (logCount < LOG_CAP) logCount++;
  persistLogChunk(idx / LOG_CHUNK);      // 1 KB rewrite, meta included
}

// "LOG" command: stream oldest->newest, 8 samples per notify, paced so the
// BLE stack isn't flooded. 'x' marks an invalid sensor reading.
int logDumpNext = -1;                    // -1 = idle
unsigned long lastLogLineMs = 0;

void startLogDump() {
  char hdr[48];
  snprintf(hdr, sizeof(hdr), "LOG:BEGIN;N:%u;CAP:%u;STEP:300\r\n",
           logCount, LOG_CAP);
  blePrint(hdr);
  logDumpNext = 0;
  lastLogLineMs = 0;
}

void pumpLogDump() {
  if (logDumpNext < 0) return;
  if (!bleConnected) { logDumpNext = -1; return; }
  if (millis() - lastLogLineMs < 15) return;
  lastLogLineMs = millis();

  if ((uint16_t)logDumpNext >= logCount) {
    blePrint("LOG:END\r\n");
    logDumpNext = -1;
    return;
  }
  char line[140];
  int pos = snprintf(line, sizeof(line), "L:");
  uint16_t oldest = (logWritePos + LOG_CAP - logCount) % LOG_CAP;
  int n = min(8, (int)logCount - logDumpNext);
  for (int k = 0; k < n; k++) {
    uint16_t idx = (oldest + logDumpNext + k) % LOG_CAP;
    int16_t t100 = (int16_t)(logBuf[idx*4] | ((uint16_t)logBuf[idx*4+1] << 8));
    uint8_t h = logBuf[idx*4+2], o = logBuf[idx*4+3];
    if (t100 == (int16_t)LOG_T_INVALID) pos += snprintf(line+pos, sizeof(line)-pos, "x");
    else pos += snprintf(line+pos, sizeof(line)-pos, "%.2f", t100 / 100.0);
    if (h == LOG_H_INVALID) pos += snprintf(line+pos, sizeof(line)-pos, ",x");
    else pos += snprintf(line+pos, sizeof(line)-pos, ",%u", h);
    pos += snprintf(line+pos, sizeof(line)-pos, ",%u;", o);
  }
  snprintf(line+pos, sizeof(line)-pos, "\r\n");
  blePrint(line);
  logDumpNext += n;
}

// --------------------------- Threshold events ------------------------
enum ThresholdID { TH_TEMP_LOW, TH_TEMP_HIGH, TH_HUM_LOW, TH_HUM_HIGH };
const uint8_t TH_COUNT = 4;
bool thState[TH_COUNT] = { false, false, false, false };

/*
 * THE action function. Fires once on each threshold crossing.
 * Add whatever side-effects you want inside the cases.
 */
void action(uint8_t which, bool active) {
  switch (which) {
    case TH_TEMP_LOW:                       // room got cold
      if (active) requestHeat(true);        // start heating (respects min OFF)
      break;
    case TH_TEMP_HIGH:                      // room got warm
      if (active) requestHeat(false);       // stop heating (respects min ON)
      break;
    case TH_HUM_LOW:                        // air too dry
      // TODO: hook for a humidifier, or just leave as a notification
      break;
    case TH_HUM_HIGH:                       // air too humid
      // TODO: hook for a dehumidifier / ventilation
      break;
  }
  char msg[48];
  const char* names[4] = { "TEMP_LOW", "TEMP_HIGH", "HUM_LOW", "HUM_HIGH" };
  snprintf(msg, sizeof(msg), "EVENT:%s:%s\r\n",
           names[which], active ? "REACHED" : "CLEARED");
  blePrint(msg);
  Serial.print(msg);
}

// Rising/falling edge detection with hysteresis on the whole band.
// Temperature edges drive the relay: only called in bang-bang auto mode.
void checkTempThresholds() {
  if (temperature <  S.tempLow  && !thState[TH_TEMP_LOW])  { thState[TH_TEMP_LOW]  = true;  action(TH_TEMP_LOW,  true);  }
  if (temperature >= S.tempLow  &&  thState[TH_TEMP_LOW])  { thState[TH_TEMP_LOW]  = false; action(TH_TEMP_LOW,  false); }
  if (temperature >  S.tempHigh && !thState[TH_TEMP_HIGH]) { thState[TH_TEMP_HIGH] = true;  action(TH_TEMP_HIGH, true);  }
  if (temperature <= S.tempHigh &&  thState[TH_TEMP_HIGH]) { thState[TH_TEMP_HIGH] = false; action(TH_TEMP_HIGH, false); }
}

// Humidity edges are pure notifications: they fire in EVERY mode.
void checkHumThresholds() {
  if (!humValid) return;
  if (humidity <  S.humLow  && !thState[TH_HUM_LOW])  { thState[TH_HUM_LOW]  = true;  action(TH_HUM_LOW,  true);  }
  if (humidity >= S.humLow  &&  thState[TH_HUM_LOW])  { thState[TH_HUM_LOW]  = false; action(TH_HUM_LOW,  false); }
  if (humidity >  S.humHigh && !thState[TH_HUM_HIGH]) { thState[TH_HUM_HIGH] = true;  action(TH_HUM_HIGH, true);  }
  if (humidity <= S.humHigh &&  thState[TH_HUM_HIGH]) { thState[TH_HUM_HIGH] = false; action(TH_HUM_HIGH, false); }
}

// Decides who drives the relay this cycle. Safety always wins.
void updateControl() {
  checkHumThresholds();                     // independent of the temp sensor

  // fail-safe: dead temperature sensor or runaway heat -> heater off
  if (!tempValid || temperature > SAFETY_MAX_C) { setRelay(false); return; }

  if (S.relayManual) { setRelay(S.relayManualHeat); return; }

  static bool pidWasOn = false;
  if (S.pidOn && !pidWasOn) {               // fresh PID start, bumpless from 0
    pidOut = 0;
    pTerm = iTerm = dTerm = 0;
    lastPidIn = temperature;
    myPID.SetMode(MANUAL);
    myPID.SetMode(AUTOMATIC);               // PID_v1 re-inits on this edge
    pidWindowStart = millis();
    hasPending = false;
  }
  pidWasOn = S.pidOn;
  if (!S.pidOn) { pidOut = 0; pTerm = iTerm = dTerm = 0; }

  // soft ceiling: even a pending minimum-ON must not cook the room
  if (temperature > S.tempHigh + OVERHEAT_MARGIN_C) { setRelay(false); return; }

  if (S.pidOn) runPidControl();             // PID owns the relay
  else         checkTempThresholds();       // hysteresis actions own the relay

  servicePendingHeat();
}

// ------------------------------- BLE ---------------------------------
// Nordic UART service: central writes commands to RX, we notify on TX.
#define BLE_SVC "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_RX  "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_TX  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

NimBLEServer*         bleServer = nullptr;
NimBLECharacteristic* bleTx   = nullptr;
bool bleConnected = false;

void blePrint(const char* s) {
  if (bleConnected && bleTx) {
    bleTx->setValue((uint8_t*)s, strlen(s));
    bleTx->notify();
  }
}

// NimBLE-Arduino 2.x changed callback signatures; support both 1.x and 2.x+.
// 1.x: NIMBLE_VERSION_CODE, 2.x+: NIMBLE_CPP_VERSION (defined in NimBLECppVersion.h).
#if defined(NIMBLE_CPP_VERSION) && NIMBLE_CPP_VERSION >= NIMBLE_CPP_VERSION_VAL(2, 0, 0)
class BleServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& connInfo) override { bleConnected = true; }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& connInfo, int reason) override {
    bleConnected = false;
    NimBLEDevice::startAdvertising();
  }
};
#else
class BleServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s) override { bleConnected = true; }
  void onDisconnect(NimBLEServer* s) override {
    bleConnected = false;
    NimBLEDevice::startAdvertising();
  }
};
#endif

void handleBleCommand(String s) {
  s.trim(); s.toUpperCase();
  if      (s == "STATUS")   { sendBleStatus(); return; }   // no flash write
  else if (s == "LOG")      { startLogDump(); return; }    // stream, no flash write
  else if (s == "RELAY:ON")  { S.relayManual = true;  S.relayManualHeat = true;  }
  else if (s == "RELAY:OFF") { S.relayManual = true;  S.relayManualHeat = false; }
  else if (s == "RELAY:AUTO"){ S.relayManual = false; }
  else if (s == "PID:1")     S.pidOn = true;
  else if (s == "PID:0")     S.pidOn = false;
  else if (s.startsWith("TLOW:"))  S.tempLow  = constrain(s.substring(5).toFloat(), -20.0f, SAFETY_MAX_C);
  else if (s.startsWith("THIGH:")) S.tempHigh = constrain(s.substring(6).toFloat(), -20.0f, SAFETY_MAX_C);
  else if (s.startsWith("HLOW:"))  S.humLow   = constrain(s.substring(5).toFloat(), 0.0f, 100.0f);
  else if (s.startsWith("HHIGH:")) S.humHigh  = constrain(s.substring(6).toFloat(), 0.0f, 100.0f);
  else if (s.startsWith("KP:"))    S.Kp = constrain(s.substring(3).toFloat(), 0.0f, 9999.0f);
  else if (s.startsWith("KI:"))    S.Ki = constrain(s.substring(3).toFloat(), 0.0f, 9999.0f);
  else if (s.startsWith("KD:"))    S.Kd = constrain(s.substring(3).toFloat(), 0.0f, 9999.0f);
  else if (s == "SAVE")            saveSettings();
  else { blePrint("ERR: unknown command\r\n"); return; }
  myPID.SetTunings(S.Kp, S.Ki, S.Kd);
  saveSettings();
  blePrint("OK\r\n");
}

class BleRxCB : public NimBLECharacteristicCallbacks {
#if defined(NIMBLE_CPP_VERSION) && NIMBLE_CPP_VERSION >= NIMBLE_CPP_VERSION_VAL(2, 0, 0)
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& connInfo) override {
#else
  void onWrite(NimBLECharacteristic* c) override {
#endif
    handleBleCommand(c->getValue().c_str());
  }
};

// ------------------------------ Displays -----------------------------
void drawDisplays() {
  // ---- LCD 16x2 ----
  char tbuf[10], hbuf[8], buf[17];
  lcd.setCursor(0, 0);
  if (tempValid) snprintf(tbuf, sizeof(tbuf), "T:%.1f\xdf" "C", (double)temperature);
  else           snprintf(tbuf, sizeof(tbuf), "T:----");
  lcd.print(tbuf);
  for (uint8_t i = strlen(tbuf); i < 9; i++) lcd.write(' ');   // erase residue
  lcd.setCursor(9, 0);
  if (humValid)  snprintf(hbuf, sizeof(hbuf), "H:%.0f%%", (double)humidity);
  else           snprintf(hbuf, sizeof(hbuf), "H:--%");
  lcd.print(hbuf);
  for (uint8_t i = strlen(hbuf); i < 7; i++) lcd.write(' ');

  lcd.setCursor(0, 1);
  const char* mode = S.relayManual ? "MAN" : (S.pidOn ? "PID" : "AUTO");
  snprintf(buf, sizeof(buf), "HEAT:%-3s %-4s", heaterOn ? "ON" : "OFF", mode);
  uint8_t len = strlen(buf);
  while (len < 15) buf[len++] = ' ';
  buf[15] = hasPending ? '*' : ' ';       // '*' = change waiting on min ON/OFF
  buf[16] = '\0';
  lcd.print(buf);

  // ---- OLED 128x32 ----
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.print(tempValid ? "T:" + String(temperature, 1) + " C" : "T:--");
  oled.setCursor(70, 0);
  oled.print(heaterOn ? "HEAT ON" : "OFF");
  if (hasPending) oled.print("*");
  oled.setCursor(0, 10);
  oled.print(humValid ? "H:" + String(humidity, 0) + " %" : "H:--");
  oled.setCursor(70, 10);
  oled.print(S.pidOn ? "PID" : (S.relayManual ? "MAN" : "AUTO"));
  oled.setCursor(0, 20);
  oled.print("L" + String(S.tempLow, 1) + " H" + String(S.tempHigh, 1));
  oled.setCursor(70, 20);
  oled.print(bleConnected ? "BLE" : "   ");
  oled.display();
}

void sendBleStatus() {
  if (!bleConnected) return;
  char tb[12], hb[12], buf[192];
  if (tempValid) snprintf(tb, sizeof(tb), "%.1f", (double)temperature);
  else           snprintf(tb, sizeof(tb), "--");
  if (humValid)  snprintf(hb, sizeof(hb), "%.0f", (double)humidity);
  else           snprintf(hb, sizeof(hb), "--");
  snprintf(buf, sizeof(buf),
    "T:%s;H:%s;REL:%d;MAN:%d;PID:%d;OUT:%.0f;PP:%.1f;II:%.1f;DD:%.1f;TLOW:%.1f;THIGH:%.1f;HLOW:%.0f;HHIGH:%.0f\r\n",
    tb, hb, heaterOn ? 1 : 0, S.relayManual ? 1 : 0, S.pidOn ? 1 : 0,
    pidOut, pTerm, iTerm, dTerm, S.tempLow, S.tempHigh, S.humLow, S.humHigh);
  blePrint(buf);
}

// ------------------------------ Sensors ------------------------------
void readSensors() {
  // DS18B20
  tempSensor.requestTemperatures();
  float t = tempSensor.getTempCByIndex(0);
  tempValid = !isnan(t) && t > -100.0f && t < 150.0f;
  if (tempValid) temperature = t;

  // DHT11
  float h = dht.readHumidity();
  humValid = !isnan(h);
  if (humValid) humidity = h;
}

// -------------------------------- BLE --------------------------------
void setupBle() {
  NimBLEDevice::init("HeaterCtl");
  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(new BleServerCB());

  NimBLEService* svc = bleServer->createService(BLE_SVC);
  bleTx = svc->createCharacteristic(BLE_TX, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* rx = svc->createCharacteristic(BLE_RX, NIMBLE_PROPERTY::WRITE);
  rx->setCallbacks(new BleRxCB());
  svc->start();

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SVC);
  adv->start();
}

// ------------------------------- Setup -------------------------------
void setup() {
  Serial.begin(115200);

  pinMode(PIN_RELAY, OUTPUT);
  setRelay(false);                       // heater off at boot

  setupLeds();                           // strip dark at boot

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);                 // OLED full-buffer redraws stay quick
  lcd.init();
  lcd.backlight();
  oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  oled.clearDisplay(); oled.display();

  tempSensor.begin();
  dht.begin();

  loadSettings();
  loadLog();
  myPID.SetOutputLimits(0, 255);
  myPID.SetSampleTime(1000);
  myPID.SetMode(AUTOMATIC);
  myPID.SetTunings(S.Kp, S.Ki, S.Kd);

  setupBle();

  lcd.print("HeaterCtl");
  lcd.setCursor(0, 1);
  lcd.print("BLE: HeaterCtl");
  delay(1500);
  lcd.clear();
}

// ------------------------------- Loop --------------------------------
unsigned long lastControl = 0, lastDisplay = 0, lastBle = 0;
unsigned long lastLogSample = 0 - 290000UL;  // first sample ~10 s after boot

void loop() {
  pumpLogDump();                             // paced LOG streaming

  if (millis() - lastSensorRead >= 2000) {   // DHT11 max rate
    lastSensorRead = millis();
    readSensors();
  }

  if (millis() - lastLogSample >= LOG_INTERVAL_MS) {
    lastLogSample = millis();
    logAddSample();
  }

  if (millis() - lastControl >= 1000) {
    lastControl = millis();
    updateControl();
  }

  if (millis() - lastDisplay >= 400) {       // cheap displays, refresh ok
    lastDisplay = millis();
    drawDisplays();
    updateLeds();
  }

  if (millis() - lastBle >= 2000) {          // telemetry to phone
    lastBle = millis();
    sendBleStatus();
  }
}
