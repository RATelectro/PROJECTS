// timers.cpp — software clock (synced from the webapp) and the 4 daily
// schedule timers. Each minute the latest enabled timer at-or-before the
// current time is applied; the last applied entry is remembered so a manual
// change survives until the next scheduled switch.
#include "lamp.h"
#include <Preferences.h>

static const uint32_t DAY_SEC = 86400UL;

static uint32_t gBaseSec = 0; // "seconds since midnight" at gBaseMs
static uint32_t gBaseMs  = 0; // millis() when the clock was last set
static int8_t   gAppliedTimer = -1;
static uint32_t gLastTimeSave = 0;

static void persistTime() {
  Preferences p;
  if (!p.begin("lamp", false)) return;
  p.putUChar("tval", gTimeValid ? 1 : 0);
  p.putUInt("tsec", gBaseSec);
  p.end();
  gLastTimeSave = millis();
}

void timeSet(uint8_t h, uint8_t m, uint8_t s) {
  gBaseSec = (uint32_t)h * 3600 + (uint32_t)m * 60 + s;
  gBaseMs = millis();
  gTimeValid = true;
  persistTime();
}

static uint32_t nowSec() {
  return (gBaseSec + (millis() - gBaseMs) / 1000) % DAY_SEC;
}

void timeGet(uint8_t &h, uint8_t &m, uint8_t &s) {
  uint32_t t = nowSec();
  h = t / 3600;
  m = (t % 3600) / 60;
  s = t % 60;
}

uint32_t minutesSinceMidnight() { return nowSec() / 60; }

void timersResetApplied() { gAppliedTimer = -1; }

void timersInit() {
  Preferences p;
  if (p.begin("lamp", true)) {
    gTimeValid = p.getUChar("tval", 0) != 0;
    if (gTimeValid) gBaseSec = p.getUInt("tsec", 0);
    p.end();
  }
  gBaseMs = millis();
}

void timersTick() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < 1000) return;
  last = now;

  if (!gTimeValid) return;
  if (now - gLastTimeSave > 600000) persistTime(); // keep time across reboots

  uint32_t curMin = minutesSinceMidnight();
  int best = -1;
  uint32_t bestMin = 0;
  for (uint8_t i = 0; i < NUM_TIMERS; i++) {
    if (!gTimers[i].enabled) continue;
    uint32_t tm = (uint32_t)gTimers[i].hour * 60 + gTimers[i].minute;
    if (tm <= curMin && (best < 0 || tm >= bestMin)) { best = i; bestMin = tm; }
  }
  if (best < 0 || best == gAppliedTimer) return;

  gAppliedTimer = (int8_t)best;
  gMode = gTimers[best].mode;
  gBrightness = gTimers[best].bri;
  applySettings();
  saveSettings();
  notifyState();
}
