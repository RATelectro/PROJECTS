# Chat context export — ESP32-C3 room heater controller

Project: "esp32 based relay" (ESP32-C3 + TTP229 keypad + LCD + OLED + DS18B20 + DHT11 + relay + 8x WS2812B strip)
Date: 2026-12-07

## What the user asked

ESP32-C3 with these peripherals (identified from photos):
- TTP229 / 8229BSF 16-key capacitive touch keypad (SDO/SCL = proprietary 2-wire
  clocked serial, NOT I2C, NOT SPI)
- 1602 LCD with PCF8574 I2C backpack "LCM IIC V2" (addr 0x27)
- 0.91" 128x32 SSD1306 I2C OLED (addr 0x3C)
- DS18B20 temperature module (YWRobot, DAT/VCC/GND)
- DHT11 humidity sensor (DAT/VCC/GND)
- Relay module, ACTIVE LOW (GPIO LOW = heater ON)
- 8x WS2812B addressable LED strip (FastLED), temperature color indicator

Requirements:
- Read sensors, show values on both displays and over Bluetooth.
- Keypad long-press opens a menu where high/low thresholds can be set for both sensors.
- An `action()` function that executes when thresholds are reached, with a
  switch-case identifying which threshold was reached and what to do.
- Relay actions: GPIO low = heat on, high = heat off, based on temperature
  (Bluetooth-controlled relay for automatic heating).
- Option to enable PID control with coefficients suited to a 600 W heater
  in a ~5 m² balcony in winter.
- LED strip: off at boot, brightness 15; blue at/below 3 C, warm orange at/above
  20 C, smooth blend in between.
- No short-cycling: the 600 W heater should never run for less than ~5 minutes
  per ON cycle.

## Key design decisions

1. ESP32-C3 is BLE-only (no Bluetooth Classic) -> used NimBLE Nordic UART
   service instead of BluetoothSerial. Device advertises as "HeaterCtl".
2. Keypad jumper config: module ships in 8-key mode; short TP2 (KYSEL) pads
   ("5-6" pair on the P1/P2 jumper field) for 16-key serial mode. Serial output
   is active-LOW by default; the inline bit-bang reader assumes that.
   Clock half-period is 10 us (TTP229 serial timing), 16 clocks per poll.
3. Logical key layout (as read on the panel top->bottom):
   1 2 3 A / 4 5 6 B / 7 8 9 C / * 0 # D
   (pad->char map: pad1='*', pad2='7', pad3='4', pad4='1', pad5='0', pad6='8',
   pad7='5', pad8='2', pad9='#', pad10='9', pad11='6', pad12='3',
   pad13='D', pad14='C', pad15='B', pad16='A')
4. Menu: long-press '*' opens. '2'/'8' navigate, '5' select, '4'/'6' adjust,
   '5' confirm, '*' back/close. Items: EXIT, TEMP LOW, TEMP HIGH, HUM LOW,
   HUM HIGH, PID MODE, KP, KI, KD. Settings persist via Preferences (NVS).
   KP/KI/KD edits apply immediately via `myPID.SetTunings()`.
5. Threshold logic: edge detection with hysteresis on the whole band; `action()`
   fires once per crossing. Temperature edges drive the relay only in bang-bang
   auto mode (TEMP_LOW -> heat on, TEMP_HIGH -> heat off). Humidity edges are
   pure notifications and fire in EVERY mode (manual/PID/bang-bang).
   Every crossing sends "EVENT:..." over BLE.
6. Anti short-cycle: automatic relay changes go through `requestHeat()`, which
   enforces MIN_HEAT_ON_MS = 5 min and MIN_HEAT_OFF_MS = 2 min; a deferred
   change stays pending (`servicePendingHeat()` applies it later) and is shown
   as '*' on the LCD/OLED. Manual override and safety act immediately.
   Overheat ceiling: temperature above tempHigh + 1.5 C forces the heater OFF
   even inside the minimum-ON window; the 45 C hard cutoff always wins.
7. PID mode: output 0..255 time-proportioned over a 60 s window (kind to
   mechanical relays), duty converted to milliseconds correctly
   (`onMs = pidOut/255 * window`), shortest burst clamped to 15 s, near-full
   windows clamped to fully ON. Setpoint = midpoint of the temp band.
   Bumpless re-init (integral reset) every time PID mode is entered.
8. Starting PID coefficients for 600 W / ~5 m2 balcony winter: Kp=50, Ki=0.3,
   Kd=15 (full output ~5 C below setpoint; integral reaches half power in a
   few minutes at 1 C error). Still a starting point, not tuned. Tuning order:
   Kp until oscillation, halve it, raise Ki to kill offset, add Kd for overshoot.
9. Safety: heater forced OFF above 45 C or if DS18B20 reads invalid.
10. GPIO map: I2C sits on GPIO20/21, which are also UART0 RX/TX on the C3 ->
    build with "USB CDC On Boot: Enabled" so the serial console uses native
    USB. GPIO9 (keypad clock) and GPIO2 (LED data) are strapping pins; safe
    here because the keypad clock is driven by the ESP and the WS2812B data
    input is high-Z. Don't hold BOOT (GPIO9) while using the keypad.
11. LED strip: FastLED, WS2812B/GRB on GPIO2, 8 LEDs, brightness 15, off at
    boot and whenever the temperature reading is invalid. Color = linear blend
    blue (0,0,255) -> warm orange (255,80,0) across 3..20 C, clamped outside.
12. BLE `STATUS` replies immediately and does NOT write flash (the old version
    wrote NVS on every command incl. STATUS). Values set over BLE are clamped
    to the same ranges as the menu (temp -20..45, hum 0..100, K* >= 0).

## Wiring (ESP32-C3)

| Peripheral | GPIO | Notes |
|---|---|---|
| I2C SDA (LCD + OLED share bus) | 20 | = UART0 RX; LCD @ 0x27, OLED @ 0x3C; bus at 400 kHz |
| I2C SCL | 21 | = UART0 TX; use USB CDC for Serial |
| DS18B20 DAT | 4 | add 4.7k pullup DAT->VCC if reads fail |
| DHT11 DAT | 3 | |
| Relay IN | 1 | active-low: LOW = heater ON |
| Keypad SCL | 9 | clock into module; strapping pin / BOOT button |
| Keypad SDO | 10 | data out of module |
| WS2812B strip DIN | 2 | 8 LEDs, FastLED, brightness 15 |

## Libraries (Arduino Library Manager)

- LiquidCrystal_I2C (Frank de Brabander)
- Adafruit SSD1306 (+ Adafruit GFX)
- DHT sensor library (Adafruit)
- DallasTemperature + OneWire
- PID (Brett Beauregard, PID_v1)
- NimBLE-Arduino (h2zero)
- FastLED (Daniel Garcia)

## BLE UART protocol (Nordic UART service 6E400001...)

Write to RX (6E400002), read notifications from TX (6E400003):
- RELAY:ON / RELAY:OFF / RELAY:AUTO  (manual override / back to automatic)
- PID:1 / PID:0                        (enable / disable PID)
- TLOW:20.5 THIGH:24.0                 (temperature thresholds)
- HLOW:35.0 HHIGH:60.0                 (humidity thresholds)
- KP:50.0 KI:0.3 KD:15.0               (PID coefficients)
- STATUS                               (immediate telemetry reply, no flash write)
- SAVE                                 (write settings to flash)
Periodic telemetry every 2 s (`--` when a sensor reads invalid):
  T:23.4;H:47;REL:1;MAN:0;PID:0;OUT:128;TLOW:20.0;THIGH:24.0;HLOW:35;HHIGH:60
Threshold events: EVENT:TEMP_LOW:REACHED etc.

App suggestion: nRF Connect or "Serial Bluetooth Terminal" in BLE mode.

## Follow-up Q&A: display address options

LCD (PCF8574): address = 0x20 + 3-bit A0/A1/A2 from solder pads on backpack.
Pins float high -> default all-open = 0x27 (standard). Shorting pads pulls bits
low: 0x20-0x27 possible. PCF8574A variant (not this board) would be 0x38-0x3F.
OLED (SSD1306): default 0x3C; some modules have a solder jumper/0-ohm resistor
to switch to 0x3D.
Keypad has no I2C address (not on the bus).
I2C scanner snippet given to verify (Wire.begin(20,21), scan 1..126).

## Full sketch

File: heater_controller.ino (also embedded below)

```cpp
/*
 * heater_controller.ino  --  ESP32-C3 room heater controller
 *
 * Peripherals (identified from photos):
 *  - TTP229 / 8229BSF 16-key capacitive touch keypad (SDO/SCL = proprietary
 *    2-wire clocked serial interface, NOT I2C, NOT SPI)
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
 *  - GPIO9 is a strapping pin (BOOT button on most dev boards). It drives the
 *    keypad clock (an output); the module never pulls it, so boot is safe.
 *    Just don't hold BOOT while using the keypad.
 *  - GPIO2 is a strapping pin too; the WS2812B data input is high-Z and does
 *    not disturb boot.
 *
 * KEYPAD JUMPER CONFIG (important!):
 *  The module ships in 8-key mode. For 16 keys over the SDO/SCL serial bus,
 *  short the TP2 (KYSEL) pads to VSS at power-up. On most blue boards that's
 *  pads "5-6" on the P1/P2 jumper field (see photo, lower-left jumper block).
 *  Serial output is active-LOW by default, which is what the reader below
 *  assumes. All other jumpers open.
 *
 * KEY LAYOUT (logical, as you read the panel top->bottom):
 *    1  2  3  A
 *    4  5  6  B
 *    7  8  9  C
 *    *  0  #  D
 *
 * Menu: long-press '*' to open. '2'/'8' = up/down, '5' = select,
 *       '4'/'6' = -/+ while editing, '5' = confirm, '*' = back/close.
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
#define PIN_KP_SCL   9      // keypad clock (input to module; BOOT button pin)
#define PIN_KP_SDO   10     // keypad data out (module -> ESP32)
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
#define KP_SCL_US          10             // TTP229 serial clock half-period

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

// ------------------------------ Keypad -------------------------------
// bit i of the bitmap = pad (i+1) pressed. Serial out is active LOW.
const char PAD_TO_CHAR[17] = {
  /*pad1*/ '*', /*2*/ '7', /*3*/ '4', /*4*/ '1',
  /*5*/  '0',  /*6*/ '8', /*7*/ '5', /*8*/ '2',
  /*9*/  '#',  /*10*/ '9',/*11*/ '6',/*12*/ '3',
  /*13*/ 'D',  /*14*/ 'C',/*15*/ 'B',/*16*/ 'A', '\0'
};

uint16_t readKeypad() {                 // 16 clocks, sample SDO on low phase
  uint16_t pressed = 0;
  for (uint8_t i = 0; i < 16; i++) {
    digitalWrite(PIN_KP_SCL, LOW);
    delayMicroseconds(KP_SCL_US);
    if (digitalRead(PIN_KP_SDO) == LOW) pressed |= (uint16_t)1 << i;
    digitalWrite(PIN_KP_SCL, HIGH);
    delayMicroseconds(KP_SCL_US);
  }
  return pressed;
}

char keyFromBitmap(uint16_t bm) {       // single-key decode
  for (uint8_t i = 0; i < 16; i++)
    if (bm & ((uint16_t)1 << i)) return PAD_TO_CHAR[i];
  return 0;
}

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

// Tune in this order: raise Kp until it oscillates, halve it, then raise
// Ki to kill the residual offset, then add Kd if it overshoots.

void runPidControl() {
  pidIn = temperature;
  pidSp = (S.tempLow + S.tempHigh) / 2.0f;   // hold mid-band
  myPID.Compute();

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
    myPID.SetMode(MANUAL);
    myPID.SetMode(AUTOMATIC);               // PID_v1 re-inits on this edge
    pidWindowStart = millis();
    hasPending = false;
  }
  pidWasOn = S.pidOn;
  if (!S.pidOn) pidOut = 0;

  // soft ceiling: even a pending minimum-ON must not cook the room
  if (temperature > S.tempHigh + OVERHEAT_MARGIN_C) { setRelay(false); return; }

  if (S.pidOn) runPidControl();             // PID owns the relay
  else         checkTempThresholds();       // hysteresis actions own the relay

  servicePendingHeat();
}

// ------------------------------- Menu --------------------------------
enum MenuState { MENU_OFF, MENU_NAV, MENU_EDIT };
MenuState menuState = MENU_OFF;
uint8_t   menuItem  = 0;

enum ItemID { IT_EXIT, IT_TLOW, IT_THIGH, IT_HLOW, IT_HHIGH,
              IT_PID, IT_KP, IT_KI, IT_KD, IT_COUNT };

const char* const itemNames[IT_COUNT] = {
  "EXIT", "TEMP LOW", "TEMP HIGH", "HUM LOW", "HUM HIGH",
  "PID MODE", "KP", "KI", "KD"
};

float itemValue(uint8_t it) {
  switch (it) {
    case IT_TLOW:  return S.tempLow;
    case IT_THIGH: return S.tempHigh;
    case IT_HLOW:  return S.humLow;
    case IT_HHIGH: return S.humHigh;
    case IT_PID:   return S.pidOn ? 1.0f : 0.0f;
    case IT_KP:    return (float)S.Kp;
    case IT_KI:    return (float)S.Ki;
    case IT_KD:    return (float)S.Kd;
  }
  return 0;
}

void setItemValue(uint8_t it, float v) {
  switch (it) {
    case IT_TLOW:  S.tempLow  = constrain(v, -20.0f, SAFETY_MAX_C); break;
    case IT_THIGH: S.tempHigh = constrain(v, -20.0f, SAFETY_MAX_C); break;
    case IT_HLOW:  S.humLow   = constrain(v, 0.0f, 100.0f); break;
    case IT_HHIGH: S.humHigh  = constrain(v, 0.0f, 100.0f); break;
    case IT_PID:   S.pidOn    = v >= 0.5f; break;
    case IT_KP:    S.Kp = v; break;
    case IT_KI:    S.Ki = v; break;
    case IT_KD:    S.Kd = v; break;
  }
  if (it >= IT_KP) myPID.SetTunings(S.Kp, S.Ki, S.Kd);  // apply immediately
}

float itemStep(uint8_t it) {
  if (it == IT_KI) return 0.01f;
  if (it >= IT_KP) return 0.1f;
  if (it == IT_PID) return 1.0f;
  return 0.1f;   // temperature / humidity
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

class BleServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s) override { bleConnected = true; }
  void onDisconnect(NimBLEServer* s) override {
    bleConnected = false;
    NimBLEDevice::startAdvertising();
  }
};

void handleBleCommand(String s) {
  s.trim(); s.toUpperCase();
  if      (s == "STATUS")   { sendBleStatus(); return; }   // no flash write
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
  void onWrite(NimBLECharacteristic* c) override {
    handleBleCommand(c->getValue().c_str());
  }
};

// --------------------------- Key handling ----------------------------
char        heldKey    = 0;
unsigned long holdStart  = 0;
bool        longFired  = false;

void onLongPress(char k) {
  if (k == '*') {                       // menu open/close
    if (menuState == MENU_OFF) { menuState = MENU_NAV; menuItem = 0; }
    else { menuState = MENU_OFF; saveSettings(); }
  }
}

void onShortPress(char k) {
  if (menuState == MENU_NAV) {
    if (k == '2') menuItem = (menuItem + IT_COUNT - 1) % IT_COUNT;
    if (k == '8') menuItem = (menuItem + 1) % IT_COUNT;
    if (k == '5') {
      if (menuItem == IT_EXIT) { menuState = MENU_OFF; saveSettings(); }
      else if (menuItem == IT_PID) { S.pidOn = !S.pidOn; saveSettings(); }
      else menuState = MENU_EDIT;
    }
    if (k == '*') { menuState = MENU_OFF; saveSettings(); }
  }
  else if (menuState == MENU_EDIT) {
    if (k == '4') setItemValue(menuItem, itemValue(menuItem) - itemStep(menuItem));
    if (k == '6') setItemValue(menuItem, itemValue(menuItem) + itemStep(menuItem));
    if (k == '5') { menuState = MENU_NAV; saveSettings(); }   // confirm
    if (k == '*') { menuState = MENU_NAV; loadSettings(); }   // cancel
  }
}

void pollKeypad() {
  static unsigned long lastPoll = 0;
  if (millis() - lastPoll < 25) return;      // module updates at 8 Hz anyway
  lastPoll = millis();

  char k = keyFromBitmap(readKeypad());
  if (k && k == heldKey) {
    if (!longFired && millis() - holdStart > 800) { longFired = true; onLongPress(k); }
  } else if (k && k != heldKey) {
    heldKey = k; holdStart = millis(); longFired = false;
  } else if (!k && heldKey) {
    if (!longFired) onShortPress(heldKey);
    heldKey = 0;
  }
}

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
  if (menuState == MENU_OFF) {
    const char* mode = S.relayManual ? "MAN" : (S.pidOn ? "PID" : "AUTO");
    snprintf(buf, sizeof(buf), "HEAT:%-3s %-4s", heaterOn ? "ON" : "OFF", mode);
    uint8_t len = strlen(buf);
    while (len < 15) buf[len++] = ' ';
    buf[15] = hasPending ? '*' : ' ';       // '*' = change waiting on min ON/OFF
    buf[16] = '\0';
    lcd.print(buf);
  } else {
    if (menuItem == IT_EXIT) {
      snprintf(buf, sizeof(buf), "%-16s", ">EXIT   5=close");
    } else {
      uint8_t dec = (menuItem >= IT_KP) ? 2 : 1;
      snprintf(buf, sizeof(buf),
               (menuState == MENU_EDIT) ? "*%-9s %5.*f" : ">%-9s %5.*f",
               itemNames[menuItem], dec, (double)itemValue(menuItem));
    }
    lcd.print(buf);
  }

  // ---- OLED 128x32 ----
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  if (menuState == MENU_OFF) {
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
  } else {
    oled.setCursor(0, 0);
    oled.print((menuState == MENU_EDIT) ? "EDIT " : "MENU ");
    oled.print(itemNames[menuItem]);
    oled.setCursor(0, 12);
    oled.print(String(itemValue(menuItem), 2));
    oled.setCursor(0, 22);
    oled.print("2/8 nav 4/6 adj 5 ok");
  }
  oled.display();
}

void sendBleStatus() {
  if (!bleConnected) return;
  char tb[12], hb[12], buf[160];
  if (tempValid) snprintf(tb, sizeof(tb), "%.1f", (double)temperature);
  else           snprintf(tb, sizeof(tb), "--");
  if (humValid)  snprintf(hb, sizeof(hb), "%.0f", (double)humidity);
  else           snprintf(hb, sizeof(hb), "--");
  snprintf(buf, sizeof(buf),
    "T:%s;H:%s;REL:%d;MAN:%d;PID:%d;OUT:%.0f;TLOW:%.1f;THIGH:%.1f;HLOW:%.0f;HHIGH:%.0f\r\n",
    tb, hb, heaterOn ? 1 : 0, S.relayManual ? 1 : 0, S.pidOn ? 1 : 0,
    pidOut, S.tempLow, S.tempHigh, S.humLow, S.humHigh);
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

  pinMode(PIN_KP_SCL, OUTPUT);
  digitalWrite(PIN_KP_SCL, HIGH);
  pinMode(PIN_KP_SDO, INPUT);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);                 // OLED full-buffer redraws stay quick
  lcd.init();
  lcd.backlight();
  oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  oled.clearDisplay(); oled.display();

  tempSensor.begin();
  dht.begin();

  loadSettings();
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

void loop() {
  pollKeypad();

  if (millis() - lastSensorRead >= 2000) {   // DHT11 max rate
    lastSensorRead = millis();
    readSensors();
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
```

## Open items / TODO

- Humidity threshold cases in `action()` are hooks only (humidifier/dehumidifier).
- PID coefficients (Kp=50, Ki=0.3, Kd=15) need field tuning (see tuning order).
- Verify relay module is active-low on first power-up; swap LOW/HIGH in
  `applyRelay()` if not.
- Keypad: short TP2 (KYSEL) for 16-key mode; if reads are flaky, raise
  KP_SCL_US above 10.
- I2C is on the UART0 pins (20/21): build with "USB CDC On Boot: Enabled",
  otherwise Serial output and I2C fight over the pins.
