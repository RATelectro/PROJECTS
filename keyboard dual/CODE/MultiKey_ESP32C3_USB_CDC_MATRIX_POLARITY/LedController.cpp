#include "LedController.h"
#include <esp_system.h>

namespace {

/* Scale elapsed time by an animation speed setting (128 == 1x). */
uint32_t scaledTime(uint32_t elapsed, uint8_t speed) {
    return static_cast<uint32_t>((static_cast<uint64_t>(elapsed) * speed) / 128);
}

/* 8-bit angle (256 = full turn) of the vector (x, y); max error ~4 degrees. */
uint8_t atan2u8(int32_t y, int32_t x) {
    if (x == 0 && y == 0) return 0;
    const uint32_t ax = static_cast<uint32_t>(x < 0 ? -x : x);
    const uint32_t ay = static_cast<uint32_t>(y < 0 ? -y : y);
    uint8_t a = ax >= ay ? static_cast<uint8_t>(ay * 32 / ax)
                         : static_cast<uint8_t>(64 - ax * 32 / ay);
    if (x < 0) a = static_cast<uint8_t>(128 - a);
    if (y < 0) a = static_cast<uint8_t>(256 - a);
    return a;
}

uint32_t isqrt32(uint32_t v) {
    uint32_t r = 0;
    uint32_t bit = 1UL << 30;
    while (bit > v) bit >>= 2;
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

void fillSolid(CRGB *dst, CRGB color) {
    fill_solid(dst, Config::NUM_KEYS, color);
}

} /* namespace */

void LedController::begin() {
    /*
     * FastLED is only the colour-math library here; the strip is driven by
     * LedOutput (SPI2 + GDMA, dithered subframes).
     */
    fillSolid(_leds, CRGB::Black);
    _out.begin();
    _out.publishBlocking(_leds, 0);
    randomSeed(esp_random());
    _lastActivityMs = millis();
    _lastFrameMs = millis();
}

uint8_t LedController::matrixToLedIndex(uint8_t row, uint8_t col) {
    return (Config::ROWS - 1 - row) + col * Config::ROWS;
}

void LedController::playHello() {
    /* Diagonal rainbow sweep in and out; total ~1 s. */
    constexpr uint32_t STEP_MS = 45;
    const uint8_t maxStep = Config::ROWS + Config::COLS - 2;
    for (int pass = 0; pass < 2; ++pass) {
        for (uint8_t step = 0; step <= maxStep; ++step) {
            fillSolid(_frame, CRGB::Black);
            for (uint8_t row = 0; row < Config::ROWS; ++row) {
                for (uint8_t col = 0; col < Config::COLS; ++col) {
                    if (row + col != step) continue;
                    const uint8_t hue = map(step, 0, maxStep, 0, 250);
                    _frame[row * Config::COLS + col] = CHSV(hue, 255, 200);
                }
            }
            for (uint8_t index = 0; index < Config::NUM_KEYS; ++index) {
                _leds[matrixToLedIndex(index / Config::COLS, index % Config::COLS)] = _frame[index];
            }
            _out.publishBlocking(_leds, _s.brightness);
            delay(STEP_MS);
        }
    }
    fillSolid(_leds, CRGB::Black);
    _out.publishBlocking(_leds, 0);
    _lastFrameMs = millis();
    _lastActivityMs = _lastFrameMs;
}

void LedController::noteSettingsChanged() {
    _settingsDirty = true;
    _settingsChangedAtMs = millis();
}

void LedController::setEnabled(bool enabled) {
    _s.enabled = enabled ? 1 : 0;
    if (!_s.enabled) {
        memset(_animationEvents, 0, sizeof(_animationEvents));
        /* update() publishes black frames while disabled. */
    }
    noteSettingsChanged();
}

void LedController::setBrightness(uint8_t brightness) {
    _s.brightness = brightness;
    noteSettingsChanged();
}

void LedController::setEffect(LedEffect effect) {
    _s.effect = effect;
    notifyActivity();
    noteSettingsChanged();
}

void LedController::setColor(CRGB color) {
    _s.colorR = color.r;
    _s.colorG = color.g;
    _s.colorB = color.b;
    noteSettingsChanged();
}

void LedController::setEffectSpeed(uint8_t speed) {
    _s.effectSpeed = speed ? speed : 1;
    noteSettingsChanged();
}

void LedController::setKeypressAnimation(KeypressAnimation animation) {
    _s.keypressAnimation = animation;
    /* Do not cancel effects already in flight; events use captured settings. */
    noteSettingsChanged();
}

void LedController::setKeypressSpeed(uint8_t speed) {
    _s.keypressSpeed = speed ? speed : 1;
    noteSettingsChanged();
}

void LedController::setSleepAnimation(SleepAnimation animation) {
    _s.sleepAnimation = animation;
    noteSettingsChanged();
}

void LedController::setSleepSpeed(uint8_t speed) {
    _s.sleepSpeed = speed ? speed : 1;
    noteSettingsChanged();
}

void LedController::setSleepTimeout(uint32_t timeoutMs) {
    _s.sleepTimeoutMs = timeoutMs;
    notifyActivity();
    noteSettingsChanged();
}

void LedController::setBleIndicators(bool enabled) {
    _s.bleIndicators = enabled ? 1 : 0;
    noteSettingsChanged();
}

void LedController::setMixMode(LedMixMode mode) {
    _s.mixMode = mode;
    noteSettingsChanged();
}

void LedController::setBacklight(uint8_t brightness, CRGB color) {
    _s.backlightBrightness = brightness;
    _s.backlightR = color.r;
    _s.backlightG = color.g;
    _s.backlightB = color.b;
    noteSettingsChanged();
}

void LedController::setLayerFlash(bool enabled, CRGB nextColor, CRGB prevColor, uint16_t fadeMs) {
    _s.layerFlashEnabled = enabled ? 1 : 0;
    _s.nextLayerColorR = nextColor.r;
    _s.nextLayerColorG = nextColor.g;
    _s.nextLayerColorB = nextColor.b;
    _s.prevLayerColorR = prevColor.r;
    _s.prevLayerColorG = prevColor.g;
    _s.prevLayerColorB = prevColor.b;
    _s.layerFlashFadeMs = fadeMs;
    noteSettingsChanged();
}

void LedController::applyLayerSettings(const LayerLedSettings &layer) {
    _layer = layer;
}

void LedController::applySettings(const LedGlobalSettings &s) {
    _s = s;
    if (_s.effectSpeed == 0) _s.effectSpeed = 128;
    if (_s.keypressSpeed == 0) _s.keypressSpeed = 128;
    if (_s.sleepSpeed == 0) _s.sleepSpeed = 128;
    memset(_animationEvents, 0, sizeof(_animationEvents));
}

LedGlobalSettings LedController::captureSettings() const {
    return _s;
}

void LedController::notifyActivity() {
    _lastActivityMs = millis();
    _sleeping = false;
}

void LedController::setBleConnected(bool connected) {
    if (_bleConnected == connected) return;
    _bleConnected = connected;
    _bleChangedAtMs = millis();
}

void LedController::addAnimationEvent(uint8_t type, uint8_t keyIndex, CRGB color,
                                     uint8_t speed, uint16_t durationMs) {
    uint8_t slot = ANIMATION_EVENT_CAPACITY;
    /*
     * Prefer a free slot. If full, recycle the oldest event so a burst cannot
     * permanently block new input effects; the pool is intentionally bounded.
     */
    for (uint8_t i = 0; i < ANIMATION_EVENT_CAPACITY; ++i) {
        if (!_animationEvents[i].active) { slot = i; break; }
    }
    if (slot == ANIMATION_EVENT_CAPACITY) {
        uint32_t greatestAge = 0;
        for (uint8_t i = 0; i < ANIMATION_EVENT_CAPACITY; ++i) {
            const uint32_t age = millis() - _animationEvents[i].startedAt;
            if (age >= greatestAge) { greatestAge = age; slot = i; }
        }
    }
    AnimationEvent &event = _animationEvents[slot];
    event.active = true;
    event.type = type;
    event.keyIndex = keyIndex;
    event.speed = speed ? speed : 1;
    event.color = color;
    event.startedAt = millis();
    event.durationMs = durationMs ? durationMs : 1;
    event.seed = random8();
}

void LedController::notifyLayerChanged(int8_t newLayer, int8_t prevLayer) {
    if (!_s.layerFlashEnabled || newLayer == prevLayer || prevLayer < 0) return;
    const bool next = newLayer > prevLayer;
    const CRGB color = next ? CRGB(_s.nextLayerColorR, _s.nextLayerColorG, _s.nextLayerColorB)
                            : CRGB(_s.prevLayerColorR, _s.prevLayerColorG, _s.prevLayerColorB);
    addAnimationEvent(ANIM_LAYER_FLASH, 0, color, 128, _s.layerFlashFadeMs);
}

void LedController::onKeyPressed(uint8_t keyIndex) {
    if (keyIndex >= Config::NUM_KEYS) return;
    notifyActivity();
    const KeypressAnimation animation = static_cast<KeypressAnimation>(_s.keypressAnimation);
    if (animation == KEYPRESS_NONE) return;

    /*
     * Colour source: pulses and ripples used to always take the global
     * colour, i.e. the STATIC base colour (dim green by default), so every
     * ripple was the same green on a green base and overlaps showed nothing.
     */
    CRGB color;
    if (animation == KEYPRESS_SPARKLE) {
        color = CHSV(random(0, 256), 220, 255);
    } else {
        switch (_kp.mode) {
        case KP_COLOR_FIXED: color = CRGB(_kp.r, _kp.g, _kp.b); break;
        case KP_COLOR_RANDOM: color = CHSV(random(0, 256), 240, 255); break;
        case KP_COLOR_CYCLE:
            _kpHue = static_cast<uint8_t>(_kpHue + (_kp.hueStep ? _kp.hueStep : 47));
            color = CHSV(_kpHue, 255, 255);
            break;
        default: color = CRGB(_s.colorR, _s.colorG, _s.colorB); break;
        }
        if (color == CRGB::Black) color = CHSV(random(0, 256), 220, 255);
    }
    /* Event type and base duration (ms at speed 128) per animation. */
    uint8_t type = ANIM_PULSE;
    uint16_t duration = 450;
    switch (animation) {
    case KEYPRESS_RIPPLE: type = ANIM_RIPPLE; duration = 1000; break;
    case KEYPRESS_CROSS: type = ANIM_CROSS; duration = 650; break;
    case KEYPRESS_RING: type = ANIM_RING; duration = 1000; break;
    case KEYPRESS_FIREWORK: type = ANIM_FIREWORK; duration = 900; break;
    case KEYPRESS_COMET: type = ANIM_COMET; duration = 700; break;
    case KEYPRESS_RAIN: type = ANIM_RAIN; duration = 900; break;
    case KEYPRESS_HEARTBEAT: type = ANIM_HEARTBEAT; duration = 900; break;
    case KEYPRESS_BLOOM: type = ANIM_BLOOM; duration = 1100; break;
    case KEYPRESS_ORBIT: type = ANIM_ORBIT; duration = 1000; break;
    case KEYPRESS_RAINBOW: type = ANIM_RAINBOW; duration = 1000; break;
    case KEYPRESS_STROBE: type = ANIM_STROBE; duration = 650; break;
    default: break; // PULSE, SPARKLE
    }
    addAnimationEvent(type, keyIndex, color, _s.keypressSpeed, duration);
}

void LedController::setOverlayColor(uint8_t keyIndex, CRGB color) {
    if (keyIndex >= Config::NUM_KEYS) return;
    _overlay[keyIndex] = color;
    _overlaySet[keyIndex] = true;
}

void LedController::clearOverlay() {
    fillSolid(_overlay, CRGB::Black);
    memset(_overlaySet, 0, sizeof(_overlaySet));
}

void LedController::setKeyColor(uint8_t keyIndex, CRGB color) {
    if (keyIndex >= Config::NUM_KEYS) return;
    setKeyColor(keyIndex / Config::COLS, keyIndex % Config::COLS, color);
}

void LedController::setKeyColor(uint8_t row, uint8_t col, CRGB color) {
    if (row >= Config::ROWS || col >= Config::COLS) return;
    setRawLedColor(matrixToLedIndex(row, col), color);
}

void LedController::setRawLedColor(uint8_t ledIndex, CRGB color) {
    if (ledIndex >= Config::NUM_KEYS) return;
    _s.effect = LED_CUSTOM;
    _s.custom[ledIndex][0] = color.r;
    _s.custom[ledIndex][1] = color.g;
    _s.custom[ledIndex][2] = color.b;
    noteSettingsChanged();
}

void LedController::clearCustom() {
    memset(_s.custom, 0, sizeof(_s.custom));
}

void LedController::clear() {
    fillSolid(_leds, CRGB::Black);
}

void LedController::show() {
    /*
     * Nothing to do: LedOutput refreshes the strip continuously and the next
     * processed frame already includes any change.
     */
}

CRGB LedController::mixHue(CRGB base, CRGB overlay, uint8_t index, bool randomHue) {
    /* Brightness is the max channel (not luma), so saturated blue/red stay lit. */
    const uint8_t baseV = max(base.r, max(base.g, base.b));
    const uint8_t overV = max(overlay.r, max(overlay.g, overlay.b));
    if (overV == 0) return base;
    if (baseV == 0) return overlay; // nothing underneath to mix with
    const CHSV a = rgb2hsv_approximate(base);
    const CHSV b = rgb2hsv_approximate(overlay);
    const uint8_t value = max(baseV, overV);

    if (randomHue) {
        _hueMixed[index] = true;
        /* Strength follows the overlay brightness: fading fx glide back to base. */
        const CRGB mixed = CHSV(_randHue[index], max(a.s, b.s), value);
        return blend(base, mixed, overV);
    }

    /*
     * Blend hues along the shorter arc of the colour wheel, weighted by each
     * colour's brightness * saturation (grey/white carries no hue, so it does
     * not pull the result). Equal colours meet halfway: red+blue = magenta,
     * red+green = yellow, green+blue = cyan. A fading overlay slides back to
     * the base hue.
     */
    const uint32_t wa = static_cast<uint32_t>(baseV) * a.s;
    const uint32_t wb = static_cast<uint32_t>(overV) * b.s;
    uint8_t hue = a.h;
    if (wa + wb > 0) {
        const int16_t diff = static_cast<int8_t>(static_cast<uint8_t>(b.h - a.h));
        hue = static_cast<uint8_t>(a.h + static_cast<int16_t>(diff * static_cast<int32_t>(wb) / static_cast<int32_t>(wa + wb)));
    }
    const uint16_t vw = static_cast<uint16_t>(baseV) + overV;
    const uint8_t sat = static_cast<uint8_t>((static_cast<uint16_t>(a.s) * baseV + static_cast<uint16_t>(b.s) * overV) / vw);
    return CRGB(CHSV(hue, sat, value));
}

CRGB LedController::mixInterfere(CRGB base, CRGB overlay) const {
    /*
     * Each colour is a vector on the hue wheel: length = its saturated part,
     * angle = hue. The vectors add like waves: equal hues reinforce, close
     * hues give the in-between hue, opposite hues (red + cyan) cancel to the
     * grey (unsaturated) remainder - crossing ripples leave dark seams.
     */
    const uint8_t baseV = max(base.r, max(base.g, base.b));
    const uint8_t overV = max(overlay.r, max(overlay.g, overlay.b));
    if (overV == 0) return base;
    if (baseV == 0) return overlay;
    const CHSV a = rgb2hsv_approximate(base);
    const CHSV b = rgb2hsv_approximate(overlay);
    const int32_t ca = static_cast<int32_t>(baseV) * a.s / 255; // chroma
    const int32_t cb = static_cast<int32_t>(overV) * b.s / 255;
    const int32_t x = (ca * (static_cast<int32_t>(cos8(a.h)) - 128) + cb * (static_cast<int32_t>(cos8(b.h)) - 128)) / 128;
    const int32_t y = (ca * (static_cast<int32_t>(sin8(a.h)) - 128) + cb * (static_cast<int32_t>(sin8(b.h)) - 128)) / 128;
    const uint32_t chroma = isqrt32(static_cast<uint32_t>(x * x + y * y));
    const uint32_t grey = (baseV - ca) + (overV - cb);
    const uint32_t total = chroma + grey;
    if (total == 0) return CRGB::Black;
    const uint8_t value = total > 255 ? 255 : static_cast<uint8_t>(total);
    const uint8_t sat = static_cast<uint8_t>(chroma * 255 / total);
    return CHSV(atan2u8(y, x), sat, value);
}

CRGB LedController::mixShimmer(CRGB base, CRGB overlay, uint8_t index) {
    /*
     * Hue blend, then the overlap wobbles through neighbouring hues and
     * sparkles slightly; the stronger the overlap, the wider the wobble.
     */
    const uint8_t baseV = max(base.r, max(base.g, base.b));
    const uint8_t overV = max(overlay.r, max(overlay.g, overlay.b));
    if (overV == 0) return base;
    if (baseV == 0) return overlay;
    CHSV h = rgb2hsv_approximate(mixHue(base, overlay, index, false));
    const uint8_t strength = min(baseV, overV);
    const int16_t wobble = static_cast<int16_t>(sin8(static_cast<uint8_t>(_mixNowMs / 3 + index * 41))) - 128;
    h.h = static_cast<uint8_t>(h.h + wobble * strength / 640);
    const uint8_t sparkle = scale8(sin8(static_cast<uint8_t>(_mixNowMs / 2 + index * 97)), strength / 3);
    h.v = qadd8(max(baseV, overV), sparkle);
    return CRGB(h);
}

CRGB LedController::mixPair(CRGB base, CRGB overlay, uint8_t index) {
    switch (_s.mixMode) {
        case MIX_HUE_BLEND:
            return mixHue(base, overlay, index, false);
        case MIX_HUE_RAND:
            return mixHue(base, overlay, index, true);
        case MIX_INTERFERE:
            return mixInterfere(base, overlay);
        case MIX_SHIMMER:
            return mixShimmer(base, overlay, index);
        case MIX_DIFFERENCE:
            return CRGB(static_cast<uint8_t>(abs(base.r - overlay.r)),
                        static_cast<uint8_t>(abs(base.g - overlay.g)),
                        static_cast<uint8_t>(abs(base.b - overlay.b)));
        case MIX_ADD: {
            CRGB out = base;
            out.r = qadd8(out.r, overlay.r);
            out.g = qadd8(out.g, overlay.g);
            out.b = qadd8(out.b, overlay.b);
            return out;
        }
        case MIX_ADD_NORM: {
            const uint16_t r = static_cast<uint16_t>(base.r) + overlay.r;
            const uint16_t g = static_cast<uint16_t>(base.g) + overlay.g;
            const uint16_t b = static_cast<uint16_t>(base.b) + overlay.b;
            const uint16_t peak = max(r, max(g, b));
            if (peak <= 255) return CRGB(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
            const uint16_t scale = (255UL * 256) / peak;
            return CRGB(static_cast<uint8_t>((r * scale) / 256),
                        static_cast<uint8_t>((g * scale) / 256),
                        static_cast<uint8_t>((b * scale) / 256));
        }
        case MIX_MAX:
            return CRGB(max(base.r, overlay.r), max(base.g, overlay.g), max(base.b, overlay.b));
        case MIX_SCREEN:
            return CRGB(255 - ((255 - base.r) * (255 - overlay.r) + 127) / 255,
                        255 - ((255 - base.g) * (255 - overlay.g) + 127) / 255,
                        255 - ((255 - base.b) * (255 - overlay.b) + 127) / 255);
        case MIX_HUE: {
            const uint8_t lumaA = base.getLuma();
            const uint8_t lumaB = overlay.getLuma();
            CHSV pick = lumaB >= lumaA ? rgb2hsv_approximate(overlay) : rgb2hsv_approximate(base);
            const uint16_t combined = static_cast<uint16_t>(lumaA) + lumaB;
            pick.v = combined > 255 ? 255 : static_cast<uint8_t>(combined);
            return CRGB(pick);
        }
        default:
            return overlay;
    }
}

void LedController::mixInto(CRGB *dst, const CRGB *src) {
    for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
        if (src[i] == CRGB::Black) continue;
        dst[i] = mixPair(dst[i], src[i], i);
        _affected[i] = true;
    }
}

void LedController::computeBase(CRGB *dst, uint32_t nowMs) {
    uint8_t effect = _s.effect;
    CRGB baseColor = CRGB(_s.colorR, _s.colorG, _s.colorB);
    if (_layer.effect != LAYER_LED_FOLLOW_GLOBAL) {
        effect = _layer.effect;
    }
    if (_layer.colorR != 0 || _layer.colorG != 0 || _layer.colorB != 0) {
        baseColor = CRGB(_layer.colorR, _layer.colorG, _layer.colorB);
    }

    const uint32_t t = scaledTime(nowMs, _s.effectSpeed);
    switch (effect) {
        case LED_STATIC:
            fillSolid(dst, baseColor);
            break;
        case LED_RAINBOW:
            fill_rainbow(dst, Config::NUM_KEYS, t / 20, 7);
            break;
        case LED_BREATHE: {
            CRGB c = baseColor;
            c.nscale8_video(10 + (sin8(t / 8) * 245UL) / 255UL);
            fillSolid(dst, c);
            break;
        }
        case LED_CUSTOM:
            for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
                dst[i] = CRGB(_s.custom[i][0], _s.custom[i][1], _s.custom[i][2]);
            }
            break;
        case LED_OFF:
        default:
            fillSolid(dst, CRGB::Black);
            break;
    }
    if (_layer.brightness != 255) {
        for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) dst[i].nscale8_video(_layer.brightness);
    }
}

void LedController::computeSleep(CRGB *dst, uint32_t nowMs) {
    /*
     * Energy saving: while asleep with no BLE link, pulse only key 0 blue
     * instead of animating the whole matrix.
     */
    if (_s.bleIndicators && !_bleConnected) {
        fillSolid(dst, CRGB::Black);
        const uint8_t level = 20 + (sin8(scaledTime(nowMs, 128) / 5) * 235UL) / 255UL;
        CRGB c = CRGB::Blue;
        c.nscale8_video(level);
        dst[0] = c;
        return;
    }
    const uint32_t t = scaledTime(nowMs, _s.sleepSpeed);
    switch (_s.sleepAnimation) {
        case SLEEP_BREATHE: {
            const uint8_t level = 4 + sin8(t / 12) / 8;
            fillSolid(dst, CHSV(170, 255, level));
            break;
        }
        case SLEEP_RAINBOW:
            fill_rainbow(dst, Config::NUM_KEYS, t / 80, 7);
            fadeToBlackBy(dst, Config::NUM_KEYS, 220);
            break;
        case SLEEP_OFF:
        default:
            fillSolid(dst, CRGB::Black);
            break;
    }
}

void LedController::mixPixel(CRGB *dst, uint8_t index, CRGB color) {
    if (color == CRGB::Black) return; // a fully faded event adds nothing
    dst[index] = mixPair(dst[index], color, index);
    _affected[index] = true;
}

void LedController::expireAnimationEvents(uint32_t nowMs) {
    /*
     * Advance lifetimes even while LEDs are sleeping or the frame limiter skips
     * rendering, so suppressed events cannot reappear after a later wake-up.
     */
    for (uint8_t e = 0; e < ANIMATION_EVENT_CAPACITY; ++e) {
        AnimationEvent &event = _animationEvents[e];
        if (!event.active) continue;
        if (scaledTime(nowMs - event.startedAt, event.speed) >= event.durationMs)
            event.active = false;
    }
}

void LedController::renderAnimationEvents(CRGB *dst, uint32_t nowMs) {
    /*
     * Every event is mixed straight onto the frame (base effect + all older
     * events), oldest first, with the selected algorithm - so each new pulse,
     * ripple or layer flash mixes with exactly what is on the LEDs.
     */
    uint8_t order[ANIMATION_EVENT_CAPACITY];
    uint8_t count = 0;
    for (uint8_t e = 0; e < ANIMATION_EVENT_CAPACITY; ++e) {
        if (!_animationEvents[e].active) continue;
        /* Insertion sort by age (oldest = largest age first). */
        const uint32_t age = nowMs - _animationEvents[e].startedAt;
        uint8_t i = count++;
        while (i > 0 && nowMs - _animationEvents[order[i - 1]].startedAt < age) {
            order[i] = order[i - 1];
            --i;
        }
        order[i] = e;
    }
    for (uint8_t k = 0; k < count; ++k) {
        AnimationEvent &event = _animationEvents[order[k]];
        const uint32_t elapsed = scaledTime(nowMs - event.startedAt, event.speed);
        if (elapsed >= event.durationMs) {
            event.active = false;
            continue;
        }
        const uint8_t fade = 255 - static_cast<uint8_t>(elapsed * 255UL / event.durationMs);
        if (event.type == ANIM_PULSE) {
            CRGB c = event.color;
            c.nscale8_video(fade);
            mixPixel(dst, event.keyIndex, c);
        } else if (event.type == ANIM_RIPPLE) {
            /*
             * Source-key pulse and Manhattan-distance ripple are part of the
             * same event, so each keypress independently travels and fades.
             */
            CRGB source = event.color;
            const uint8_t sourceFade = elapsed >= 450 ? 0 :
                255 - static_cast<uint8_t>(elapsed * 255UL / 450UL);
            source.nscale8_video(sourceFade);
            mixPixel(dst, event.keyIndex, source);
            const uint8_t sourceRow = event.keyIndex / Config::COLS;
            const uint8_t sourceCol = event.keyIndex % Config::COLS;
            for (uint8_t index = 0; index < Config::NUM_KEYS; ++index) {
                const uint8_t row = index / Config::COLS;
                const uint8_t col = index % Config::COLS;
                const uint8_t distance = abs(static_cast<int>(row) - sourceRow) +
                                        abs(static_cast<int>(col) - sourceCol);
                const uint32_t delayMs = distance * 65UL;
                if (elapsed < delayMs || elapsed - delayMs > 350) continue;
                const uint8_t waveFade = 255 - static_cast<uint8_t>((elapsed - delayMs) * 255UL / 350UL);
                CRGB c = event.color;
                c.nscale8_video(waveFade);
                mixPixel(dst, index, c);
            }
        } else if (event.type == ANIM_LAYER_FLASH) {
            CRGB c = event.color;
            c.nscale8_video(fade);
            for (uint8_t index = 0; index < Config::NUM_KEYS; ++index) mixPixel(dst, index, c);
        } else {
            renderKeypressShape(dst, event, elapsed, fade);
        }
    }
}

namespace {

/* Physical (picture) coordinates: 7 keys wide x 5 tall. */
constexpr int8_t PIC_W = Config::ROWS;
constexpr int8_t PIC_H = Config::COLS;
inline int8_t picX(uint8_t key) { return static_cast<int8_t>(key / Config::COLS); }
inline int8_t picY(uint8_t key) { return static_cast<int8_t>(key % Config::COLS); }
inline int16_t keyAt(int8_t x, int8_t y) {
    if (x < 0 || y < 0 || x >= PIC_W || y >= PIC_H) return -1;
    return static_cast<int16_t>(x * Config::COLS + y);
}

inline CRGB scaled(CRGB c, uint32_t amount) {
    c.nscale8_video(static_cast<uint8_t>(amount > 255 ? 255 : amount));
    return c;
}

/* 0..255..0 triangle over [start, start + length). */
inline uint32_t triangle(uint32_t t, uint32_t start, uint32_t length) {
    if (t < start || t >= start + length || length < 2) return 0;
    const uint32_t x = t - start;
    const uint32_t half = length / 2;
    return x < half ? x * 255 / half : (length - x) * 255 / (length - half);
}

/*
 * Brightness of a point `behind` (in 1/16 key) behind a moving head with a
 * tail `tail16` long: 255 at the head, 0 at the end of the tail.
 */
inline uint32_t tailLevel(int32_t behind, int32_t tail16) {
    if (behind < 0 || behind >= tail16) return 0;
    return static_cast<uint32_t>(255 - behind * 255 / tail16);
}

} /* namespace */

void LedController::renderKeypressShape(CRGB *dst, const AnimationEvent &event, uint32_t elapsed, uint8_t fade) {
    /* `elapsed` is speed-scaled ms; `fade` runs 255 -> 0 over the event. */
    const uint8_t src = event.keyIndex;
    const int8_t sx = picX(src);
    const int8_t sy = picY(src);
    const CRGB colour = event.color;

    switch (event.type) {
    case ANIM_CROSS:
        /* A wave runs out along the key's row and column (45 ms per key). */
        for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
            const int8_t dx = picX(i) - sx, dy = picY(i) - sy;
            if (dx != 0 && dy != 0) continue;
            const uint32_t delay = static_cast<uint32_t>(abs(dx) + abs(dy)) * 45;
            if (elapsed < delay || elapsed - delay >= 300) continue;
            mixPixel(dst, i, scaled(colour, 255 - (elapsed - delay) * 255 / 300));
        }
        break;

    case ANIM_RING: {
        /* A round ring (Euclidean distance) grows one key per 120 ms. */
        const int32_t radius16 = static_cast<int32_t>(elapsed * 16 / 120);
        for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
            const int32_t dx = picX(i) - sx, dy = picY(i) - sy;
            const int32_t r16 = static_cast<int32_t>(isqrt32(static_cast<uint32_t>((dx * dx + dy * dy) * 256)));
            const int32_t off = abs(r16 - radius16);
            if (off >= 16) continue;
            mixPixel(dst, i, scaled(colour, static_cast<uint32_t>((16 - off) * 16 - 1) * fade / 255));
        }
        break;
    }

    case ANIM_FIREWORK: {
        /*
         * White-hot flash on the key, then 7 sparks around it (radius 2),
         * each at its own time and in a hue near the event colour.
         */
        if (elapsed < 150) {
            mixPixel(dst, src, scaled(blend(colour, CRGB::White, 128), 255 - elapsed * 255 / 150));
        }
        const uint8_t hue = rgb2hsv_approximate(colour).h;
        for (uint8_t s = 0; s < 7; ++s) {
            const uint32_t x = static_cast<uint32_t>(event.seed) * 31 + s * 97 + 13;
            const int8_t ox = static_cast<int8_t>(x % 5) - 2;
            const int8_t oy = static_cast<int8_t>((x / 5) % 5) - 2;
            if (ox == 0 && oy == 0) continue;
            const int16_t key = keyAt(sx + ox, sy + oy);
            if (key < 0) continue;
            const uint32_t delay = 60 + (x * 7) % 240;
            if (elapsed < delay || elapsed - delay >= 320) continue;
            const uint32_t t = elapsed - delay;
            const uint32_t level = t < 40 ? t * 255 / 40 : 255 - (t - 40) * 255 / 280;
            const uint8_t sparkHue = static_cast<uint8_t>(hue + (x * 13) % 80 - 40);
            mixPixel(dst, static_cast<uint8_t>(key), CHSV(sparkHue, 200, static_cast<uint8_t>(level)));
        }
        break;
    }

    case ANIM_COMET: {
        /*
         * Two streaks shoot left and right along the row (1 key per 70 ms,
         * 3-key tails), the key itself flashes as they launch.
         */
        const int32_t head16 = static_cast<int32_t>(elapsed * 16 / 70);
        for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
            if (picY(i) != sy) continue;
            const int32_t d16 = abs(picX(i) - sx) * 16;
            const uint32_t level = tailLevel(head16 - d16, 48);
            if (level) mixPixel(dst, i, scaled(colour, level));
        }
        break;
    }

    case ANIM_RAIN: {
        /*
         * A drop falls down the key's column (1 key per 110 ms, short tail)
         * and splashes sideways when it reaches the bottom row.
         */
        const int32_t head16 = static_cast<int32_t>(elapsed * 16 / 110);
        for (int8_t y = sy; y < PIC_H; ++y) {
            const uint32_t level = tailLevel(head16 - (y - sy) * 16, 40);
            if (level) mixPixel(dst, static_cast<uint8_t>(keyAt(sx, y)), scaled(colour, level));
        }
        const uint32_t landed = static_cast<uint32_t>(PIC_H - 1 - sy) * 110 + 40;
        if (elapsed >= landed && elapsed - landed < 220) {
            const uint32_t level = 220 - (elapsed - landed);
            for (int8_t ox = -1; ox <= 1; ox += 2) {
                const int16_t key = keyAt(sx + ox, PIC_H - 1);
                if (key >= 0) mixPixel(dst, static_cast<uint8_t>(key), scaled(colour, level));
            }
        }
        break;
    }

    case ANIM_HEARTBEAT: {
        /* Thump-thump: a strong and a weaker beat; neighbours echo faintly. */
        const uint32_t beat = max(triangle(elapsed, 0, 180), triangle(elapsed, 260, 200) * 170 / 255);
        if (!beat) break;
        mixPixel(dst, src, scaled(colour, beat));
        static const int8_t N4[4][2] = { {0, -1}, {1, 0}, {0, 1}, {-1, 0} };
        for (uint8_t n = 0; n < 4; ++n) {
            const int16_t key = keyAt(sx + N4[n][0], sy + N4[n][1]);
            if (key >= 0) mixPixel(dst, static_cast<uint8_t>(key), scaled(colour, beat * 70 / 255));
        }
        break;
    }

    case ANIM_BLOOM: {
        /* A soft glow swells (250 ms) and slowly fades over the 5x5 area. */
        const uint32_t env = elapsed < 250 ? elapsed * 255 / 250
                                           : 255 - (elapsed - 250) * 255 / (event.durationMs - 250);
        static const uint8_t WEIGHT[3] = { 255, 140, 45 };
        for (int8_t oy = -2; oy <= 2; ++oy) {
            for (int8_t ox = -2; ox <= 2; ++ox) {
                const int16_t key = keyAt(sx + ox, sy + oy);
                if (key < 0) continue;
                const uint8_t ring = static_cast<uint8_t>(max(abs(ox), abs(oy)));
                mixPixel(dst, static_cast<uint8_t>(key), scaled(colour, env * WEIGHT[ring] / 255));
            }
        }
        break;
    }

    case ANIM_ORBIT: {
        /* A dot with a short tail runs once around the 8 neighbours. */
        static const int8_t RING8[8][2] = { {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1} };
        const int32_t pos16 = static_cast<int32_t>(elapsed * 8 * 16 / event.durationMs);
        for (uint8_t k = 0; k < 8; ++k) {
            const uint32_t level = tailLevel(pos16 - k * 16, 40);
            if (!level) continue;
            const int16_t key = keyAt(sx + RING8[k][0], sy + RING8[k][1]);
            if (key >= 0) mixPixel(dst, static_cast<uint8_t>(key), scaled(colour, level));
        }
        mixPixel(dst, src, scaled(colour, static_cast<uint32_t>(fade) * 70 / 255));
        break;
    }

    case ANIM_RAINBOW: {
        /* Ripple whose successive rings step through the hue wheel. */
        if (elapsed < 450) mixPixel(dst, src, scaled(colour, 255 - elapsed * 255 / 450));
        const uint8_t hue = rgb2hsv_approximate(colour).h;
        for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
            const uint8_t distance = static_cast<uint8_t>(abs(picX(i) - sx) + abs(picY(i) - sy));
            if (distance == 0) continue;
            const uint32_t delay = distance * 65UL;
            if (elapsed < delay || elapsed - delay >= 350) continue;
            const uint8_t level = static_cast<uint8_t>(255 - (elapsed - delay) * 255 / 350);
            mixPixel(dst, i, CHSV(static_cast<uint8_t>(hue + distance * 28), 255, level));
        }
        break;
    }

    case ANIM_STROBE: {
        /* Four short flashes (55 ms on every 150 ms), each a little dimmer. */
        const uint32_t flash = elapsed / 150;
        if (flash < 4 && elapsed % 150 < 55) {
            mixPixel(dst, src, scaled(colour, 255 - flash * 50));
        }
        break;
    }

    default:
        break;
    }
}

void LedController::computeBle(CRGB *dst, uint32_t nowMs) {
    if (!_bleConnected) {
        /*
         * Disconnected: only the first key pulses blue (energy saving); the
         * rest of the matrix keeps the normal animation.
         */
        fillSolid(dst, CRGB::Black);
        const uint8_t level = 20 + (sin8(scaledTime(nowMs, 128) / 5) * 235UL) / 255UL;
        CRGB c = CRGB::Blue;
        c.nscale8_video(level);
        dst[0] = c;
        return;
    }

    const uint32_t elapsed = nowMs - _bleChangedAtMs;
    const uint32_t litCount = min(static_cast<uint32_t>(Config::NUM_KEYS),
                                  static_cast<uint32_t>(elapsed * Config::NUM_KEYS / 1200UL + 1));
    const uint8_t lit = static_cast<uint8_t>(litCount);
    fillSolid(dst, CRGB::Black);
    for (uint8_t i = 0; i < lit; ++i) dst[i] = CHSV(96, 255, 220);
}

void LedController::applyBacklightFloor() {
    /*
     * Backlight = the minimum brightness of every key. Brightness is the
     * largest channel (not luma, which made blue keys count as dark).
     *   - keys already at or above the floor are untouched;
     *   - a dimmer key is brought up to the floor, its own colour kept and
     *     blended toward the backlight colour as it gets darker, so a fading
     *     effect glides smoothly into the backlight;
     *   - a dark key shows the backlight colour at the floor level.
     * The level is linear (the web fader and the menu's gamma ranges already
     * shape it); it is off while the LEDs sleep.
     */
    if (_sleeping || _s.backlightBrightness == 0) return;
    const uint8_t floorV = _s.backlightBrightness;
    CRGB tint(_s.backlightR, _s.backlightG, _s.backlightB);
    const uint8_t tintV = max(tint.r, max(tint.g, tint.b));
    if (tintV == 0) tint = CRGB(floorV, floorV, floorV); // no colour set: neutral
    else tint = CRGB(tint.r * floorV / tintV, tint.g * floorV / tintV, tint.b * floorV / tintV);
    for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
        CRGB &c = _frame[i];
        const uint8_t v = max(c.r, max(c.g, c.b));
        if (v >= floorV) continue;
        if (v == 0) {
            c = tint;
            continue;
        }
        const CRGB own(c.r * floorV / v, c.g * floorV / v, c.b * floorV / v);
        c = blend(tint, own, static_cast<fract8>(v * 255 / floorV));
    }
}

void LedController::renderFrame(uint32_t nowMs) {
    _mixNowMs = nowMs;
    if (_sleeping) {
        computeSleep(_frame, nowMs);
    } else {
        computeBase(_frame, nowMs);
        renderAnimationEvents(_frame, nowMs); // layer flashes + keypress fx, each mixed in

        const bool connectionSuccess = _bleConnected &&
            static_cast<uint32_t>(nowMs - _bleChangedAtMs) < 1200;
        if (_s.bleIndicators && (!_bleConnected || connectionSuccess)) {
            computeBle(_plane, nowMs);
            mixInto(_frame, _plane);
        }
        applyBacklightFloor();
    }

    /*
     * Overlay plane (menu UI: nav keys, colour picker palette; games) is
     * always on top and never mixed: its colours must read exactly.
     */
    for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
        if (!_overlaySet[i]) continue;
        _frame[i] = _overlay[i];
        _affected[i] = true;
    }

    for (uint8_t index = 0; index < Config::NUM_KEYS; ++index) {
        _leds[matrixToLedIndex(index / Config::COLS, index % Config::COLS)] = _frame[index];
    }
    _out.publish(_leds, _s.brightness);

    clearOverlay();
    memset(_affected, 0, sizeof(_affected));

    /* HUE RAND: keep the hue of LEDs that are still mixing, re-roll the rest. */
    for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
        if (!_hueMixed[i]) _randHue[i] = random8();
        _hueMixed[i] = false;
    }
}

void LedController::update(uint32_t nowMs) {
    expireAnimationEvents(nowMs);
    /*
     * Frames are rendered on demand: LedOutput asks for one per processed
     * frame period (10 ms at 100 fps, 20 ms at 50 fps), right after it
     * latched the previous one, so rendering is locked to the output.
     */
    if (!_out.takeFrameRequest()) return;
    _lastFrameMs = nowMs;
    if (!_s.enabled) {
        fillSolid(_leds, CRGB::Black);
        _out.publish(_leds, 0);
        return;
    }

    _sleeping = _s.sleepTimeoutMs != 0 &&
                static_cast<uint32_t>(nowMs - _lastActivityMs) >= _s.sleepTimeoutMs;
    renderFrame(nowMs);
}
