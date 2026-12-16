// lamp.cpp — palette table (24 palettes) and the 10 animations + static mode.
// FastLED lives ONLY in this translation unit.
#include "lamp.h"
#include <FastLED.h>

// ---------------------------------------------------------------- state
CRGB       leds[NUM_LEDS];
CRGB       gColor(255, 90, 0);
uint8_t    gMode        = 1;    // start with Rainbow Flow
uint8_t    gSpeed       = 120;  // 0..255
uint8_t    gBrightness  = 200;  // 1..255
uint8_t    gPalette[NUM_MODES]  = { 0, 0, 7, 11, 22, 9, 3, 8, 21, 7, 14 };
uint8_t    gHueShift[NUM_MODES] = { 0 };
TimerEntry gTimers[NUM_TIMERS]  = {
  { 1,  7, 30, 7, 140 }, // 07:30 morning  — Breath, gentle
  { 1, 12,  0, 1, 220 }, // 12:00 day      — Rainbow Flow, bright
  { 1, 19,  0, 5, 200 }, // 19:00 evening  — Fire
  { 1, 23, 30, 0,  20 }, // 23:30 night    — Static color, dim
};
bool gTimeValid = false;

// ------------------------------------------------------------- palettes
DEFINE_GRADIENT_PALETTE(Sunset_gp) {
    0,  32,  0, 64,
   51,  96,  8, 48,
  102, 176, 32, 24,
  153, 232, 96, 24,
  204, 255, 176, 64,
  255, 255, 224, 140 };

DEFINE_GRADIENT_PALETTE(Sunrise_gp) {
    0,   8,  8, 40,
   64,  60, 20, 80,
  128, 180, 80, 80,
  192, 255, 170, 90,
  255, 255, 230, 160 };

DEFINE_GRADIENT_PALETTE(Ice_gp) {
    0,   0,  8, 32,
   64,   0, 60, 120,
  128,   0, 160, 200,
  192, 120, 220, 255,
  255, 255, 255, 255 };

DEFINE_GRADIENT_PALETTE(Ember_gp) {
    0,   0,  0,  0,
   64,  80,  0,  0,
  128, 180, 30,  0,
  192, 255, 110, 0,
  255, 255, 220, 80 };

DEFINE_GRADIENT_PALETTE(Pastel_gp) {
    0, 255, 170, 190,
   51, 200, 170, 255,
  102, 160, 200, 255,
  153, 170, 255, 210,
  204, 230, 255, 180,
  255, 255, 210, 170 };

DEFINE_GRADIENT_PALETTE(Neon_gp) {
    0,  20,  0, 60,
   51, 120, 0, 180,
  102, 255, 0, 160,
  153, 0, 220, 255,
  204, 0, 255, 120,
  255, 180, 255, 0 };

DEFINE_GRADIENT_PALETTE(Candy_gp) {
    0, 255, 0, 128,
   42, 255, 255, 255,
   84, 0, 255, 190,
  126, 255, 255, 255,
  168, 255, 190, 0,
  210, 255, 255, 255,
  255, 120, 0, 255 };

DEFINE_GRADIENT_PALETTE(Emerald_gp) {
    0,   0, 20, 10,
   64,   0, 80, 40,
  128,   0, 160, 80,
  192,  60, 220, 120,
  255, 200, 255, 180 };

DEFINE_GRADIENT_PALETTE(Cyberpunk_gp) {
    0,  10,  0, 40,
   64,  80, 0, 120,
  128, 255, 0, 180,
  192, 0, 180, 255,
  255, 0, 255, 200 };

DEFINE_GRADIENT_PALETTE(Autumn_gp) {
    0,  40, 10,  0,
   64, 120, 40,  0,
  128, 200, 90,  0,
  192, 230, 150, 20,
  255, 120, 20, 10 };

DEFINE_GRADIENT_PALETTE(Winter_gp) {
    0, 200, 220, 255,
   64, 120, 170, 240,
  128,  40,  90, 200,
  192,  10, 30,  90,
  255,   0, 10, 40 };

DEFINE_GRADIENT_PALETTE(Spring_gp) {
    0,   0, 60, 20,
   64,  60, 160, 60,
  128, 180, 230, 120,
  192, 255, 180, 200,
  255, 255, 240, 250 };

DEFINE_GRADIENT_PALETTE(Coffee_gp) {
    0,  20,  8,  0,
   64,  60, 30, 10,
  128, 120, 70, 30,
  192, 190, 140, 90,
  255, 245, 220, 180 };

DEFINE_GRADIENT_PALETTE(Galaxy_gp) {
    0,   2,  0, 10,
   51,  30,  0, 60,
  102,  80,  0, 130,
  153,  40, 60, 180,
  204, 140, 120, 255,
  255, 255, 255, 255 };

DEFINE_GRADIENT_PALETTE(Vintage_gp) {
    0,  40, 20, 10,
   64,  90, 60, 40,
  128, 150, 110, 80,
  192, 200, 170, 140,
  255, 240, 225, 200 };

DEFINE_GRADIENT_PALETTE(MintRose_gp) {
    0,   0, 60, 50,
   64,  60, 200, 160,
  128, 220, 255, 230,
  192, 255, 160, 180,
  255, 200, 60, 110 };

static const char *const PALETTE_NAMES[NUM_PALETTES] = {
  "Rainbow", "Rainbow Stripes", "Cloud", "Ocean", "Heat", "Lava",
  "Forest", "Party", "Sunset", "Sunrise", "Ice", "Ember", "Pastel",
  "Neon", "Candy", "Emerald", "Cyberpunk", "Autumn", "Winter", "Spring",
  "Coffee", "Galaxy", "Vintage", "Mint & Rose"
};

static CRGBPalette16 getPalette(uint8_t i) {
  switch (i % NUM_PALETTES) {
    case 0:  return RainbowColors_p;
    case 1:  return RainbowStripeColors_p;
    case 2:  return CloudColors_p;
    case 3:  return OceanColors_p;
    case 4:  return HeatColors_p;
    case 5:  return LavaColors_p;
    case 6:  return ForestColors_p;
    case 7:  return PartyColors_p;
    case 8:  return Sunset_gp;
    case 9:  return Sunrise_gp;
    case 10: return Ice_gp;
    case 11: return Ember_gp;
    case 12: return Pastel_gp;
    case 13: return Neon_gp;
    case 14: return Candy_gp;
    case 15: return Emerald_gp;
    case 16: return Cyberpunk_gp;
    case 17: return Autumn_gp;
    case 18: return Winter_gp;
    case 19: return Spring_gp;
    case 20: return Coffee_gp;
    case 21: return Galaxy_gp;
    case 22: return Vintage_gp;
    default: return MintRose_gp;
  }
}

const char *paletteName(uint8_t idx) { return PALETTE_NAMES[idx % NUM_PALETTES]; }

// Sample a palette and rotate the result in hue space.
static CRGB paletteColorU(uint8_t pal, uint8_t index, uint8_t hueShift) {
  CRGB c = ColorFromPalette(getPalette(pal), index);
  if (hueShift) {
    CHSV hsv = rgb2hsv_approximate(c);
    hsv.hue += hueShift;
    c = hsv;
  }
  return c;
}

void lampSetColor(uint8_t r, uint8_t g, uint8_t b) { gColor = CRGB(r, g, b); }

void lampGetColor(uint8_t &r, uint8_t &g, uint8_t &b) {
  r = gColor.r; g = gColor.g; b = gColor.b;
}

void lampColorHex(char out[7]) {
  snprintf(out, 7, "%02X%02X%02X", gColor.r, gColor.g, gColor.b);
}

// ------------------------------------------------------- animation clock
static uint16_t gClock = 0;      // wraps 0..65535; speed-controlled
static uint8_t  gHeat[NUM_LEDS]; // fire simulation

// Effective speed: the strip runs best much slower than the raw control
// value, so the whole 0..255 range is scaled down to 20% (max effective 51).
static inline uint8_t effSpeed() { return gSpeed / 5; }

static inline uint8_t curPal()   { return gPalette[gMode]; }
static inline uint8_t curShift() { return gHueShift[gMode]; }

// --------------------------------------------------------- animations
static void animRainbowFlow() {
  uint8_t base = gClock >> 2;
  uint8_t step = 255 / NUM_LEDS;
  for (uint8_t i = 0; i < NUM_LEDS; i++)
    leds[i] = paletteColorU(curPal(), base + i * step, curShift());
}

static void animTheaterChase() {
  uint8_t phase = (gClock >> 6) % 3;
  uint8_t base  = gClock >> 2;
  for (uint8_t i = 0; i < NUM_LEDS; i++) {
    CRGB c = paletteColorU(curPal(), base + i * 9, curShift());
    if (((i + phase) % 3) != 0) c.nscale8(28); // dim background beads
    leds[i] = c;
  }
}

static void animCylon() {
  int32_t wave = (int32_t)sin16(gClock) + 32768; // 0..65535 sweep
  uint8_t pos = (uint8_t)(wave * (NUM_LEDS - 1) / 65535);
  CRGB c = paletteColorU(curPal(), gClock >> 2, curShift());
  for (uint8_t i = 0; i < NUM_LEDS; i++) {
    uint8_t d = abs((int)i - (int)pos);
    uint8_t v = (d >= 6) ? 0 : 255 - d * 43;
    leds[i] = c;
    leds[i].nscale8(v);
  }
}

static void animTwinkle() {
  fadeToBlackBy(leds, NUM_LEDS, 10 + (effSpeed() >> 4));
  if (random8() < 30 + (effSpeed() >> 2)) {
    uint8_t i = random8(NUM_LEDS);
    leds[i] = paletteColorU(curPal(), random8(), curShift());
  }
}

static void animFire() {
  uint8_t cooling  = 50 - (effSpeed() >> 3); // faster speed = livelier fire
  uint8_t sparking = 90 + (effSpeed() >> 2);
  for (uint8_t i = 0; i < NUM_LEDS; i++) {
    uint8_t cooldown = random8(0, ((cooling * 10) / NUM_LEDS) + 2);
    if (gHeat[i] > cooldown) gHeat[i] -= cooldown; else gHeat[i] = 0;
  }
  for (int8_t k = NUM_LEDS - 1; k >= 3; k--)
    gHeat[k] = (gHeat[k - 1] + gHeat[k - 2] + gHeat[k - 3]) / 3;
  if (random8() < sparking) gHeat[NUM_LEDS - 1] = random8(160, 255);
  for (uint8_t i = 0; i < NUM_LEDS; i++)
    leds[i] = paletteColorU(curPal(), gHeat[i], curShift());
}

static void animOceanWaves() {
  uint8_t t1 = gClock >> 2, t2 = gClock >> 3, t3 = gClock >> 4;
  for (uint8_t i = 0; i < NUM_LEDS; i++) {
    uint16_t v = (uint16_t)sin8(i * 21 + t1) + sin8(i * 13 - t2) + sin8(i * 41 + t3);
    leds[i] = paletteColorU(curPal(), (uint8_t)v + (gClock >> 3), curShift());
    uint8_t b = 150 + min((uint16_t)(v >> 2), (uint16_t)105);
    leds[i].nscale8(b);
  }
}

static void animBreath() {
  uint8_t bpm = 4 + (effSpeed() >> 3); // 4..10 breaths per minute
  uint8_t v = beatsin8(bpm, 2, 255);
  CRGB c = paletteColorU(curPal(), gClock >> 2, curShift());
  for (uint8_t i = 0; i < NUM_LEDS; i++) {
    leds[i] = c;
    leds[i].nscale8(v);
  }
}

static void animComet() {
  static uint16_t pos = 0;
  static CRGB col = CRGB::White;
  const uint16_t RANGE = (uint16_t)NUM_LEDS << 8;
  if (pos >= RANGE) {
    pos = 0;
    col = paletteColorU(curPal(), random8(), curShift());
  }
  fadeToBlackBy(leds, NUM_LEDS, 190);
  leds[pos >> 8] = col;
  pos += 30 + (uint16_t)effSpeed() * 2;
}

static void animConfetti() {
  fadeToBlackBy(leds, NUM_LEDS, 20 + (effSpeed() >> 3));
  if (random8() < 60) {
    uint8_t i = random8(NUM_LEDS);
    leds[i] = paletteColorU(curPal(), (gClock >> 2) + random8(96), curShift());
  }
  if (random8() < 8) leds[random8(NUM_LEDS)] = CRGB::White;
}

static void animBounce() {
  const uint8_t N = 3;
  static float pos[3] = { 2.0f, 14.0f, 25.0f };
  static float vel[3] = { 0.6f, -0.8f, 0.7f };
  float boost = 0.25f + (effSpeed() / 51.0f) * 1.5f;
  fadeToBlackBy(leds, NUM_LEDS, 35);
  for (uint8_t b = 0; b < N; b++) {
    pos[b] += vel[b] * boost;
    if (pos[b] <= 0)          { pos[b] = 0;          vel[b] = -vel[b]; }
    if (pos[b] >= NUM_LEDS - 1) { pos[b] = NUM_LEDS - 1; vel[b] = -vel[b]; }
    leds[(uint8_t)pos[b]] = paletteColorU(curPal(), b * 85 + (gClock >> 2), curShift());
  }
}

static void renderFrame() {
  if (gMode == 0) { fill_solid(leds, NUM_LEDS, gColor); return; }
  switch (gMode) {
    case 1:  animRainbowFlow();   break;
    case 2:  animTheaterChase();  break;
    case 3:  animCylon();         break;
    case 4:  animTwinkle();       break;
    case 5:  animFire();          break;
    case 6:  animOceanWaves();    break;
    case 7:  animBreath();        break;
    case 8:  animComet();         break;
    case 9:  animConfetti();      break;
    default: animBounce();        break;
  }
}

// ------------------------------------------------------------ engine
void lampInit() {
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.clear(true);
  applySettings();
}

void applySettings() {
  gMode %= NUM_MODES;
  if (gBrightness < 1) gBrightness = 1;
  FastLED.setBrightness(gBrightness);
}

void lampTick() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < ANIM_INTERVAL_MS) return;
  last = now;
  gClock += (uint16_t)(6 + (effSpeed() >> 1)); // sweep in ~43 s (fast) .. ~3.6 min (slow)
  renderFrame();
  FastLED.show();
}
