// lamp.h — shared constants, state and function declarations.
// NOTE: FastLED (and its CRGB type) is kept entirely inside lamp.cpp.
// FastLED 3.10 defines CRGB in namespace fl with a global alias, so it must
// not be forward-declared or included from more than one translation unit.
#pragma once

#include <Arduino.h>

// ---------- hardware ----------
constexpr uint8_t  LED_PIN          = 2;   // WS2812B data pin
constexpr uint16_t NUM_LEDS         = 28;  // LEDs on the strip
constexpr uint8_t  NUM_ANIMS        = 10;
constexpr uint8_t  NUM_MODES        = NUM_ANIMS + 1; // mode 0 = static color
constexpr uint8_t  NUM_PALETTES     = 24;
constexpr uint8_t  NUM_TIMERS       = 4;
constexpr uint32_t ANIM_INTERVAL_MS = 20;  // render at ~50 fps

// ---------- lamp state ----------
struct TimerEntry {
  uint8_t enabled; // 0 / 1
  uint8_t hour;    // 0..23
  uint8_t minute;  // 0..59
  uint8_t mode;    // 0..NUM_ANIMS (animation or static to switch to)
  uint8_t bri;     // 1..255
};

extern uint8_t    gMode;               // 0 = static color, 1..10 = animation
extern uint8_t    gSpeed;              // animation speed 0..255
extern uint8_t    gBrightness;         // global brightness 1..255
extern uint8_t    gPalette[NUM_MODES]; // palette index per mode (index 0 unused)
extern uint8_t    gHueShift[NUM_MODES];// hue shift 0..255 per mode
extern TimerEntry gTimers[NUM_TIMERS]; // daily schedule
extern bool       gTimeValid;          // lamp clock has been synced at least once

// (CRGB leds[] and CRGB gColor live only in lamp.cpp)

// ---------- lamp.cpp: rendering ----------
void lampInit();
void lampTick();      // call as often as possible; renders at ANIM_INTERVAL_MS
void applySettings(); // clamp state + apply brightness
void lampSetColor(uint8_t r, uint8_t g, uint8_t b);
void lampGetColor(uint8_t &r, uint8_t &g, uint8_t &b);
void lampColorHex(char out[7]); // writes "RRGGBB" (no '#')
const char *paletteName(uint8_t idx);

// ---------- ble_proto.cpp ----------
void bleInit();
void bleTick();      // processes received command lines
bool bleConnected();
void notifyState();  // pushes full state JSON to the webapp
void saveSettings(); // persist lamp state to NVS

// ---------- timers.cpp ----------
void     timersInit();
void     timersTick(); // evaluate the daily schedule (1 s internal tick)
void     timersResetApplied();
void     timeSet(uint8_t h, uint8_t m, uint8_t s);
void     timeGet(uint8_t &h, uint8_t &m, uint8_t &s);
uint32_t minutesSinceMidnight();
