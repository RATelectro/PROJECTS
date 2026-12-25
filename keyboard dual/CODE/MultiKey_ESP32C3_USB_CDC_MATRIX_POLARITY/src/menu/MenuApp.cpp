#include "MenuApp.h"
#include "../../Keyboard.h"
#include "../../KeyNames.h"
#include "../../HidUsages.h"
#include "../display/Ssd1306.h"
#include "../display/Icons.h"
#include "../led/Palettes.h"
#include "../games/Games.h"
#include <stdio.h>
#include <string.h>

namespace {

/* Timing */

constexpr uint32_t TRANSITION_ICON_MS = 520; // icon splash (slow enough to read)
constexpr uint32_t TRANSITION_MS = 160;      // list slide
constexpr uint32_t LONG_PRESS_MS = 450;
constexpr uint32_t REPEAT_DELAY_MS = 380;    // first auto-repeat
constexpr uint32_t PALETTE_STEP_MS = 650;    // held up/down in the picker
constexpr uint32_t MORPH_FULL_MS = 1500;     // held left/right: 0 -> 100 % blend
constexpr uint32_t MORPH_SHOW_MS = 1500;     // blend amount stays on screen
constexpr uint32_t HINT_SWAP_MS = 2500;      // picker hint bar alternates
constexpr uint32_t NAV_BIND_TIMEOUT_MS = 6000;
constexpr uint32_t TOAST_MS = 2200; // outlasts the ~0.7 s screen transition
constexpr uint16_t GAMMA_STEPS = 16;

/* Picture layout: 7 keys wide (matrix rows) x 5 tall (matrix cols). */
constexpr uint8_t PIC_W = Config::ROWS;
constexpr uint8_t PIC_H = Config::COLS;

inline uint8_t keyPicCol(uint8_t key) { return key / Config::COLS; }
inline uint8_t keyPicRow(uint8_t key) { return key % Config::COLS; }
inline uint8_t picToKey(uint8_t col, uint8_t row) { return col * Config::COLS + row; }
inline uint8_t keyToPos(uint8_t key) { return keyPicRow(key) * PIC_W + keyPicCol(key); }
inline uint8_t posToKey(uint8_t pos) { return picToKey(pos % PIC_W, pos / PIC_W); }

/* HID key picker pages */

struct CharPage {
    const char *title;
    uint8_t usages[30];
    uint8_t count;
};

const CharPage CHAR_PAGES[] = {
    { "LETTERS", {
        0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D,
        0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
        0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D }, 26 },
    { "DIGITS", {
        0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
        0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x33, 0x34, 0x35, 0x36, 0x37,
        0x38 }, 21 },
    { "CONTROL", {
        0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x39,
        0x52, 0x51, 0x50, 0x4F,
        0x4A, 0x4D, 0x4B, 0x4E, 0x49, 0x4C }, 16 },
    { "F-KEYS", {
        0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43,
        0x44, 0x45 }, 12 },
    { "MODIFIERS", { 0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7 }, 8 },
    { "MISC", {
        0x46, 0x47, 0x48, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x65 }, 10 },
};
constexpr uint8_t CHAR_PAGE_COUNT = sizeof(CHAR_PAGES) / sizeof(CHAR_PAGES[0]);
constexpr uint8_t CHAR_COLS = 6;
constexpr uint8_t CHAR_BUTTONS = 3; // bottom row: <PG, PG>, BACK

/*
 * Dynamic titles must outlive buildList(): one shared buffer is enough since
 * only one list is built at a time.
 */
char g_title[24];

const uint8_t *iconForScreen(MenuApp::ScreenId id) {
    switch (id) {
        case MenuApp::SCR_MAIN: return Icons::GEAR;
        case MenuApp::SCR_KB_MENU:
        case MenuApp::SCR_KEYGRID:
        case MenuApp::SCR_LAYERS: return Icons::KEYBOARD;
        case MenuApp::SCR_LED_MENU:
        case MenuApp::SCR_LED_GENERAL:
        case MenuApp::SCR_LED_PERKEY: return Icons::LED;
        case MenuApp::SCR_HID_MENU:
        case MenuApp::SCR_MULTIKEY: return Icons::CONNECTION;
        case MenuApp::SCR_GAMES: return Icons::GAMES;
        case MenuApp::SCR_OLED_MENU:
        case MenuApp::SCR_PICKER_FX: return Icons::SCREEN;
        case MenuApp::SCR_PALETTES:
        case MenuApp::SCR_PALETTE_EDIT: return Icons::PALETTE;
        default: return Icons::GEAR;
    }
}

const char *effectName(uint8_t effect) {
    switch (effect) {
        case LED_OFF: return "OFF";
        case LED_STATIC: return "STATIC";
        case LED_RAINBOW: return "RAINBOW";
        case LED_BREATHE: return "BREATHE";
        case LED_CUSTOM: return "CUSTOM";
        default: return "FOLLOW";
    }
}

const char *keypressName(uint8_t animation) {
    return animation <= KEYPRESS_LAST ? KEYPRESS_NAMES[animation] : "?";
}

const char *sleepName(uint8_t animation) {
    switch (animation) {
        case SLEEP_OFF: return "OFF";
        case SLEEP_BREATHE: return "BREATHE";
        case SLEEP_RAINBOW: return "RAINBOW";
        default: return "?";
    }
}

const char *mixName(uint8_t mode) {
    switch (mode) {
        case MIX_ADD_NORM: return "ADD NORM";
        case MIX_ADD: return "ADD CLIP";
        case MIX_MAX: return "MAX";
        case MIX_SCREEN: return "SCREEN";
        case MIX_HUE: return "HUE";
        case MIX_HUE_BLEND: return "HUE BLEND";
        case MIX_HUE_RAND: return "HUE RAND";
        case MIX_INTERFERE: return "INTERFERE";
        case MIX_SHIMMER: return "SHIMMER";
        case MIX_DIFFERENCE: return "DIFFERENCE";
        default: return "?";
    }
}

const char *kpColorName(uint8_t mode) {
    switch (mode) {
        case KP_COLOR_BASE: return "BASE";
        case KP_COLOR_FIXED: return "FIXED";
        case KP_COLOR_RANDOM: return "RANDOM";
        case KP_COLOR_CYCLE: return "CYCLE";
        default: return "?";
    }
}

const char *layerModeName(uint8_t mode) {
    switch (mode) {
        case LAYER_MOMENTARY: return "HOLD";
        case LAYER_SWITCH: return "SWITCH";
        case LAYER_MODAL: return "TOGGLE";
        default: return "?";
    }
}

/* Copies at most maxChars characters of text. */
void copyClipped(char *out, const char *text, uint8_t maxChars) {
    uint8_t i = 0;
    for (; i < maxChars && text[i] != '\0'; ++i) out[i] = text[i];
    out[i] = '\0';
}

/* Inverted button cell with centred text. */
void drawButton(Ssd1306 &d, int16_t x, int16_t y, int16_t w, const char *text, bool selected) {
    if (selected) d.fillRect(x, y, w, 8, true);
    else d.rect(x, y, w, 8, true);
    const int16_t tx = x + (w - static_cast<int16_t>(d.textWidth(text))) / 2 + 1;
    d.drawText(tx, y + 1, text, !selected);
}

/* 12x12 icon scaled 2x (24x24). */
void drawIcon2x(Ssd1306 &d, int16_t x, int16_t y, const uint8_t *icon) {
    for (uint8_t row = 0; row < 12; ++row) {
        for (uint8_t col = 0; col < 12; ++col) {
            if ((icon[row * 2 + (col / 8)] >> (7 - (col % 8))) & 1) d.fillRect(x + col * 2, y + row * 2, 2, 2, true);
        }
    }
}

} /* namespace */

/* Lifecycle */

void MenuApp::begin(MultiKey &keyboard) {
    _kbd = &keyboard;
    _state = STATE_IDLE;
    _depth = 0;
    syncNavKeys();
}

void MenuApp::open(bool force) {
    if (_kbd == nullptr) return;
    if (_exited && !force) return; // main menu exited: only a reboot reopens it
    _kbd->hid().releaseAll();
    _kbd->cli().emitHidReleaseAll();
    _navRelocated = false;
    syncNavKeys();
    for (uint8_t n = 0; n < 5; ++n) _navDown[n] = false;
    _lastActivityMs = millis();
    _stateEnteredMs = _lastActivityMs;
    if (_kbd->globals().bootMenuEnabled && !force) {
        _state = STATE_BOOT_CHOOSER;
        _bootFlashStartedMs = 0;
    } else {
        _state = STATE_SCREEN;
        _stack[0] = { SCR_MAIN, 0, 0 };
        _depth = 1;
    }
}

void MenuApp::close() {
    _state = STATE_IDLE;
    _depth = 0;
    _navRelocated = false;
    syncNavKeys();
    if (_kbd != nullptr) _kbd->led().clearOverlay();
}

void MenuApp::startGame(uint8_t index) {
    if (_kbd == nullptr) return;
    _kbd->games().start(index, *_kbd);
    _state = STATE_GAME;
    _lastActivityMs = millis();
}

/* Input */

void MenuApp::syncNavKeys() {
    if (_kbd == nullptr || _navRelocated) return;
    for (uint8_t n = 0; n < 5; ++n) _nav[n] = _kbd->globals().oledNavKeys[n];
}

bool MenuApp::isNavKey(uint8_t key) const {
    for (uint8_t n = 0; n < 5; ++n) {
        if (_nav[n] == key) return true;
    }
    return false;
}

MenuInput MenuApp::readInput(uint32_t nowMs) {
    MenuInput in;
    /* Logical order of _nav: up, right, left, down, enter. */
    bool press[5] = {}, rep[5] = {}, tap[5] = {}, longFired[5] = {}, held[5] = {};
    uint8_t accel = 1;
    for (uint8_t n = 0; n < 5; ++n) {
        if (!_navDown[n] && _kbd->justPressed(_nav[n])) {
            _navDown[n] = true;
            _navPhys[n] = _nav[n];
            _navDownMs[n] = nowMs;
            _navLongFired[n] = false;
            _navNextRepeatMs[n] = nowMs + REPEAT_DELAY_MS;
            press[n] = rep[n] = true;
            continue;
        }
        if (!_navDown[n]) continue;
        /*
         * Track the physical key captured at press time: the logical key may
         * have been moved (picker relocation) while it was held.
         */
        if (!_kbd->isPressed(_navPhys[n])) {
            if (!_navLongFired[n] && !_navSuppressed[n]) tap[n] = true;
            _navDown[n] = false;
            _navSuppressed[n] = false;
            continue;
        }
        /*
         * A key still held from the previous screen does nothing here: no
         * repeat, no long press, and its release is not a tap (the ENTER that
         * opened the colour picker used to pick and close it on release).
         */
        if (_navSuppressed[n]) continue;
        const uint32_t heldMs = nowMs - _navDownMs[n];
        if (heldMs >= LONG_PRESS_MS) {
            held[n] = true;
            if (!_navLongFired[n]) {
                _navLongFired[n] = true;
                longFired[n] = true;
            }
        }
        if (static_cast<int32_t>(nowMs - _navNextRepeatMs[n]) >= 0) {
            rep[n] = true;
            /*
             * Accelerate the longer the key is held: faster repeats, then
             * bigger steps (value editors multiply their step by accel).
             */
            const uint32_t interval = heldMs < 1200 ? 110 : heldMs < 2500 ? 60 : 35;
            _navNextRepeatMs[n] = nowMs + interval;
            accel = heldMs < 1500 ? 1 : heldMs < 3000 ? 4 : 16;
        }
    }
    in.up = press[0]; in.right = press[1]; in.left = press[2]; in.down = press[3]; in.enter = press[4];
    in.upRep = rep[0]; in.rightRep = rep[1]; in.leftRep = rep[2]; in.downRep = rep[3];
    in.accel = accel;
    in.tapUp = tap[0]; in.tapRight = tap[1]; in.tapLeft = tap[2]; in.tapDown = tap[3]; in.tapEnter = tap[4];
    in.longUp = longFired[0]; in.longRight = longFired[1]; in.longLeft = longFired[2];
    in.longDown = longFired[3]; in.longEnter = longFired[4];
    in.upHeld = held[0]; in.rightHeld = held[1]; in.leftHeld = held[2]; in.downHeld = held[3];
    in.enterHeld = held[4];

    for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
        if (_kbd->isPressed(i)) in.anyHeld = true;
    }
    for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
        if (!_kbd->justPressed(i) || isNavKey(i)) continue;
        in.pressedBody = true;
        in.bodyIndex = i;
        in.bodyRow = i / Config::COLS;
        in.bodyCol = i % Config::COLS;
        break;
    }
    if (in.anyHeld) _lastActivityMs = nowMs;
    return in;
}

void MenuApp::consumeNavKeys() {
    for (uint8_t n = 0; n < 5; ++n) {
        if (_navDown[n]) _navSuppressed[n] = true;
    }
}

void MenuApp::toast(const char *text) {
    copyClipped(_toast, text, sizeof(_toast) - 1);
    _toastMs = millis();
}

bool MenuApp::toastActive(uint32_t nowMs) const {
    return _toast[0] != '\0' && nowMs - _toastMs < TOAST_MS;
}

void MenuApp::askConfirm(uint8_t action, int16_t param, const char *question) {
    _confirmAction = action;
    _confirmParam = param;
    copyClipped(_confirmTitle, question, sizeof(_confirmTitle) - 1);
    pushScreen(SCR_CONFIRM);
}

void MenuApp::setNavOverlay(uint32_t nowMs, bool pulse) {
    const GlobalSettings &g = _kbd->globals();
    LedController &led = _kbd->led();
    /* Direct 0..255 level: the global LED brightness already attenuates. */
    const uint8_t v = g.menuNavBrightness > 255 ? 255 : static_cast<uint8_t>(g.menuNavBrightness);
    if (!pulse) {
        /* Menus: nav keys steadily lit (red, ENTER green), brighter while held. */
        const CRGB navColor(v, 0, 0);
        const CRGB enterColor = CHSV(96, 255, qadd8(v, 60));
        for (uint8_t n = 0; n < 5; ++n) {
            const uint8_t key = _nav[n];
            CRGB c = n == 4 ? enterColor : navColor;
            if (_kbd->isPressed(key)) c = n == 4 ? CRGB(255, 255, 255) : CRGB(qadd8(c.r, 120), qadd8(c.g, 120), qadd8(c.b, 120));
            led.setOverlayColor(key, c);
        }
        return;
    }

    /*
     * Colour picker: the nav keys show the palette colour under them and only
     * flash their nav colours briefly (navPulseMs every navPulseEveryMs, a
     * triangle envelope with extra brightness and a hue shift at its peak),
     * so the whole palette stays visible. A held nav key still lights up.
     */
    const UiSettings &ui = _kbd->ui();
    const uint32_t every = ui.navPulseEveryMs < 200 ? 200 : ui.navPulseEveryMs;
    const uint32_t t = nowMs % every;
    uint8_t k = 0;
    if (ui.navPulseMs > 0 && t < ui.navPulseMs) {
        const uint32_t half = ui.navPulseMs / 2 ? ui.navPulseMs / 2 : 1;
        const uint32_t tri = t < half ? t * 255 / half : (ui.navPulseMs - t) * 255 / half;
        k = static_cast<uint8_t>(tri > 255 ? 255 : tri);
    }
    const uint8_t hueShift = static_cast<uint8_t>(ui.navPulseHue * k / 255);
    const uint8_t level = qadd8(v, static_cast<uint8_t>(ui.navPulseBright * k / 255));
    const CRGB navColor = CHSV(hueShift, 255, level);
    const CRGB enterColor = CHSV(static_cast<uint8_t>(96 + hueShift), 255, qadd8(level, 60));
    const uint8_t count = pickerColorCount();
    for (uint8_t n = 0; n < 5; ++n) {
        const uint8_t key = _nav[n];
        const CRGB flash = n == 4 ? enterColor : navColor;
        if (_kbd->isPressed(key)) {
            led.setOverlayColor(key, n == 4 ? CRGB(255, 255, 255) : CRGB(qadd8(flash.r, 120), qadd8(flash.g, 120), qadd8(flash.b, 120)));
            continue;
        }
        if (k == 0) continue; // between flashes: the palette colour drawn below stays
        const uint8_t pos = keyToPos(key);
        const CRGB under = pos < count ? pickerColor(pos) : CRGB::Black;
        led.setOverlayColor(key, blend(under, flash, k));
    }
}

/* Screen stack */

void MenuApp::pushScreen(ScreenId id, int16_t param, int16_t param2) {
    if (_depth >= sizeof(_stack) / sizeof(_stack[0])) return;
    _transitionTarget = { id, param, param2 };
    _transitionForward = true;
    _transitionStartedMs = millis();
    _state = STATE_TRANSITION;
}

void MenuApp::popScreen() {
    if (_depth <= 1) {
        /* Slide out of the menu tree entirely. */
        _transitionTarget = { SCR_MAIN, 0, 0 };
        _transitionForward = false;
        _transitionStartedMs = millis();
        _state = STATE_TRANSITION;
        _depth = 0; // transition end closes to idle
        return;
    }
    --_depth;
    _transitionTarget = _stack[_depth - 1];
    _transitionForward = false;
    _transitionStartedMs = millis();
    _state = STATE_TRANSITION;
}

void MenuApp::popToScreen(ScreenId id) {
    for (int8_t i = static_cast<int8_t>(_depth) - 1; i >= 0; --i) {
        if (_stack[i].id == id) {
            _depth = static_cast<uint8_t>(i + 2);
            popScreen(); // lands on _stack[i]
            return;
        }
    }
    popScreen();
}

/* Main update */

void MenuApp::update(uint32_t nowMs) {
    if (_kbd == nullptr) return;

    if (_state == STATE_IDLE) {
        Ssd1306 &d = Display;
        d.clear();
        d.drawText(1, 0, "MULTIKEY READY", true);
        d.hline(0, 8, Config::OLED_WIDTH, true);
        char line[26];
        snprintf(line, sizeof(line), "LAYER %u %s", _kbd->activeLayer() + 1,
                 _kbd->layerName(_kbd->activeLayer()));
        d.drawText(1, 14, line, true);
        snprintf(line, sizeof(line), "BLE %s", _kbd->hid().isConnected() ? "LINKED" : "WAITING");
        d.drawText(1, 24, line, true);
        drawHintBar(d, 0, "MENU: RED KEYS AT BOOT");
        return;
    }

    syncNavKeys();
    const MenuInput in = readInput(nowMs);
    const State stateBefore = _state;
    const uint8_t depthBefore = _depth;

    switch (_state) {
    case STATE_BOOT_CHOOSER:
        handleBootChooser(in, nowMs);
        break;
    case STATE_TRANSITION: {
        /*
         * A key press finishes the animation at once and is handled by the
         * new screen, so fast navigation never loses presses.
         */
        const bool pressed = in.up || in.down || in.left || in.right || in.enter || in.pressedBody;
        const bool closing = _depth == 0 && !_transitionForward;
        if (static_cast<uint32_t>(nowMs - _transitionStartedMs) >= TRANSITION_MS + TRANSITION_ICON_MS ||
            (pressed && !closing)) {
            if (closing) {
                close();
            } else {
                if (_transitionForward) {
                    _stack[_depth] = _transitionTarget;
                    ++_depth;
                }
                _state = STATE_SCREEN;
                if (pressed) handleScreen(in, nowMs);
            }
        }
        break;
    }
    case STATE_SCREEN:
        handleScreen(in, nowMs);
        break;
    case STATE_VALUE_EDIT:
        handleValueEdit(in);
        break;
    case STATE_COLOR_PICKER:
        handleColorPicker(in, nowMs);
        break;
    case STATE_GAME: {
        Game *game = _kbd->games().active();
        if (game == nullptr) {
            popScreen();
            break;
        }
        if (in.left && _kbd->heldFor(_nav[2], 600)) game->exit();
        game->update(in, nowMs);
        if (game->finished()) {
            _kbd->games().stop();
            _kbd->led().clearOverlay();
            popScreen();
        }
        break;
    }
    default:
        break;
    }
    if (_state == STATE_IDLE) return; // closed this tick
    if (_state != stateBefore || _depth != depthBefore) consumeNavKeys();

    /*
     * LEDs: picker palette first, nav keys last so nothing covers them.
     * (Games and the boot chooser own the whole matrix.)
     */
    if (_state == STATE_COLOR_PICKER) renderPickerLeds(nowMs);
    if (_state != STATE_GAME && _state != STATE_BOOT_CHOOSER) {
        setNavOverlay(nowMs, _state == STATE_COLOR_PICKER);
    }

    /* Render one display frame. */
    Ssd1306 &d = Display;
    d.clear();
    switch (_state) {
    case STATE_BOOT_CHOOSER:
        drawBootChooser(d, nowMs);
        break;
    case STATE_TRANSITION:
        drawTransition(d, nowMs);
        break;
    case STATE_VALUE_EDIT:
        drawValueEdit(d, 0);
        break;
    case STATE_COLOR_PICKER:
        drawColorPicker(d, 0, nowMs);
        break;
    case STATE_GAME: {
        Game *game = _kbd->games().active();
        if (game != nullptr) game->render(d);
        break;
    }
    default:
        drawFrame(d, 0, nowMs);
        break;
    }
}

void MenuApp::drawTransition(Ssd1306 &d, uint32_t nowMs) {
    const uint32_t elapsed = nowMs - _transitionStartedMs;
    if (elapsed < TRANSITION_ICON_MS) {
        /*
         * Phase 1: the target's icon (2x, white on black) slides to the
         * centre with the screen name under it.
         */
        const bool closing = _depth == 0 && !_transitionForward;
        const uint8_t *icon = iconForScreen(_transitionTarget.id);
        const int16_t centre = (Config::OLED_WIDTH - 24) / 2;
        const int16_t start = _transitionForward ? Config::OLED_WIDTH : -24;
        const uint32_t travel = TRANSITION_ICON_MS * 2 / 3;
        const int16_t x = elapsed >= travel ? centre
            : static_cast<int16_t>(start + (centre - start) * static_cast<int32_t>(elapsed) / static_cast<int32_t>(travel));
        drawIcon2x(d, x, 10, icon);
        const char *title = "MENU";
        if (closing) {
            title = "KEYBOARD MODE";
        } else if (_transitionTarget.id == SCR_KEYGRID) {
            title = "EDIT KEYS";
        } else if (_transitionTarget.id == SCR_LED_PERKEY) {
            title = "PER-KEY COLOUR";
        } else if (_transitionTarget.id == SCR_KEY_CHARS) {
            title = "HID KEY";
        } else {
            MenuList probe;
            Screen target = _transitionTarget;
            buildList(target, probe);
            if (probe.title() != nullptr) title = probe.title();
        }
        const int16_t tx = (Config::OLED_WIDTH - static_cast<int16_t>(d.textWidth(title))) / 2;
        d.drawText(x - centre + tx, 40, title, true);
        return;
    }
    /* Phase 2: the screen slides in. */
    const uint32_t slideElapsed = elapsed - TRANSITION_ICON_MS;
    int16_t off = 0;
    if (slideElapsed < TRANSITION_MS) {
        const int16_t rest = static_cast<int16_t>(Config::OLED_WIDTH - slideElapsed * Config::OLED_WIDTH / TRANSITION_MS);
        off = _transitionForward ? rest : static_cast<int16_t>(-rest);
    }
    if (_depth == 0 && !_transitionForward) return; // closing: blank
    Screen target = _transitionTarget;
    drawScreen(target, d, off, nowMs);
}

void MenuApp::drawFrame(Ssd1306 &d, int16_t xOff, uint32_t nowMs) {
    if (_depth == 0) return;
    drawScreen(_stack[_depth - 1], d, xOff, nowMs);
}

void MenuApp::drawScreen(Screen &screen, Ssd1306 &d, int16_t xOff, uint32_t nowMs) {
    switch (screen.id) {
    case SCR_KEYGRID:
    case SCR_LED_PERKEY:
        drawKeyGrid(d, xOff, screen, nowMs);
        break;
    case SCR_KEY_CHARS:
        drawCharGrid(d, xOff, nowMs);
        break;
    default: {
        MenuList list;
        buildList(screen, list);
        list.select(screen.selected); // restore the cursor (rebuilt every frame)
        list.render(d, xOff, nowMs);
        if (screen.id == SCR_NAVKEYS && _navBindIndex != 255) {
            static const char *names[5] = { "UP", "RIGHT", "LEFT", "DOWN", "ENTER" };
            char line[24];
            snprintf(line, sizeof(line), "PRESS KEY FOR %s", names[_navBindIndex]);
            d.fillRect(xOff + 4, 20, Config::OLED_WIDTH - 8, 18, false);
            d.rect(xOff + 4, 20, Config::OLED_WIDTH - 8, 18, true);
            d.drawText(xOff + 8, 26, line, true);
            drawHintBar(d, xOff, "ANY KEY BINDS");
        } else {
            drawListHints(d, xOff, list);
        }
        break;
    }
    }
}

void MenuApp::drawListHints(Ssd1306 &d, int16_t xOff, const MenuList &list) const {
    const uint32_t nowMs = millis();
    if (toastActive(nowMs)) {
        drawToastBar(d, xOff, _toast);
        return;
    }
    if (list.count() > 1 && longTipPhase(nowMs)) {
        drawHintBar(d, xOff, "HOLD " GLYPH_UPDOWN " = FAST SCROLL");
        return;
    }
    const bool top = _depth <= 1;
    if (list.count() == 0) {
        drawHintBar(d, xOff, top ? GLYPH_LEFT "EXIT" : GLYPH_LEFT "BACK");
        return;
    }
    switch (list.kind(list.selected())) {
    case ITEM_SUB:
        drawHintBar(d, xOff, top ? GLYPH_LEFT "EXIT " GLYPH_UPDOWN "MOVE " GLYPH_RIGHT "OPEN"
                                 : GLYPH_LEFT "BACK " GLYPH_UPDOWN "MOVE " GLYPH_RIGHT "OPEN");
        break;
    case ITEM_ACTION:
        drawHintBar(d, xOff, top ? GLYPH_LEFT "EXIT " GLYPH_UPDOWN "MOVE " GLYPH_ENTER "SELECT"
                                 : GLYPH_LEFT "BACK " GLYPH_UPDOWN "MOVE " GLYPH_ENTER "SELECT");
        break;
    default:
        drawHintBar(d, xOff, top ? GLYPH_LEFT "EXIT " GLYPH_UPDOWN "MOVE " GLYPH_ENTER "EDIT"
                                 : GLYPH_LEFT "BACK " GLYPH_UPDOWN "MOVE " GLYPH_ENTER "EDIT");
        break;
    }
}

/* Boot chooser */

void MenuApp::handleBootChooser(const MenuInput &in, uint32_t nowMs) {
    LedController &led = _kbd->led();
    constexpr uint32_t FLASH_MS = 250;
    (void)in;

    /* Phase 2: the red keys flashed once - slide forward into the main menu. */
    if (_bootFlashStartedMs != 0) {
        const uint32_t elapsed = nowMs - _bootFlashStartedMs;
        const CRGB flashColor = (elapsed / 60) & 1 ? CRGB::White : CRGB(255, 0, 0);
        for (uint8_t k = 0; k < 4; ++k) led.setOverlayColor(Config::MENU_CORNER_KEYS[k], flashColor);
        if (elapsed >= FLASH_MS) {
            led.clearOverlay();
            pushScreen(SCR_MAIN);
        }
        return;
    }

    /* Phase 1: red corners lit; holding all four opens the main menu. */
    uint8_t redPressed = 0;
    for (uint8_t k = 0; k < 4; ++k) {
        led.setOverlayColor(Config::MENU_CORNER_KEYS[k], CRGB(255, 0, 0));
        if (_kbd->isPressed(Config::MENU_CORNER_KEYS[k])) ++redPressed;
    }
    if (redPressed == 4) {
        _bootFlashStartedMs = nowMs;
        return;
    }
    if (static_cast<uint32_t>(nowMs - _stateEnteredMs) >= _kbd->globals().bootMenuTimeMs) {
        led.clearOverlay();
        close();
    }
}

void MenuApp::drawBootChooser(Ssd1306 &d, uint32_t nowMs) {
    d.drawText(1, 0, "MAIN MENU", true);
    d.hline(0, 8, Config::OLED_WIDTH, true);
    if (_bootFlashStartedMs != 0) {
        d.drawText(1, 22, "OPENING...", true);
        return;
    }
    d.drawText(1, 16, "HOLD ALL FOUR RED", true);
    d.drawText(1, 26, "CORNER KEYS TO OPEN", true);
    char line[24];
    const uint32_t shown = nowMs - _stateEnteredMs;
    const uint32_t left = _kbd->globals().bootMenuTimeMs > shown
        ? (_kbd->globals().bootMenuTimeMs - shown) / 1000 : 0;
    snprintf(line, sizeof(line), "KEYBOARD MODE IN %lus", static_cast<unsigned long>(left + 1));
    drawHintBar(d, 0, line);
}

/* Key editor: keymap table */

void MenuApp::keyLabel(const KeyAction &action, char *out, uint8_t maxChars) const {
    if (action.type == ACTION_TRANSPARENT) {
        copyClipped(out, "..", maxChars);
    } else if (action.type == ACTION_LAYER) {
        /* L = hold (momentary), S = switch, T = toggle (modal); 1-based layer. */
        const char mode = action.layerMode == LAYER_SWITCH ? 'S' : action.layerMode == LAYER_MODAL ? 'T' : 'L';
        char buf[6];
        snprintf(buf, sizeof(buf), "%c%u", mode, action.layer + 1);
        copyClipped(out, buf, maxChars);
    } else if (action.usage == 0) {
        copyClipped(out, "", maxChars);
    } else {
        copyClipped(out, hidKeyName(action.usage, _kbd->globals().hidLang), maxChars);
    }
}

void MenuApp::drawKeyGrid(Ssd1306 &d, int16_t xOff, const Screen &screen, uint32_t nowMs) {
    /*
     * Physical orientation (as in the webapp): 7 keys wide x 5 tall.
     * Rows 9..53, then the yellow band: EXIT cell + selected key details.
     */
    constexpr uint8_t CELL_W = 18;
    constexpr uint8_t CELL_H = 9;
    const bool colourMode = screen.id == SCR_LED_PERKEY;
    const uint8_t layer = static_cast<uint8_t>(screen.param);
    char text[26];
    if (colourMode) snprintf(text, sizeof(text), "KEY COLOUR");
    else snprintf(text, sizeof(text), "L%u %s", layer + 1, _kbd->layerName(layer));
    text[18] = '\0'; // leave room for the hint on the right
    d.drawText(xOff + 1, 0, text, true);
    d.drawText(xOff + Config::OLED_WIDTH - 31, 0, GLYPH_ENTER "EDIT", true);

    const LedGlobalSettings led = _kbd->led().captureSettings();
    for (uint8_t key = 0; key < Config::NUM_KEYS; ++key) {
        const int16_t x = xOff + 1 + keyPicCol(key) * CELL_W;
        const int16_t y = 9 + keyPicRow(key) * CELL_H;
        const bool selected = key == _gridCursor;
        if (selected) d.fillRect(x, y, CELL_W - 1, CELL_H - 1, true);
        else d.rect(x, y, CELL_W - 1, CELL_H - 1, true);
        char label[5];
        if (colourMode) {
            const uint8_t *c = led.custom[key];
            snprintf(label, sizeof(label), "%s", (c[0] | c[1] | c[2]) ? "*" : "");
        } else {
            const KeyAction action = _kbd->keyAction(layer, key);
            keyLabel(action, label, 3);
            if (action.type == ACTION_HID && action.modifiers != 0) {
                d.pixel(x + 1, y + 1, !selected); // modifier mark
            }
        }
        const int16_t tx = x + (CELL_W - 1 - static_cast<int16_t>(d.textWidth(label))) / 2 + 1;
        d.drawText(tx, y + 1, label, !selected);
    }

    /* Yellow band: EXIT "key" below the table + details of the cursor key. */
    const bool onExit = _gridCursor == 255;
    (void)nowMs;
    drawButton(d, xOff, 56, 26, "EXIT", onExit);
    if (toastActive(millis())) {
        d.fillRect(xOff + 28, 56, Config::OLED_WIDTH - 28, 8, true);
        d.drawText(xOff + 30, 57, _toast, false);
        return;
    }
    if (onExit) {
        d.drawText(xOff + 30, 57, GLYPH_ENTER "LEAVE " GLYPH_UP "TABLE", true);
        return;
    }
    if (longTipPhase(millis())) {
        d.drawText(xOff + 30, 57, "HOLD " GLYPH_LEFT " = BACK", true);
        return;
    }
    const KeyAction action = _kbd->keyAction(layer, _gridCursor);
    const uint8_t pic = keyToPos(_gridCursor) + 1;
    if (colourMode) {
        const uint8_t *c = led.custom[_gridCursor];
        snprintf(text, sizeof(text), "#%u %02X%02X%02X", pic, c[0], c[1], c[2]);
    } else if (action.type == ACTION_LAYER) {
        snprintf(text, sizeof(text), "#%u L%u %s", pic, action.layer + 1, layerModeName(action.layerMode));
    } else if (action.type == ACTION_TRANSPARENT) {
        snprintf(text, sizeof(text), "#%u TRANSPARENT", pic);
    } else if (action.usage == 0 && action.modifiers == 0) {
        snprintf(text, sizeof(text), "#%u NONE", pic);
    } else {
        const uint8_t m = action.modifiers;
        snprintf(text, sizeof(text), "#%u %s%s%s%s%s", pic,
                 (m & (MOD_LCTRL | MOD_RCTRL)) ? "C+" : "", (m & (MOD_LSHIFT | MOD_RSHIFT)) ? "S+" : "",
                 (m & (MOD_LALT | MOD_RALT)) ? "A+" : "", (m & (MOD_LGUI | MOD_RGUI)) ? "G+" : "",
                 action.usage ? hidKeyName(action.usage, _kbd->globals().hidLang) : "");
    }
    d.drawText(xOff + 30, 57, text, true);
}

void MenuApp::handleKeyGrid(Screen &screen, const MenuInput &in) {
    /*
     * All four arrows move (the table has an EXIT "key" under its bottom
     * row instead of LEFT-to-leave); ENTER or pressing the physical key opens.
     */
    const bool colourMode = screen.id == SCR_LED_PERKEY;
    _editLayer = static_cast<uint8_t>(screen.param);
    if (_gridCursor != 255 && _gridCursor >= Config::NUM_KEYS) _gridCursor = 0;

    if (_gridCursor == 255) {
        if (in.upRep) _gridCursor = _gridLastKey;
        if (in.enter) {
            popScreen();
            return;
        }
    } else {
        const uint8_t col = keyPicCol(_gridCursor);
        const uint8_t row = keyPicRow(_gridCursor);
        if (in.upRep && row > 0) _gridCursor = picToKey(col, row - 1);
        if (in.downRep) {
            if (row + 1 < PIC_H) {
                _gridCursor = picToKey(col, row + 1);
            } else if (in.down) { // only a fresh press leaves the table
                _gridLastKey = _gridCursor;
                _gridCursor = 255;
                return;
            }
        }
        if (in.leftRep && col > 0) _gridCursor = picToKey(col - 1, row);
        if (in.rightRep && col + 1 < PIC_W) _gridCursor = picToKey(col + 1, row);
    }
    if (in.longLeft) {
        popScreen();
        return;
    }

    uint8_t chosen = 255;
    if (in.pressedBody) chosen = in.bodyIndex;
    else if (in.enter && _gridCursor != 255) chosen = _gridCursor;
    if (chosen == 255) return;
    _gridCursor = chosen;
    _editKey = chosen;
    if (colourMode) {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        startColorPicker(CT_PERKEY, chosen, 0, CRGB(s.custom[chosen][0], s.custom[chosen][1], s.custom[chosen][2]));
    } else {
        pushScreen(SCR_KEY_ACTION, chosen, _editLayer);
    }
}

/* Key editor: HID usage grid */

void MenuApp::fillCharGrid() {
    if (_charPage >= CHAR_PAGE_COUNT) _charPage = 0;
    const CharPage &page = CHAR_PAGES[_charPage];
    _charCount = page.count;
    memcpy(_charUsages, page.usages, page.count);
    if (_charCursor >= _charCount + CHAR_BUTTONS) _charCursor = 0;
}

void MenuApp::drawCharGrid(Ssd1306 &d, int16_t xOff, uint32_t nowMs) {
    fillCharGrid();
    char text[26];
    if (longTipPhase(nowMs)) snprintf(text, sizeof(text), "HOLD " GLYPH_LEFT " = BACK");
    else snprintf(text, sizeof(text), "%s %u/%u", CHAR_PAGES[_charPage].title, _charPage + 1, CHAR_PAGE_COUNT);
    d.drawText(xOff + 1, 0, text, true);
    d.drawText(xOff + Config::OLED_WIDTH - 26, 0, GLYPH_ENTER "SET", true);
    d.hline(xOff, 8, Config::OLED_WIDTH, true);
    constexpr uint8_t CELL_W = 21;
    const uint8_t lang = _kbd->globals().hidLang;
    for (uint8_t i = 0; i < _charCount; ++i) {
        const int16_t x = xOff + (i % CHAR_COLS) * CELL_W;
        const int16_t y = 10 + (i / CHAR_COLS) * 9;
        const bool selected = i == _charCursor;
        char label[5];
        copyClipped(label, hidKeyName(_charUsages[i], lang), 4);
        if (selected) d.fillRect(x, y - 1, CELL_W - 1, 9, true);
        d.drawText(x + 1, y, label, !selected);
    }
    /* Yellow band: page buttons and BACK, reached by moving down. */
    static const char *buttons[CHAR_BUTTONS] = { "<PG", "PG>", "BACK" };
    for (uint8_t b = 0; b < CHAR_BUTTONS; ++b) {
        drawButton(d, xOff + b * 28, 56, 26, buttons[b], _charCursor == _charCount + b);
    }
    snprintf(text, sizeof(text), "#%u", keyToPos(_editKey) + 1);
    d.drawText(xOff + 88, 57, text, true);
}

void MenuApp::handleCharGrid(Screen &screen, const MenuInput &in) {
    fillCharGrid();
    _editKey = static_cast<uint8_t>(screen.param);
    _editLayer = static_cast<uint8_t>(screen.param2);
    const uint8_t count = _charCount;
    const uint8_t lastRowStart = static_cast<uint8_t>((count - 1) / CHAR_COLS * CHAR_COLS);

    if (_charCursor < count) {
        const uint8_t col = _charCursor % CHAR_COLS;
        if (in.upRep && _charCursor >= CHAR_COLS) _charCursor -= CHAR_COLS;
        if (in.downRep) {
            if (_charCursor + CHAR_COLS < count) _charCursor += CHAR_COLS;
            else if (in.down) _charCursor = count + (col * CHAR_BUTTONS) / CHAR_COLS;
        }
        if (in.leftRep && col > 0) --_charCursor;
        if (in.rightRep && col + 1 < CHAR_COLS && _charCursor + 1 < count) ++_charCursor;
    } else {
        const uint8_t button = _charCursor - count;
        if (in.up) {
            const uint8_t col = static_cast<uint8_t>((button * CHAR_COLS) / CHAR_BUTTONS);
            const uint8_t target = static_cast<uint8_t>(lastRowStart + col);
            _charCursor = target < count ? target : count - 1;
        }
        if (in.leftRep && button > 0) --_charCursor;
        if (in.rightRep && button + 1 < CHAR_BUTTONS) ++_charCursor;
    }
    if (in.longLeft) {
        popScreen();
        return;
    }
    if (!in.enter) return;

    if (_charCursor < count) {
        _editUsage = _charUsages[_charCursor];
        const KeyAction current = _kbd->keyAction(_editLayer, _editKey);
        _editMods = current.type == ACTION_HID ? current.modifiers : 0;
        pushScreen(SCR_KEY_MODS, _editKey, _editLayer);
        return;
    }
    const uint8_t button = _charCursor - count;
    if (button == 2) {
        popScreen();
        return;
    }
    _charPage = button == 0 ? (_charPage + CHAR_PAGE_COUNT - 1) % CHAR_PAGE_COUNT
                            : (_charPage + 1) % CHAR_PAGE_COUNT;
    fillCharGrid();
    _charCursor = static_cast<uint8_t>(_charCount + button); // stay on the button
}

/* Value editor */

const char *MenuApp::valueName(uint8_t target, uint16_t value) const {
    switch (target) {
    case VT_EFFECT: return effectName(static_cast<uint8_t>(value));
    case VT_LAYER_EFFECT: return value >= 5 ? "FOLLOW" : effectName(static_cast<uint8_t>(value));
    case VT_KEYPRESS_ANIM: return keypressName(static_cast<uint8_t>(value));
    case VT_KP_COLOR_MODE: return kpColorName(static_cast<uint8_t>(value));
    case VT_SLEEP_ANIM: return sleepName(static_cast<uint8_t>(value));
    case VT_MIX: return mixName(static_cast<uint8_t>(value));
    case VT_LED_DITHER_BITS: return value ? "BITS" : "AUTO";
    case VT_LED_DITHER_MIN: return value ? "LEVELS ROUNDED" : "OFF";
    case VT_LED_CLOCK: return value ? "MAX ~740HZ" : "GRID 400HZ";
    case VT_LED_ENABLE: case VT_FLASH_ENABLE: case VT_LED_DITHER: case VT_LED_JITTER: case VT_MK_ENABLE:
    case VT_MK_SLAVE_SAVE: case VT_BOOT_MENU_ENABLE: case VT_MENU_HOLD_ENABLE:
        return value ? "ON" : "OFF";
    case VT_USB_MODE: return value ? "CONFIG" : "HID";
    case VT_BT_MODE: return value ? "COM PORT" : "HID";
    case VT_ROLLOVER: return value ? "NKRO" : "6KRO";
    case VT_LED_RATE: return "FPS";
    case VT_HOLD: case VT_FLASH_FADE: case VT_BOOT_TIME: case VT_UI_SEL_MS:
    case VT_UI_NAV_MS: case VT_UI_NAV_EVERY:
        return "MS";
    case VT_SLEEP_TIMEOUT: case VT_OLED_SLEEP: return value ? "S" : "NEVER";
    default: return nullptr;
    }
}

void MenuApp::editValue(const char *title, uint16_t current, uint16_t min,
                        uint16_t max, uint16_t step, bool brightness, uint8_t target) {
    _valueTitle = title;
    _valueWorking = current < min ? min : current > max ? max : current;
    _valueOriginal = _valueWorking;
    _valueMin = min;
    _valueMax = max;
    _valueStep = step ? step : 1;
    _valueMultiplier = 1;
    _valueBrightness = brightness;
    _valueBrightnessRange = 0;
    _valueTarget = target;
    _stateEnteredMs = millis();
    _state = STATE_VALUE_EDIT;
}

void MenuApp::drawValueEdit(Ssd1306 &d, int16_t xOff) {
    d.drawText(xOff + 1, 0, _valueTitle, true);
    d.hline(xOff, 8, Config::OLED_WIDTH, true);
    char line[28];
    const char *name = valueName(_valueTarget, _valueWorking);
    if (name != nullptr) snprintf(line, sizeof(line), "%u %s", _valueWorking, name);
    else snprintf(line, sizeof(line), "%u", _valueWorking);
    d.drawText(xOff + 1, 13, line, true);

    const uint16_t span = _valueMax > _valueMin ? _valueMax - _valueMin : 1;
    const uint8_t width = static_cast<uint8_t>(
        (static_cast<uint32_t>(_valueWorking - _valueMin) * (Config::OLED_WIDTH - 4)) / span);
    d.rect(xOff + 1, 23, Config::OLED_WIDTH - 2, 8, true);
    d.fillRect(xOff + 2, 24, width, 6, true);
    snprintf(line, sizeof(line), "%u", _valueMin);
    d.drawText(xOff + 1, 34, line, true);
    snprintf(line, sizeof(line), "%u", _valueMax);
    d.drawText(xOff + Config::OLED_WIDTH - 1 - d.textWidth(line), 34, line, true);

    const bool rangeOption = _valueBrightness;
    const bool stepOption = !_valueBrightness && (_valueMax - _valueMin) / _valueStep >= 20;
    if (_valueBrightnessRange != 0) {
        static const char *ranges[4] = { "", "GAMMA STEPS 0-50", "GAMMA STEPS 50-100", "GAMMA STEPS 100-255" };
        d.drawText(xOff + 1, 45, ranges[_valueBrightnessRange], true);
    } else if (stepOption) {
        snprintf(line, sizeof(line), "STEP %u  HOLD=FASTER", _valueStep * _valueMultiplier);
        d.drawText(xOff + 1, 45, line, true);
    }
    if (longTipPhase(millis()) && _valueMax - _valueMin > 2) {
        drawHintBar(d, xOff, "HOLD " GLYPH_UPDOWN " = FASTER");
    } else if (rangeOption) {
        drawHintBar(d, xOff, GLYPH_LEFT "CANCEL " GLYPH_UPDOWN "SET " GLYPH_ENTER "SAVE " GLYPH_RIGHT "GAMMA");
    } else if (stepOption) {
        drawHintBar(d, xOff, GLYPH_LEFT "CANCEL " GLYPH_UPDOWN "SET " GLYPH_ENTER "SAVE " GLYPH_RIGHT "STEP");
    } else {
        drawHintBar(d, xOff, GLYPH_LEFT "CANCEL " GLYPH_UPDOWN "SET " GLYPH_ENTER "SAVE");
    }
}

void MenuApp::handleValueEdit(const MenuInput &in) {
    if (in.left) {
        /* OLED brightness previews live (RAM only); cancel restores the saved level. */
        if (_valueTarget == VT_OLED_BRIGHT && _valueWorking != _valueOriginal) {
            Display.setBrightness(static_cast<uint8_t>(_valueOriginal));
        }
        _state = STATE_SCREEN; // cancel
        return;
    }
    if (in.enter) {
        applyValue(_valueWorking);
        _state = STATE_SCREEN;
        return;
    }

    if (_valueBrightnessRange != 0) {
        /* Nonlinear brightness: 16 perceptual (gamma) steps inside a range. */
        static const uint16_t rangeLo[4] = { 0, 0, 50, 100 };
        static const uint16_t rangeHi[4] = { 0, 50, 100, 255 };
        const uint16_t lo = rangeLo[_valueBrightnessRange];
        const uint16_t hi = rangeHi[_valueBrightnessRange];
        uint16_t stepIndex = 0;
        for (uint16_t i = 0; i < GAMMA_STEPS; ++i) {
            const uint16_t v = lo + (static_cast<uint32_t>(gammaBrightness(
                static_cast<uint8_t>(i * 255 / (GAMMA_STEPS - 1)))) * (hi - lo)) / 255;
            if (v <= _valueWorking) stepIndex = i;
        }
        if (in.upRep && stepIndex + 1 < GAMMA_STEPS) ++stepIndex;
        if (in.downRep && stepIndex > 0) --stepIndex;
        if (in.upRep || in.downRep) {
            _valueWorking = lo + (static_cast<uint32_t>(gammaBrightness(
                static_cast<uint8_t>(stepIndex * 255 / (GAMMA_STEPS - 1)))) * (hi - lo)) / 255;
            if (_valueTarget == VT_OLED_BRIGHT) Display.setBrightness(static_cast<uint8_t>(_valueWorking));
        }
        if (in.right) _valueBrightnessRange = _valueBrightnessRange >= 3 ? 0 : _valueBrightnessRange + 1;
        return;
    }

    const uint32_t step = static_cast<uint32_t>(_valueStep) * _valueMultiplier * in.accel;
    if (in.upRep) {
        const uint32_t v = static_cast<uint32_t>(_valueWorking) + step;
        _valueWorking = v > _valueMax ? _valueMax : static_cast<uint16_t>(v);
    }
    if (in.downRep) {
        _valueWorking = _valueWorking < _valueMin + step ? _valueMin
                        : static_cast<uint16_t>(_valueWorking - step);
    }
    if ((in.upRep || in.downRep) && _valueTarget == VT_OLED_BRIGHT) {
        Display.setBrightness(static_cast<uint8_t>(_valueWorking));
    }
    if (in.right) {
        /* RIGHT = option: gamma ranges for brightness, step size otherwise. */
        if (_valueBrightness) {
            _valueBrightnessRange = 1;
        } else {
            const uint32_t steps = (_valueMax - _valueMin) / _valueStep;
            _valueMultiplier = _valueMultiplier == 1 && steps >= 20 ? 10
                             : _valueMultiplier == 10 && steps >= 200 ? 100 : 1;
        }
    }
}

void MenuApp::applyValue(uint16_t value) {
    GlobalSettings &g = _kbd->globals();
    LedController &led = _kbd->led();
    UiSettings &ui = _kbd->ui();
    switch (_valueTarget) {
    case VT_LED_ENABLE: led.setEnabled(value != 0); break;
    case VT_LED_RATE: case VT_LED_DITHER: case VT_LED_DITHER_BITS: case VT_LED_DITHER_MIN:
    case VT_LED_CLOCK: case VT_LED_JITTER: {
        LedOutputSettings o = led.outputSettings();
        if (_valueTarget == VT_LED_RATE) o.rate = value >= 75 ? 100 : 50;
        else if (_valueTarget == VT_LED_DITHER) o.dither = value ? 1 : 0;
        else if (_valueTarget == VT_LED_DITHER_BITS) o.ditherBits = static_cast<uint8_t>(value);
        else if (_valueTarget == VT_LED_DITHER_MIN) o.ditherMin = static_cast<uint8_t>(value);
        else if (_valueTarget == VT_LED_CLOCK) o.clock = value ? LED_CLOCK_MAX : LED_CLOCK_GRID;
        else o.jitter = value ? 1 : 0;
        _kbd->setLedOutput(o);
        break;
    }
    case VT_FLASH_ENABLE: {
        const LedGlobalSettings s = led.captureSettings();
        led.setLayerFlash(value != 0,
                          CRGB(s.nextLayerColorR, s.nextLayerColorG, s.nextLayerColorB),
                          CRGB(s.prevLayerColorR, s.prevLayerColorG, s.prevLayerColorB),
                          s.layerFlashFadeMs);
        break;
    }
    case VT_BRIGHTNESS: led.setBrightness(static_cast<uint8_t>(value)); break;
    case VT_FX_SPEED: led.setEffectSpeed(static_cast<uint8_t>(value)); break;
    case VT_KEYPRESS_SPEED: led.setKeypressSpeed(static_cast<uint8_t>(value)); break;
    case VT_SLEEP_TIMEOUT: led.setSleepTimeout(static_cast<uint32_t>(value) * 1000); break;
    case VT_HOLD: _kbd->setHoldDurationThreshold(value); _kbd->saveKeymaps(); break;
    case VT_FLASH_FADE: {
        const LedGlobalSettings s = led.captureSettings();
        led.setLayerFlash(s.layerFlashEnabled != 0,
                          CRGB(s.nextLayerColorR, s.nextLayerColorG, s.nextLayerColorB),
                          CRGB(s.prevLayerColorR, s.prevLayerColorG, s.prevLayerColorB),
                          value);
        break;
    }
    case VT_BACKLIGHT: {
        const LedGlobalSettings s = led.captureSettings();
        led.setBacklight(static_cast<uint8_t>(value), CRGB(s.backlightR, s.backlightG, s.backlightB));
        break;
    }
    case VT_LAYER_BRIGHT: {
        const uint8_t layer = static_cast<uint8_t>(_stack[_depth - 1].param);
        LayerLedSettings s = _kbd->layerLed(layer);
        s.brightness = static_cast<uint8_t>(value);
        _kbd->setLayerLed(layer, s);
        _kbd->saveKeymaps();
        break;
    }
    case VT_EFFECT: led.setEffect(static_cast<LedEffect>(value > LED_CUSTOM ? static_cast<uint16_t>(LED_CUSTOM) : value)); break;
    case VT_LAYER_EFFECT: {
        const uint8_t layer = static_cast<uint8_t>(_stack[_depth - 1].param);
        LayerLedSettings s = _kbd->layerLed(layer);
        s.effect = value >= 5 ? LAYER_LED_FOLLOW_GLOBAL : static_cast<uint8_t>(value);
        _kbd->setLayerLed(layer, s);
        _kbd->saveKeymaps();
        break;
    }
    case VT_KEYPRESS_ANIM: led.setKeypressAnimation(static_cast<KeypressAnimation>(value > KEYPRESS_LAST ? static_cast<uint16_t>(KEYPRESS_LAST) : value)); break;
    case VT_SLEEP_ANIM: led.setSleepAnimation(static_cast<SleepAnimation>(value > SLEEP_RAINBOW ? static_cast<uint16_t>(SLEEP_RAINBOW) : value)); break;
    case VT_MIX: led.setMixMode(static_cast<LedMixMode>(value > MIX_MODE_LAST ? static_cast<uint16_t>(MIX_MODE_LAST) : value)); break;
    case VT_USB_MODE: g.usbMode = value ? USB_MODE_CFG : USB_MODE_HID; _kbd->noteGlobalsChanged(); break;
    case VT_BT_MODE: g.btMode = value ? BT_MODE_COM : BT_MODE_HID; _kbd->noteGlobalsChanged(); _kbd->applyGlobalSettings(); break;
    case VT_TXPOWER: g.btTxPower = value > 7 ? 7 : static_cast<uint8_t>(value); _kbd->noteGlobalsChanged(); _kbd->applyGlobalSettings(); break;
    case VT_ROLLOVER: g.rollover = value ? ROLLOVER_NKRO : ROLLOVER_6KRO; _kbd->noteGlobalsChanged(); _kbd->applyGlobalSettings(); break;
    case VT_OLED_SLEEP: g.oledSleepTimeoutMs = static_cast<uint32_t>(value) * 1000; _kbd->noteGlobalsChanged(); break;
    case VT_BOOT_TIME: g.bootMenuTimeMs = value < 1000 ? 1000 : value; _kbd->noteGlobalsChanged(); break;
    case VT_NAV_BRIGHT: g.menuNavBrightness = value; _kbd->noteGlobalsChanged(); break;
    case VT_OLED_BRIGHT:
        if (!_kbd->setOledBrightness(static_cast<uint8_t>(value))) toast("SAVE FAILED");
        break;
    case VT_MENU_HOLD_ENABLE:
        if (!_kbd->setMenuHoldEnabled(value != 0)) toast("SAVE FAILED");
        break;
    case VT_MK_ID: g.multikeyId = value > 5 ? 5 : static_cast<uint8_t>(value); _kbd->noteGlobalsChanged(); _kbd->applyGlobalSettings(); break;
    case VT_MK_ENABLE: g.multikeyEnabled = value ? 1 : 0; _kbd->noteGlobalsChanged(); _kbd->applyGlobalSettings(); break;
    case VT_MK_SLAVE_SAVE: g.saveSlaveChanges = value ? 1 : 0; _kbd->noteGlobalsChanged(); break;
    case VT_BOOT_MENU_ENABLE: g.bootMenuEnabled = value ? 1 : 0; _kbd->noteGlobalsChanged(); break;
    case VT_KP_COLOR_MODE: case VT_KP_HUE_STEP: {
        KeypressColorSettings kp = led.keypressColor();
        if (_valueTarget == VT_KP_COLOR_MODE) kp.mode = value > KP_COLOR_LAST ? static_cast<uint8_t>(KP_COLOR_LAST) : static_cast<uint8_t>(value);
        else kp.hueStep = static_cast<uint8_t>(value);
        _kbd->setKeypressColor(kp);
        break;
    }
    case VT_UI_SEL_MIN: ui.selSweepMin = static_cast<uint8_t>(value); _kbd->saveUi(); break;
    case VT_UI_SEL_MAX: ui.selSweepMax = static_cast<uint8_t>(value); _kbd->saveUi(); break;
    case VT_UI_SEL_MS: ui.selSweepMs = value; _kbd->saveUi(); break;
    case VT_UI_NAV_BRIGHT: ui.navPulseBright = static_cast<uint8_t>(value); _kbd->saveUi(); break;
    case VT_UI_NAV_HUE: ui.navPulseHue = static_cast<uint8_t>(value); _kbd->saveUi(); break;
    case VT_UI_NAV_MS: ui.navPulseMs = value; _kbd->saveUi(); break;
    case VT_UI_NAV_EVERY: ui.navPulseEveryMs = value; _kbd->saveUi(); break;
    default: break;
    }
}

/*
 * Colour picker
 *
 * The keyboard shows a palette: colour i on physical key i+1 (picture order).
 *   key click      select that colour (click it again: drop the blend)
 *   UP / DOWN      previous / next colour      hold: previous / next palette
 *   LEFT / RIGHT   tap: cancel / palette type  hold: blend toward the left /
 *                                              right neighbour colour
 *   ENTER          tap or hold: pick the colour and leave
 * The selected key sweeps darker-brighter; the nav keys pulse every 2 s and
 * jump to a free corner when the selected colour sits under them.
 */

uint8_t MenuApp::pickerPaletteCount(uint8_t type) const {
    switch (type) {
    case PICK_FIXED: return SWATCH_PALETTES;
    case PICK_GRADIENT: return NUM_PALETTES;
    default: return 4;
    }
}

uint8_t MenuApp::pickerColorCount() const {
    if (_pkType == PICK_FIXED) {
        const uint8_t count = _kbd->swatches().palette[_pkPalette].count;
        return count > SWATCH_COLORS ? SWATCH_COLORS : count;
    }
    if (_pkType == PICK_GRADIENT && _kbd->palettes()[_pkPalette].count == 0) return 0;
    return Config::NUM_KEYS;
}

CRGB MenuApp::pickerColor(uint8_t pos) const {
    if (pos >= pickerColorCount()) return CRGB::Black;
    switch (_pkType) {
    case PICK_FIXED: {
        const uint8_t *c = _kbd->swatches().palette[_pkPalette].color[pos];
        return CRGB(c[0], c[1], c[2]);
    }
    case PICK_GRADIENT:
        return paletteColor(_kbd->palettes()[_pkPalette], static_cast<uint8_t>(pos * 255 / (Config::NUM_KEYS - 1)));
    default: {
        const uint8_t hue = static_cast<uint8_t>(pos * 256 / Config::NUM_KEYS);
        switch (_pkPalette) {
        case 0: return CHSV(hue, 255, 255);
        case 1: return CHSV(hue, 130, 255);
        case 2: return CHSV(hue, 255, 110);
        default: {
            const uint8_t g = static_cast<uint8_t>(255 - pos * 7);
            return CRGB(g, g, g);
        }
        }
    }
    }
}

const char *MenuApp::pickerPaletteName() const {
    static char name[SWATCH_NAME_LENGTH + 1];
    switch (_pkType) {
    case PICK_FIXED:
        memcpy(name, _kbd->swatches().palette[_pkPalette].name, SWATCH_NAME_LENGTH);
        name[SWATCH_NAME_LENGTH] = '\0';
        return name[0] ? name : "UNNAMED";
    case PICK_GRADIENT:
        return paletteName(_pkPalette);
    default: {
        static const char *names[4] = { "HUES", "SOFT HUES", "DARK HUES", "GREYS" };
        return names[_pkPalette & 3];
    }
    }
}

void MenuApp::pickerUpdateColor() {
    const uint8_t count = pickerColorCount();
    if (count == 0) {
        _pkColor = CRGB::Black;
        return;
    }
    if (_pkSel >= count) _pkSel = count - 1;
    const CRGB base = pickerColor(_pkSel);
    if (_pkMorph == 0) {
        _pkColor = base;
        return;
    }
    /* Blend toward the previous (left) or next (right) palette colour. */
    const int16_t neighbour = _pkMorph < 0 ? _pkSel - 1 : _pkSel + 1;
    if (neighbour < 0 || neighbour >= count) {
        _pkColor = base;
        return;
    }
    const uint16_t amount = static_cast<uint16_t>(abs(_pkMorph)) * 255 / 1000;
    _pkColor = blend(base, pickerColor(static_cast<uint8_t>(neighbour)), static_cast<fract8>(amount));
}

void MenuApp::pickerSelect(uint8_t pos) {
    const uint8_t count = pickerColorCount();
    if (count == 0 || pos >= count) return;
    if (pos != _pkSel) _pkSel = pos;
    _pkMorph = 0; // a click always returns to the plain palette colour
    pickerUpdateColor();
    relocateNavForPicker();
}

void MenuApp::relocateNavForPicker() {
    const uint8_t selKey = posToKey(_pkSel);
    if (!isNavKey(selKey)) return; // nothing covered: leave the cluster alone

    /*
     * Shift the whole nav cluster (its shape as configured) so it neither
     * leaves the keyboard nor covers the selected key; prefer the spot
     * farthest from the selected key (usually a corner), then the smallest
     * shift.
     */
    const uint8_t *home = _kbd->globals().oledNavKeys;
    const int8_t sc = static_cast<int8_t>(keyPicCol(selKey));
    const int8_t sr = static_cast<int8_t>(keyPicRow(selKey));
    int16_t bestScore = -1;
    int8_t bestDx = 0, bestDy = 0;
    for (int8_t dx = -(PIC_W - 1); dx < PIC_W; ++dx) {
        for (int8_t dy = -(PIC_H - 1); dy < PIC_H; ++dy) {
            bool ok = true;
            for (uint8_t n = 0; n < 5 && ok; ++n) {
                const int8_t c = static_cast<int8_t>(keyPicCol(home[n])) + dx;
                const int8_t r = static_cast<int8_t>(keyPicRow(home[n])) + dy;
                if (c < 0 || c >= PIC_W || r < 0 || r >= PIC_H || (c == sc && r == sr)) ok = false;
            }
            if (!ok) continue;
            const int8_t ec = static_cast<int8_t>(keyPicCol(home[4])) + dx;
            const int8_t er = static_cast<int8_t>(keyPicRow(home[4])) + dy;
            const int16_t score = static_cast<int16_t>((abs(ec - sc) + abs(er - sr)) * 16 - (abs(dx) + abs(dy)));
            if (score > bestScore) {
                bestScore = score;
                bestDx = dx;
                bestDy = dy;
            }
        }
    }
    if (bestScore < 0) return;
    for (uint8_t n = 0; n < 5; ++n) {
        _nav[n] = picToKey(static_cast<uint8_t>(keyPicCol(home[n]) + bestDx),
                           static_cast<uint8_t>(keyPicRow(home[n]) + bestDy));
    }
    _navRelocated = bestDx != 0 || bestDy != 0;
}

void MenuApp::startColorPicker(uint8_t target, int16_t param, int16_t param2, CRGB initial) {
    _colorTarget = target;
    _colorParam = param;
    _colorParam2 = param2;
    /* Start on the fixed-palette colour closest to the current one. */
    _pkType = PICK_FIXED;
    _pkPalette = 0;
    _pkSel = 0;
    uint16_t best = 0xFFFF;
    for (uint8_t p = 0; p < SWATCH_PALETTES; ++p) {
        const SwatchPalette &pal = _kbd->swatches().palette[p];
        for (uint8_t i = 0; i < pal.count && i < SWATCH_COLORS; ++i) {
            const uint16_t dist = abs(pal.color[i][0] - initial.r) + abs(pal.color[i][1] - initial.g) +
                                  abs(pal.color[i][2] - initial.b);
            if (dist < best) {
                best = dist;
                _pkPalette = p;
                _pkSel = i;
            }
        }
    }
    _pkMorph = 0;
    _pkMorphShownMs = 0;
    _pkLastMs = millis();
    _navRelocated = false;
    syncNavKeys();
    pickerUpdateColor();
    relocateNavForPicker();
    _stateEnteredMs = millis();
    _state = STATE_COLOR_PICKER;
}

void MenuApp::endColorPicker(bool apply) {
    if (apply) applyColor(_pkColor);
    toast(apply ? "COLOUR SET" : "CANCELLED");
    _navRelocated = false; // nav cluster returns to its home position
    syncNavKeys();
    _state = STATE_SCREEN;
}

void MenuApp::handleColorPicker(const MenuInput &in, uint32_t nowMs) {
    const uint32_t dt = nowMs - _pkLastMs;
    _pkLastMs = nowMs;
    const uint8_t count = pickerColorCount();

    if (in.tapLeft) {
        endColorPicker(false);
        return;
    }
    if (in.tapEnter || in.longEnter) {
        endColorPicker(true);
        return;
    }
    if (in.pressedBody) {
        const uint8_t pos = keyToPos(in.bodyIndex);
        if (pos < count) pickerSelect(pos);
    }
    if (count > 0) {
        if (in.tapUp) pickerSelect(_pkSel > 0 ? _pkSel - 1 : count - 1);
        if (in.tapDown) pickerSelect(_pkSel + 1 < count ? _pkSel + 1 : 0);
    }

    /* Held up/down: step through the palettes of the current type. */
    int8_t paletteStep = 0;
    if (in.longUp || in.longDown) {
        paletteStep = in.longUp ? -1 : 1;
        _pkPaletteStepMs = nowMs;
    } else if ((in.upHeld || in.downHeld) && nowMs - _pkPaletteStepMs >= PALETTE_STEP_MS) {
        paletteStep = in.upHeld ? -1 : 1;
        _pkPaletteStepMs = nowMs;
    }
    if (paletteStep != 0) {
        const uint8_t n = pickerPaletteCount(_pkType);
        _pkPalette = static_cast<uint8_t>((_pkPalette + n + paletteStep) % n);
        _pkMorph = 0;
        pickerUpdateColor();
        relocateNavForPicker();
    }

    /* Tap right: next palette type (option). */
    if (in.tapRight) {
        _pkType = static_cast<uint8_t>((_pkType + 1) % PICK_TYPES);
        if (_pkPalette >= pickerPaletteCount(_pkType)) _pkPalette = 0;
        _pkMorph = 0;
        pickerUpdateColor();
        relocateNavForPicker();
    }

    /* Held left/right: blend toward the neighbour colour; the amount stays. */
    if (in.leftHeld != in.rightHeld && count > 0) {
        const int32_t delta = static_cast<int32_t>(dt) * 1000 / static_cast<int32_t>(MORPH_FULL_MS);
        int32_t morph = _pkMorph + (in.rightHeld ? delta : -delta);
        if (morph > 1000) morph = 1000;
        if (morph < -1000) morph = -1000;
        _pkMorph = static_cast<int16_t>(morph);
        _pkMorphShownMs = nowMs;
        pickerUpdateColor();
    }
}

void MenuApp::renderPickerLeds(uint32_t nowMs) {
    LedController &led = _kbd->led();
    const uint8_t count = pickerColorCount();
    for (uint8_t pos = 0; pos < Config::NUM_KEYS; ++pos) {
        led.setOverlayColor(posToKey(pos), pos < count ? pickerColor(pos) : CRGB::Black);
    }
    if (count == 0) return;
    /* Selected key: its (possibly blended) colour sweeping darker-brighter. */
    const UiSettings &ui = _kbd->ui();
    const uint32_t period = ui.selSweepMs < 100 ? 100 : ui.selSweepMs;
    const uint32_t t = nowMs % period;
    const uint32_t tri = t < period / 2 ? t * 510 / period : (period - t) * 510 / period; // 0..255
    const uint8_t lo = ui.selSweepMin;
    const uint8_t hi = ui.selSweepMax < lo ? lo : ui.selSweepMax;
    CRGB c = _pkColor;
    c.nscale8_video(static_cast<uint8_t>(lo + (hi - lo) * tri / 255));
    led.setOverlayColor(posToKey(_pkSel), c);
}

void MenuApp::drawColorPicker(Ssd1306 &d, int16_t xOff, uint32_t nowMs) {
    static const char *types[PICK_TYPES] = { "FIXED", "GRADIENT", "HUES" };
    char line[28];
    snprintf(line, sizeof(line), "%s %u/%u %s", types[_pkType], _pkPalette + 1,
             pickerPaletteCount(_pkType), pickerPaletteName());
    d.drawText(xOff + 1, 0, line, true);
    d.hline(xOff, 8, Config::OLED_WIDTH, true);

    /* Mini map of the keyboard: filled = selected, dot = nav key, box = colour. */
    const uint8_t count = pickerColorCount();
    for (uint8_t pos = 0; pos < Config::NUM_KEYS; ++pos) {
        const int16_t x = xOff + 1 + (pos % PIC_W) * 8;
        const int16_t y = 11 + (pos / PIC_W) * 8;
        const uint8_t key = posToKey(pos);
        if (pos == _pkSel && count > 0) d.fillRect(x, y, 7, 7, true);
        else if (pos < count) d.rect(x, y, 7, 7, true);
        if (isNavKey(key)) d.fillRect(x + 2, y + 2, 3, 3, pos != _pkSel);
    }

    const int16_t px = xOff + 62;
    if (count == 0) {
        d.drawText(px, 14, "EMPTY", true);
        d.drawText(px, 24, "PALETTE", true);
    } else if (_pkMorphShownMs != 0 && nowMs - _pkMorphShownMs < MORPH_SHOW_MS) {
        /* Blend amount, shown while it changes and a little after. */
        snprintf(line, sizeof(line), "BLEND %u%%", static_cast<unsigned>(abs(_pkMorph) / 10));
        d.drawText(px, 12, line, true);
        d.drawText(px, 21, _pkMorph < 0 ? GLYPH_LEFT " PREV" : _pkMorph > 0 ? GLYPH_RIGHT " NEXT" : "NONE", true);
        /* -100 % .. +100 % bar with a centre mark. */
        d.rect(px, 31, 64, 7, true);
        d.fillRect(px + 31, 30, 1, 9, true);
        const int16_t w = static_cast<int16_t>(abs(_pkMorph) * 30 / 1000);
        if (_pkMorph < 0) d.fillRect(px + 31 - w, 32, w, 5, true);
        else d.fillRect(px + 32, 32, w, 5, true);
    } else {
        snprintf(line, sizeof(line), "#%02X%02X%02X", _pkColor.r, _pkColor.g, _pkColor.b);
        d.drawText(px, 11, line, true);
        const uint8_t rgb[3] = { _pkColor.r, _pkColor.g, _pkColor.b };
        static const char *names[3] = { "R", "G", "B" };
        for (uint8_t c = 0; c < 3; ++c) {
            const int16_t y = 20 + c * 7;
            d.drawText(px, y, names[c], true);
            d.rect(px + 6, y, 58, 6, true);
            d.fillRect(px + 7, y + 1, rgb[c] * 56 / 255, 4, true);
        }
    }
    snprintf(line, sizeof(line), "KEY #%u%s", static_cast<unsigned>(_pkSel + 1),
             _pkMorph != 0 ? " BLENDED" : "");
    d.drawText(px, 44, line, true);

    if (((nowMs - _stateEnteredMs) / HINT_SWAP_MS) & 1) {
        drawHintBar(d, xOff, "HOLD:" GLYPH_UPDOWN "PALETTE " GLYPH_LEFTRIGHT "BLEND " GLYPH_ENTER "OK");
    } else {
        drawHintBar(d, xOff, GLYPH_LEFT "BACK " GLYPH_RIGHT "TYPE " GLYPH_UPDOWN "COLOUR " GLYPH_ENTER "PICK");
    }
}

void MenuApp::applyColor(CRGB color) {
    LedController &led = _kbd->led();
    switch (_colorTarget) {
    case CT_BACKLIGHT: {
        const LedGlobalSettings s = led.captureSettings();
        led.setBacklight(s.backlightBrightness, color);
        break;
    }
    case CT_FLASH_NEXT: {
        const LedGlobalSettings s = led.captureSettings();
        led.setLayerFlash(s.layerFlashEnabled != 0, color,
                          CRGB(s.prevLayerColorR, s.prevLayerColorG, s.prevLayerColorB),
                          s.layerFlashFadeMs);
        break;
    }
    case CT_FLASH_PREV: {
        const LedGlobalSettings s = led.captureSettings();
        led.setLayerFlash(s.layerFlashEnabled != 0,
                          CRGB(s.nextLayerColorR, s.nextLayerColorG, s.nextLayerColorB),
                          color, s.layerFlashFadeMs);
        break;
    }
    case CT_LAYER_COLOR: {
        LayerLedSettings s = _kbd->layerLed(static_cast<uint8_t>(_colorParam));
        s.colorR = color.r; s.colorG = color.g; s.colorB = color.b;
        _kbd->setLayerLed(static_cast<uint8_t>(_colorParam), s);
        _kbd->saveKeymaps();
        break;
    }
    case CT_PERKEY:
        led.setKeyColor(static_cast<uint8_t>(_colorParam), color);
        break;
    case CT_KEYPRESS: {
        KeypressColorSettings kp = led.keypressColor();
        kp.mode = KP_COLOR_FIXED; // picking a colour selects it
        kp.r = color.r; kp.g = color.g; kp.b = color.b;
        _kbd->setKeypressColor(kp);
        break;
    }
    case CT_PALETTE_STOP: {
        Palette &pal = _kbd->palettes()[_colorParam];
        const uint8_t stop = static_cast<uint8_t>(_colorParam2);
        if (stop < PALETTE_MAX_STOPS) {
            pal.color[stop][0] = color.r;
            pal.color[stop][1] = color.g;
            pal.color[stop][2] = color.b;
            _kbd->savePalettes();
        }
        break;
    }
    default:
        break;
    }
}

/* List screens */

void MenuApp::buildList(Screen &screen, MenuList &list) {
    char line[24];
    switch (screen.id) {
    case SCR_MAIN:
        list.begin("MULTIKEY");
        list.addItem("KEY CFG", SCR_KB_MENU, ITEM_SUB);
        list.addItem("LED CFG", SCR_LED_MENU, ITEM_SUB);
        list.addItem("HID & CONNECT", SCR_HID_MENU, ITEM_SUB);
        list.addItem("GAMES", SCR_GAMES, ITEM_SUB);
        list.addItem("SCREEN", SCR_OLED_MENU, ITEM_SUB);
        list.addItem("EXIT MENU", -1, ITEM_ACTION);
        break;
    case SCR_KB_MENU:
        list.begin("KEY CFG");
        list.addItem("LAYERS", SCR_LAYERS, ITEM_SUB);
        list.addItem("EDIT KEYS", SCR_KEYGRID, ITEM_SUB);
        snprintf(line, sizeof(line), "HOLD %ums", _kbd->holdDurationThreshold());
        list.addItem(line, 100, ITEM_EDIT);
        list.addItem(_kbd->globals().hidLang == HID_LABEL_RU ? "LABELS: RU" : "LABELS: EN", 101, ITEM_EDIT);
        list.addItem("PRESETS", SCR_PRESETS, ITEM_SUB);
        break;
    case SCR_LAYERS:
        list.begin("LAYERS");
        for (uint8_t layer = 0; layer < _kbd->layerCount(); ++layer) {
            snprintf(line, sizeof(line), "%u %s%s", layer + 1, _kbd->layerName(layer),
                     _kbd->baseLayer() == layer ? " *" : "");
            list.addItem(line, layer, ITEM_SUB);
        }
        list.addItem("+ ADD LAYER", 100, ITEM_ACTION);
        list.addItem("- REMOVE LAST", 101, ITEM_ACTION);
        break;
    case SCR_LAYER_OPTS:
        list.begin(_kbd->layerName(static_cast<uint8_t>(screen.param)));
        list.addItem("SELECT AS BASE", 0, ITEM_ACTION);
        list.addItem("EDIT KEYS", 1, ITEM_SUB);
        list.addItem("RENAME (NEXT NAME)", 2, ITEM_ACTION);
        break;
    case SCR_KEY_ACTION: {
        const KeyAction action = _kbd->keyAction(static_cast<uint8_t>(screen.param2), static_cast<uint8_t>(screen.param));
        char label[8];
        keyLabel(action, label, 6);
        snprintf(g_title, sizeof(g_title), "KEY #%u = %s", keyToPos(static_cast<uint8_t>(screen.param)) + 1,
                 label[0] ? label : "NONE");
        list.begin(g_title);
        list.addItem("HID KEY", 0, ITEM_SUB);
        list.addItem("LAYER KEY", 1, ITEM_SUB);
        list.addItem("TRANSPARENT", 2, ITEM_ACTION);
        list.addItem("NONE (DISABLE)", 3, ITEM_ACTION);
        list.addItem("EXIT KEY EDITOR", 4, ITEM_ACTION);
        break;
    }
    case SCR_KEY_MODS: {
        static const char *names[8] = { "LCTRL", "LSHIFT", "LALT", "LGUI", "RCTRL", "RSHIFT", "RALT", "RGUI" };
        snprintf(g_title, sizeof(g_title), "KEY #%u: %s +MODS", keyToPos(_editKey) + 1,
                 hidKeyName(_editUsage, _kbd->globals().hidLang));
        list.begin(g_title);
        list.addItem("SAVE KEY", 100, ITEM_ACTION);
        for (uint8_t i = 0; i < 8; ++i) {
            snprintf(line, sizeof(line), "[%c] %s", (_editMods & (1U << i)) ? 'x' : ' ', names[i]);
            list.addItem(line, i, ITEM_EDIT);
        }
        break;
    }
    case SCR_KEY_LAYER_TARGET:
        list.begin("TARGET LAYER");
        for (uint8_t layer = 0; layer < _kbd->layerCount(); ++layer) {
            snprintf(line, sizeof(line), "%u %s", layer + 1, _kbd->layerName(layer));
            list.addItem(line, layer, ITEM_SUB);
        }
        break;
    case SCR_KEY_LAYER_MODE:
        snprintf(g_title, sizeof(g_title), "LAYER %u: MODE", _editTargetLayer + 1);
        list.begin(g_title);
        list.addItem("HOLD (MOMENTARY)", LAYER_MOMENTARY, ITEM_ACTION);
        list.addItem("SWITCH (BASE)", LAYER_SWITCH, ITEM_ACTION);
        list.addItem("TOGGLE (MODAL)", LAYER_MODAL, ITEM_ACTION);
        break;
    case SCR_PRESETS:
        list.begin("PRESETS");
        for (uint8_t slot = 0; slot < MULTIKEY_SLOT_COUNT; ++slot) {
            snprintf(line, sizeof(line), "SLOT %u %s", slot + 1, _kbd->presetExists(slot) ? "SET" : "EMPTY");
            list.addItem(line, slot, ITEM_SUB);
        }
        break;
    case SCR_PRESET_OPTS:
        snprintf(g_title, sizeof(g_title), "SLOT %u", screen.param + 1);
        list.begin(g_title);
        list.addItem("SAVE CONFIG", 0, ITEM_ACTION);
        list.addItem("LOAD CONFIG", 1, ITEM_ACTION);
        break;
    case SCR_LED_MENU:
        list.begin("LED CFG");
        list.addItem("GENERAL", SCR_LED_GENERAL, ITEM_SUB);
        list.addItem("PER-LAYER", SCR_LED_LAYER_SEL, ITEM_SUB);
        list.addItem("PER-KEY", SCR_LED_PERKEY, ITEM_SUB);
        list.addItem("LAYER CHANGE", SCR_LED_FLASH, ITEM_SUB);
        list.addItem("KEYPRESS FX", SCR_LED_KEYPRESS, ITEM_SUB);
        list.addItem("GRADIENT PALETTES", SCR_PALETTES, ITEM_SUB);
        break;
    case SCR_LED_GENERAL: {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        list.begin("LED GENERAL");
        snprintf(line, sizeof(line), "ENABLED %s", s.enabled ? "ON" : "OFF");
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "BRIGHTNESS %u", s.brightness);
        list.addItem(line, 1);
        snprintf(line, sizeof(line), "EFFECT %s", effectName(s.effect));
        list.addItem(line, 2);
        snprintf(line, sizeof(line), "FX SPEED %u", s.effectSpeed);
        list.addItem(line, 3);
        snprintf(line, sizeof(line), "BACKLIGHT MIN %u", s.backlightBrightness);
        list.addItem(line, 4);
        snprintf(line, sizeof(line), "BACKLIGHT #%02X%02X%02X", s.backlightR, s.backlightG, s.backlightB);
        list.addItem(line, 5);
        snprintf(line, sizeof(line), "SLEEP %s", sleepName(s.sleepAnimation));
        list.addItem(line, 6);
        snprintf(line, sizeof(line), "SLEEP TIMEOUT %lus", static_cast<unsigned long>(s.sleepTimeoutMs / 1000));
        list.addItem(line, 7);
        snprintf(line, sizeof(line), "MIX %s", mixName(s.mixMode));
        list.addItem(line, 8);
        snprintf(line, sizeof(line), "FX RATE %u FPS", _kbd->led().outputRate());
        list.addItem(line, 9);
        const LedOutputSettings o = _kbd->led().outputSettings();
        snprintf(line, sizeof(line), "DITHER %s", o.dither ? "ON" : "OFF");
        list.addItem(line, 10);
        if (o.ditherBits) snprintf(line, sizeof(line), "DITHER BITS %u", o.ditherBits);
        else snprintf(line, sizeof(line), "DITHER BITS AUTO");
        list.addItem(line, 11);
        snprintf(line, sizeof(line), "DITHER MIN LVL %u", o.ditherMin);
        list.addItem(line, 12);
        snprintf(line, sizeof(line), "LED CLOCK %s", o.clock == LED_CLOCK_MAX ? "MAX" : "400HZ");
        list.addItem(line, 13);
        snprintf(line, sizeof(line), "LED JITTER %s", o.jitter ? "ON" : "OFF");
        list.addItem(line, 14);
        break;
    }
    case SCR_LED_LAYER_SEL:
        list.begin("LAYER LED");
        for (uint8_t layer = 0; layer < _kbd->layerCount(); ++layer) {
            snprintf(line, sizeof(line), "%u %s", layer + 1, _kbd->layerName(layer));
            list.addItem(line, layer, ITEM_SUB);
        }
        break;
    case SCR_LED_LAYER: {
        const LayerLedSettings s = _kbd->layerLed(static_cast<uint8_t>(screen.param));
        list.begin(_kbd->layerName(static_cast<uint8_t>(screen.param)));
        snprintf(line, sizeof(line), "BRIGHTNESS %u", s.brightness);
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "EFFECT %s", s.effect == LAYER_LED_FOLLOW_GLOBAL ? "FOLLOW" : effectName(s.effect));
        list.addItem(line, 1);
        const bool follow = (s.colorR | s.colorG | s.colorB) == 0;
        if (follow) snprintf(line, sizeof(line), "COLOUR FOLLOW");
        else snprintf(line, sizeof(line), "COLOUR #%02X%02X%02X", s.colorR, s.colorG, s.colorB);
        list.addItem(line, 2);
        if (!follow) list.addItem("USE GLOBAL COLOUR", 3, ITEM_ACTION);
        break;
    }
    case SCR_LED_FLASH: {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        list.begin("LAYER CHANGE");
        snprintf(line, sizeof(line), "ENABLED %s", s.layerFlashEnabled ? "ON" : "OFF");
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "NEXT #%02X%02X%02X", s.nextLayerColorR, s.nextLayerColorG, s.nextLayerColorB);
        list.addItem(line, 1);
        snprintf(line, sizeof(line), "PREV #%02X%02X%02X", s.prevLayerColorR, s.prevLayerColorG, s.prevLayerColorB);
        list.addItem(line, 2);
        snprintf(line, sizeof(line), "FADE %ums", s.layerFlashFadeMs);
        list.addItem(line, 3);
        break;
    }
    case SCR_LED_KEYPRESS: {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        list.begin("KEYPRESS FX");
        snprintf(line, sizeof(line), "ANIM %s", keypressName(s.keypressAnimation));
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "SPEED %u", s.keypressSpeed);
        list.addItem(line, 1);
        const KeypressColorSettings &kp = _kbd->led().keypressColor();
        snprintf(line, sizeof(line), "COLOUR %s", kpColorName(kp.mode));
        list.addItem(line, 2);
        snprintf(line, sizeof(line), "FIXED #%02X%02X%02X", kp.r, kp.g, kp.b);
        list.addItem(line, 3);
        snprintf(line, sizeof(line), "CYCLE STEP %u", kp.hueStep);
        list.addItem(line, 4);
        break;
    }
    case SCR_PALETTES:
        list.begin("GRADIENT PALETTES");
        for (uint8_t i = 0; i < NUM_PALETTES; ++i) {
            const Palette &p = _kbd->palettes()[i];
            if (p.count == 0) snprintf(line, sizeof(line), "%u EMPTY", i + 1);
            else snprintf(line, sizeof(line), "%u %s", i + 1, paletteName(i));
            list.addItem(line, i, ITEM_SUB);
        }
        break;
    case SCR_PALETTE_EDIT: {
        const Palette &p = _kbd->palettes()[static_cast<uint8_t>(screen.param)];
        list.begin(paletteName(static_cast<uint8_t>(screen.param)));
        for (uint8_t i = 0; i < p.count; ++i) {
            snprintf(line, sizeof(line), "STOP %u #%02X%02X%02X", i + 1, p.color[i][0], p.color[i][1], p.color[i][2]);
            list.addItem(line, i);
        }
        if (p.count < PALETTE_MAX_STOPS) list.addItem("+ ADD STOP", 100, ITEM_ACTION);
        if (p.count > 2) list.addItem("- DEL LAST STOP", 101, ITEM_ACTION);
        break;
    }
    case SCR_HID_MENU: {
        const GlobalSettings &g = _kbd->globals();
        list.begin("HID & CONNECT");
        snprintf(line, sizeof(line), "USB %s", g.usbMode == USB_MODE_HID ? "HID" : "CFG");
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "BT %s", g.btMode == BT_MODE_HID ? "HID" : "COM");
        list.addItem(line, 1);
        snprintf(line, sizeof(line), "BT POWER %u", g.btTxPower);
        list.addItem(line, 2);
        snprintf(line, sizeof(line), "ROLLOVER %s", g.rollover == ROLLOVER_NKRO ? "NKRO" : "6KRO");
        list.addItem(line, 3);
        list.addItem("MULTIKEY", SCR_MULTIKEY, ITEM_SUB);
        break;
    }
    case SCR_MULTIKEY: {
        const GlobalSettings &g = _kbd->globals();
        list.begin("MULTIKEY");
        snprintf(line, sizeof(line), "ENABLED %s", g.multikeyEnabled ? "ON" : "OFF");
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "KEYBOARD ID %u", g.multikeyId);
        list.addItem(line, 1);
        snprintf(line, sizeof(line), "SAVE SLAVE CFG %s", g.saveSlaveChanges ? "ON" : "OFF");
        list.addItem(line, 2);
        list.addItem("PUSH CONFIG NOW", 3, ITEM_ACTION);
        list.addItem("PUSH TO SLOT", 4, ITEM_ACTION);
        break;
    }
    case SCR_OLED_MENU: {
        const GlobalSettings &g = _kbd->globals();
        list.begin("SCREEN");
        snprintf(line, sizeof(line), "SLEEP %lus", static_cast<unsigned long>(g.oledSleepTimeoutMs / 1000));
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "BRIGHTNESS %u", _kbd->oledBrightness());
        list.addItem(line, 1);
        list.addItem("NAV KEYS", 2, ITEM_SUB);
        snprintf(line, sizeof(line), "BOOT MENU %s", g.bootMenuEnabled ? "ON" : "OFF");
        list.addItem(line, 3);
        snprintf(line, sizeof(line), "CORNER HOLD OPEN %s", _kbd->menuHoldEnabled() ? "ON" : "OFF");
        list.addItem(line, 4);
        snprintf(line, sizeof(line), "BOOT TIME %ums", g.bootMenuTimeMs);
        list.addItem(line, 5);
        snprintf(line, sizeof(line), "NAV LED BRIGHT %u", g.menuNavBrightness);
        list.addItem(line, 6);
        list.addItem("PICKER LED FX", 7, ITEM_SUB);
        break;
    }
    case SCR_PICKER_FX: {
        const UiSettings &u = _kbd->ui();
        list.begin("PICKER LED FX");
        snprintf(line, sizeof(line), "SEL SWEEP MIN %u", u.selSweepMin);
        list.addItem(line, 0);
        snprintf(line, sizeof(line), "SEL SWEEP MAX %u", u.selSweepMax);
        list.addItem(line, 1);
        snprintf(line, sizeof(line), "SEL SWEEP %ums", u.selSweepMs);
        list.addItem(line, 2);
        snprintf(line, sizeof(line), "NAV PULSE BRIGHT %u", u.navPulseBright);
        list.addItem(line, 3);
        snprintf(line, sizeof(line), "NAV PULSE HUE %u", u.navPulseHue);
        list.addItem(line, 4);
        snprintf(line, sizeof(line), "NAV PULSE %ums", u.navPulseMs);
        list.addItem(line, 5);
        snprintf(line, sizeof(line), "NAV PULSE EVERY %ums", u.navPulseEveryMs);
        list.addItem(line, 6);
        break;
    }
    case SCR_NAVKEYS: {
        list.begin("NAV KEYS");
        static const char *names[5] = { "UP", "RIGHT", "LEFT", "DOWN", "ENTER" };
        for (uint8_t i = 0; i < 5; ++i) {
            snprintf(line, sizeof(line), "%s = KEY #%u", names[i], keyToPos(_kbd->globals().oledNavKeys[i]) + 1);
            list.addItem(line, i);
        }
        break;
    }
    case SCR_GAMES:
        list.begin("GAMES");
        for (uint8_t i = 0; i < _kbd->games().count(); ++i) list.addItem(_kbd->games().name(i), i, ITEM_ACTION);
        break;
    case SCR_CONFIRM:
        list.begin(_confirmTitle[0] ? _confirmTitle : "SURE?");
        list.addItem("NO", 0, ITEM_ACTION); // safe default
        list.addItem("YES", 1, ITEM_ACTION);
        break;
    default:
        list.begin("?");
        break;
    }
}

void MenuApp::handleScreen(const MenuInput &in, uint32_t nowMs) {
    if (_depth == 0) return;
    Screen &screen = _stack[_depth - 1];

    switch (screen.id) {
    case SCR_KEYGRID:
    case SCR_LED_PERKEY:
        handleKeyGrid(screen, in);
        return;
    case SCR_KEY_CHARS:
        handleCharGrid(screen, in);
        return;
    case SCR_NAVKEYS:
        if (_navBindIndex != 255) {
            /* Waiting for the new key: any key (nav keys included) binds. */
            if (nowMs - _navBindStartedMs > NAV_BIND_TIMEOUT_MS) {
                _navBindIndex = 255;
                return;
            }
            if (nowMs - _navBindStartedMs < 250) return; // ignore the ENTER that started it
            for (uint8_t i = 0; i < Config::NUM_KEYS; ++i) {
                if (!_kbd->justPressed(i)) continue;
                GlobalSettings &g = _kbd->globals();
                /*
                 * Binding a key already used by another direction swaps the
                 * two, so the five nav keys always stay distinct.
                 */
                for (uint8_t n = 0; n < 5; ++n) {
                    if (n != _navBindIndex && g.oledNavKeys[n] == i) g.oledNavKeys[n] = g.oledNavKeys[_navBindIndex];
                }
                g.oledNavKeys[_navBindIndex] = i;
                toast("NAV KEY SET");
                _kbd->noteGlobalsChanged();
                _kbd->saveGlobals();
                _navBindIndex = 255;
                for (uint8_t n = 0; n < 5; ++n) _navDown[n] = false;
                syncNavKeys();
                break;
            }
            return;
        }
        break;
    default:
        break;
    }

    MenuList list;
    buildList(screen, list);
    list.select(screen.selected); // restore the cursor (rebuilt every tick)
    const int8_t result = handleList(screen, in, list);
    if (result == MENU_BACK) {
        if (_depth <= 1) _exited = true; // LEFT on the main menu leaves it
        popScreen();
    }
}

int8_t MenuApp::handleList(Screen &screen, const MenuInput &in, MenuList &list) {
    const int8_t result = list.handleInput(in);
    screen.selected = list.selected();
    if (result == MENU_NONE || result == MENU_BACK) return result;

    const int16_t v = list.value(result);
    switch (screen.id) {
    case SCR_MAIN:
        if (v == -1) {
            _exited = true; // EXIT: only a reboot (or CLI MENU OPEN) reopens it
            popScreen();
            return MENU_NONE;
        }
        pushScreen(static_cast<ScreenId>(v));
        return MENU_NONE;
    case SCR_KB_MENU:
        if (v == SCR_LAYERS) {
            pushScreen(SCR_LAYERS);
        } else if (v == SCR_KEYGRID) {
            _gridCursor = 0;
            pushScreen(SCR_KEYGRID, _kbd->activeLayer(), 0);
        } else if (v == SCR_PRESETS) {
            pushScreen(SCR_PRESETS);
        } else if (v == 100) {
            editValue("HOLD THRESHOLD", _kbd->holdDurationThreshold(), 50, 2000, 50, false, VT_HOLD);
        } else if (v == 101) {
            GlobalSettings &g = _kbd->globals();
            g.hidLang = g.hidLang == HID_LABEL_RU ? HID_LABEL_EN : HID_LABEL_RU;
            _kbd->noteGlobalsChanged();
            _kbd->saveGlobals();
            toast(g.hidLang == HID_LABEL_RU ? "LABELS: RU" : "LABELS: EN");
        }
        return MENU_NONE;
    case SCR_LAYERS:
        if (v == 100) {
            if (_kbd->setLayerCount(_kbd->layerCount() + 1)) {
                _kbd->saveKeymaps();
                toast("LAYER ADDED");
            } else {
                toast("MAX 8 LAYERS");
            }
        } else if (v == 101) {
            if (_kbd->layerCount() <= 1) {
                toast("LAST LAYER STAYS");
            } else {
                char q[22];
                snprintf(q, sizeof(q), "REMOVE LAYER %u?", _kbd->layerCount());
                askConfirm(CONFIRM_REMOVE_LAYER, 0, q);
            }
        } else {
            pushScreen(SCR_LAYER_OPTS, v, 0);
        }
        return MENU_NONE;
    case SCR_LAYER_OPTS:
        if (v == 0) {
            _kbd->setBaseLayer(static_cast<uint8_t>(screen.param));
            _kbd->saveKeymaps();
            toast("BASE LAYER SET");
            popScreen();
        } else if (v == 1) {
            _gridCursor = 0;
            pushScreen(SCR_KEYGRID, screen.param, 0);
        } else if (v == 2) {
            /* Cycle through common names (no text entry on 5 nav keys). */
            static const char *names[] = { "BASE", "NUMBERS", "SYMBOLS", "FN", "MEDIA",
                                           "GAMING", "NAV", "MACRO" };
            const char *current = _kbd->layerName(static_cast<uint8_t>(screen.param));
            uint8_t next = 0;
            for (uint8_t i = 0; i < 8; ++i) {
                if (strcmp(current, names[i]) == 0) { next = static_cast<uint8_t>((i + 1) % 8); break; }
            }
            _kbd->setLayerName(static_cast<uint8_t>(screen.param), names[next]);
            _kbd->saveKeymaps();
            toast("RENAMED");
        }
        return MENU_NONE;
    case SCR_KEY_ACTION:
        _editKey = static_cast<uint8_t>(screen.param);
        _editLayer = static_cast<uint8_t>(screen.param2);
        if (v == 0) {
            /* Open the HID grid on the key's current usage when possible. */
            const KeyAction current = _kbd->keyAction(_editLayer, _editKey);
            _charPage = 0;
            _charCursor = 0;
            if (current.type == ACTION_HID && current.usage != 0) {
                for (uint8_t p = 0; p < CHAR_PAGE_COUNT; ++p) {
                    for (uint8_t i = 0; i < CHAR_PAGES[p].count; ++i) {
                        if (CHAR_PAGES[p].usages[i] == current.usage) { _charPage = p; _charCursor = i; }
                    }
                }
            }
            pushScreen(SCR_KEY_CHARS, _editKey, _editLayer);
        } else if (v == 1) {
            pushScreen(SCR_KEY_LAYER_TARGET, _editKey, _editLayer);
        } else if (v == 2 || v == 3) {
            _kbd->setKeyAction(_editLayer, _editKey, v == 2 ? transparentAction() : hidAction(0, 0));
            _kbd->saveKeymaps(_editLayer);
            toast("KEY SAVED");
            popScreen(); // back to the keymap table
        } else {
            /* EXIT KEY EDITOR: leave the table as well. */
            popToScreen(SCR_KEYGRID);
            if (_depth >= 1) popScreen();
        }
        return MENU_NONE;
    case SCR_KEY_MODS:
        if (v == 100) {
            _kbd->setKeyAction(_editLayer, _editKey, hidAction(_editUsage, _editMods));
            _kbd->saveKeymaps(_editLayer);
            toast("KEY SAVED");
            popToScreen(SCR_KEYGRID);
        } else {
            _editMods ^= static_cast<uint8_t>(1U << v);
        }
        return MENU_NONE;
    case SCR_KEY_LAYER_TARGET:
        _editKey = static_cast<uint8_t>(screen.param);
        _editLayer = static_cast<uint8_t>(screen.param2);
        _editTargetLayer = static_cast<uint8_t>(v);
        pushScreen(SCR_KEY_LAYER_MODE, _editKey, _editLayer);
        return MENU_NONE;
    case SCR_KEY_LAYER_MODE:
        _kbd->setKeyAction(_editLayer, _editKey, layerAction(_editTargetLayer, static_cast<LayerSwitchMode>(v)));
        _kbd->saveKeymaps(_editLayer);
        toast("KEY SAVED");
        popToScreen(SCR_KEYGRID);
        return MENU_NONE;
    case SCR_PRESETS:
        pushScreen(SCR_PRESET_OPTS, v, 0);
        return MENU_NONE;
    case SCR_PRESET_OPTS: {
        char q[22];
        const uint8_t slot = static_cast<uint8_t>(screen.param);
        if (v == 0) {
            if (_kbd->presetExists(slot)) {
                snprintf(q, sizeof(q), "OVERWRITE SLOT %u?", slot + 1);
                askConfirm(CONFIRM_PRESET_SAVE, slot, q);
            } else {
                toast(_kbd->savePresetSlot(slot) ? "PRESET SAVED" : "SAVE FAILED");
                popScreen();
            }
        } else if (!_kbd->presetExists(slot)) {
            toast("SLOT IS EMPTY");
        } else {
            snprintf(q, sizeof(q), "LOAD SLOT %u?", slot + 1);
            askConfirm(CONFIRM_PRESET_LOAD, slot, q);
        }
        return MENU_NONE;
    }
    case SCR_LED_MENU:
        if (v == SCR_LED_PERKEY) _gridCursor = 0;
        pushScreen(static_cast<ScreenId>(v), _kbd->activeLayer(), 0);
        return MENU_NONE;
    case SCR_LED_GENERAL: {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        switch (v) {
        case 0: editValue("LED ENABLED", s.enabled, 0, 1, 1, false, VT_LED_ENABLE); break;
        case 1: editValue("BRIGHTNESS", s.brightness, 0, 255, 1, true, VT_BRIGHTNESS); break;
        case 2: editValue("EFFECT", s.effect, 0, 4, 1, false, VT_EFFECT); break;
        case 3: editValue("FX SPEED", s.effectSpeed, 1, 255, 1, false, VT_FX_SPEED); break;
        case 4: editValue("BACKLIGHT", s.backlightBrightness, 0, 255, 1, true, VT_BACKLIGHT); break;
        case 5: startColorPicker(CT_BACKLIGHT, 0, 0, CRGB(s.backlightR, s.backlightG, s.backlightB)); break;
        case 6: editValue("SLEEP ANIMATION", s.sleepAnimation, 0, 2, 1, false, VT_SLEEP_ANIM); break;
        case 7: editValue("SLEEP TIMEOUT", s.sleepTimeoutMs / 1000, 0, 3600, 5, false, VT_SLEEP_TIMEOUT); break;
        case 8: editValue("MIX MODE", s.mixMode, 0, MIX_MODE_LAST, 1, false, VT_MIX); break;
        case 9: editValue("FX RATE", _kbd->led().outputRate(), 50, 100, 50, false, VT_LED_RATE); break;
        case 10: editValue("DITHER", _kbd->led().outputDither() ? 1 : 0, 0, 1, 1, false, VT_LED_DITHER); break;
        case 11: editValue("DITHER BITS (0=AUTO)", _kbd->led().outputSettings().ditherBits, 0, 4, 1, false, VT_LED_DITHER_BITS); break;
        case 12: editValue("DITHER MIN LEVEL", _kbd->led().outputSettings().ditherMin, 0, 8, 1, false, VT_LED_DITHER_MIN); break;
        case 13: editValue("LED CLOCK", _kbd->led().outputSettings().clock, 0, 1, 1, false, VT_LED_CLOCK); break;
        case 14: editValue("LED JITTER", _kbd->led().outputSettings().jitter, 0, 1, 1, false, VT_LED_JITTER); break;
        }
        return MENU_NONE;
    }
    case SCR_LED_LAYER_SEL:
        pushScreen(SCR_LED_LAYER, v, 0);
        return MENU_NONE;
    case SCR_LED_LAYER: {
        const LayerLedSettings s = _kbd->layerLed(static_cast<uint8_t>(screen.param));
        if (v == 0) {
            editValue("LAYER BRIGHTNESS", s.brightness, 0, 255, 1, true, VT_LAYER_BRIGHT);
        } else if (v == 1) {
            editValue("LAYER EFFECT", s.effect == LAYER_LED_FOLLOW_GLOBAL ? 5 : s.effect, 0, 5, 1, false, VT_LAYER_EFFECT);
        } else if (v == 3) {
            LayerLedSettings follow = s;
            follow.colorR = follow.colorG = follow.colorB = 0;
            _kbd->setLayerLed(static_cast<uint8_t>(screen.param), follow);
            _kbd->saveKeymaps();
            toast("FOLLOWS GLOBAL");
        } else {
            startColorPicker(CT_LAYER_COLOR, screen.param, 0, CRGB(s.colorR, s.colorG, s.colorB));
        }
        return MENU_NONE;
    }
    case SCR_LED_FLASH: {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        if (v == 0) {
            editValue("FLASH ENABLED", s.layerFlashEnabled, 0, 1, 1, false, VT_FLASH_ENABLE);
        } else if (v == 1) {
            startColorPicker(CT_FLASH_NEXT, 0, 0, CRGB(s.nextLayerColorR, s.nextLayerColorG, s.nextLayerColorB));
        } else if (v == 2) {
            startColorPicker(CT_FLASH_PREV, 0, 0, CRGB(s.prevLayerColorR, s.prevLayerColorG, s.prevLayerColorB));
        } else {
            editValue("FLASH FADE", s.layerFlashFadeMs, 100, 5000, 100, false, VT_FLASH_FADE);
        }
        return MENU_NONE;
    }
    case SCR_LED_KEYPRESS: {
        const LedGlobalSettings s = _kbd->led().captureSettings();
        const KeypressColorSettings &kp = _kbd->led().keypressColor();
        if (v == 0) editValue("KEYPRESS ANIM", s.keypressAnimation, 0, KEYPRESS_LAST, 1, false, VT_KEYPRESS_ANIM);
        else if (v == 1) editValue("KEYPRESS SPEED", s.keypressSpeed, 1, 255, 1, false, VT_KEYPRESS_SPEED);
        else if (v == 2) editValue("KEYPRESS COLOUR", kp.mode, 0, KP_COLOR_LAST, 1, false, VT_KP_COLOR_MODE);
        else if (v == 3) startColorPicker(CT_KEYPRESS, 0, 0, CRGB(kp.r, kp.g, kp.b));
        else editValue("CYCLE HUE STEP", kp.hueStep, 1, 255, 1, false, VT_KP_HUE_STEP);
        return MENU_NONE;
    }
    case SCR_PALETTES:
        pushScreen(SCR_PALETTE_EDIT, v, 0);
        return MENU_NONE;
    case SCR_PALETTE_EDIT: {
        Palette &p = _kbd->palettes()[static_cast<uint8_t>(screen.param)];
        if (v == 100) {
            if (p.count < PALETTE_MAX_STOPS) {
                memcpy(p.color[p.count], p.color[p.count - 1], 3);
                ++p.count;
                _kbd->savePalettes();
            }
        } else if (v == 101) {
            if (p.count > 2) {
                --p.count;
                _kbd->savePalettes();
            }
        } else {
            startColorPicker(CT_PALETTE_STOP, screen.param, v, CRGB(p.color[v][0], p.color[v][1], p.color[v][2]));
        }
        return MENU_NONE;
    }
    case SCR_HID_MENU: {
        const GlobalSettings &g = _kbd->globals();
        switch (v) {
        case 0: editValue("USB MODE", g.usbMode, 0, 1, 1, false, VT_USB_MODE); break;
        case 1: editValue("BLUETOOTH MODE", g.btMode, 0, 1, 1, false, VT_BT_MODE); break;
        case 2: editValue("BT POWER 0-7", g.btTxPower, 0, 7, 1, false, VT_TXPOWER); break;
        case 3: editValue("ROLLOVER", g.rollover, 0, 1, 1, false, VT_ROLLOVER); break;
        default: pushScreen(SCR_MULTIKEY); break;
        }
        return MENU_NONE;
    }
    case SCR_MULTIKEY: {
        const GlobalSettings &g = _kbd->globals();
        switch (v) {
        case 0: editValue("MULTIKEY", g.multikeyEnabled, 0, 1, 1, false, VT_MK_ENABLE); break;
        case 1: editValue("KEYBOARD ID 0-5", g.multikeyId, 0, 5, 1, false, VT_MK_ID); break;
        case 2: editValue("SAVE SLAVE CFG", g.saveSlaveChanges, 0, 1, 1, false, VT_MK_SLAVE_SAVE); break;
        case 3: _kbd->link().pushConfig(); toast("CONFIG PUSHED"); break;
        case 4: toast(_kbd->saveMultikeyConfigSlot(0, "MK CFG") ? "SAVED TO SLOT 1" : "SAVE FAILED"); break;
        }
        return MENU_NONE;
    }
    case SCR_OLED_MENU: {
        const GlobalSettings &g = _kbd->globals();
        switch (v) {
        case 0: editValue("SCREEN SLEEP", g.oledSleepTimeoutMs / 1000, 0, 3600, 5, false, VT_OLED_SLEEP); break;
        case 1: editValue("OLED BRIGHTNESS", _kbd->oledBrightness(), 0, 255, 1, true, VT_OLED_BRIGHT); break;
        case 2: pushScreen(SCR_NAVKEYS); break;
        case 3: editValue("BOOT MENU", g.bootMenuEnabled, 0, 1, 1, false, VT_BOOT_MENU_ENABLE); break;
        case 4: editValue("CORNER HOLD OPEN", _kbd->menuHoldEnabled(), 0, 1, 1, false, VT_MENU_HOLD_ENABLE); break;
        case 5: editValue("BOOT MENU TIME", g.bootMenuTimeMs, 1000, 60000, 250, false, VT_BOOT_TIME); break;
        case 6: editValue("NAV LED BRIGHT", g.menuNavBrightness, 0, 255, 1, true, VT_NAV_BRIGHT); break;
        case 7: pushScreen(SCR_PICKER_FX); break;
        }
        return MENU_NONE;
    }
    case SCR_PICKER_FX: {
        const UiSettings &u = _kbd->ui();
        switch (v) {
        case 0: editValue("SEL SWEEP MIN", u.selSweepMin, 0, 255, 1, true, VT_UI_SEL_MIN); break;
        case 1: editValue("SEL SWEEP MAX", u.selSweepMax, 0, 255, 1, true, VT_UI_SEL_MAX); break;
        case 2: editValue("SEL SWEEP PERIOD", u.selSweepMs, 100, 5000, 50, false, VT_UI_SEL_MS); break;
        case 3: editValue("NAV PULSE BRIGHT", u.navPulseBright, 0, 255, 1, false, VT_UI_NAV_BRIGHT); break;
        case 4: editValue("NAV PULSE HUE", u.navPulseHue, 0, 255, 1, false, VT_UI_NAV_HUE); break;
        case 5: editValue("NAV PULSE LENGTH", u.navPulseMs, 0, 2000, 10, false, VT_UI_NAV_MS); break;
        case 6: editValue("NAV PULSE EVERY", u.navPulseEveryMs, 200, 10000, 100, false, VT_UI_NAV_EVERY); break;
        }
        return MENU_NONE;
    }
    case SCR_NAVKEYS:
        _navBindIndex = static_cast<uint8_t>(v);
        _navBindStartedMs = millis();
        return MENU_NONE;
    case SCR_GAMES:
        _kbd->games().start(static_cast<uint8_t>(v), *_kbd);
        _state = STATE_GAME;
        return MENU_NONE;
    case SCR_CONFIRM: {
        const uint8_t action = _confirmAction;
        const uint8_t param = static_cast<uint8_t>(_confirmParam);
        _confirmAction = CONFIRM_NONE;
        if (v == 0) {
            toast("CANCELLED");
            popScreen();
            return MENU_NONE;
        }
        switch (action) {
        case CONFIRM_REMOVE_LAYER:
            if (_kbd->setLayerCount(_kbd->layerCount() - 1)) {
                _kbd->saveKeymaps();
                toast("LAYER REMOVED");
            }
            popScreen();
            break;
        case CONFIRM_PRESET_SAVE:
            toast(_kbd->savePresetSlot(param) ? "PRESET SAVED" : "SAVE FAILED");
            popToScreen(SCR_PRESETS);
            break;
        case CONFIRM_PRESET_LOAD:
            if (_kbd->loadPresetSlot(param)) {
                _kbd->applyGlobalSettings();
                toast("PRESET LOADED");
            } else {
                toast("LOAD FAILED");
            }
            popToScreen(SCR_PRESETS);
            break;
        default:
            popScreen();
            break;
        }
        return MENU_NONE;
    }
    default:
        return MENU_NONE;
    }
}
