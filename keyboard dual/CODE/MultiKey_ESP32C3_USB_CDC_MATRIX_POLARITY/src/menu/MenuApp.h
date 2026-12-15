#pragma once

#include <Arduino.h>
#include <FastLED.h>
#include "../../KeyboardConfig.h"
#include "../../Settings.h"
#include "../../KeyAction.h"
#include "Menu.h"

class MultiKey;
class Ssd1306;
class Game;

/*
 * On-device menu application: boot chooser, configuration menus, key editor,
 * colour picker and the games launcher. While active() is true the keyboard
 * suppresses HID output and routes keys to the UI.
 *
 * Uniform controls:
 *   LEFT  back / leave          RIGHT  open submenu (option while editing)
 *   UP/DN move (hold = faster)  ENTER  edit / run / save
 * The bottom (yellow) band always shows the nav hints for the current screen.
 */
class MenuApp {
public:
    void begin(MultiKey &keyboard);
    void update(uint32_t nowMs);

    bool active() const { return _state != STATE_IDLE; }
    /*
     * Enter the boot chooser / menu tree. After the main menu's EXIT item has
     * been used, open() refuses until reboot; force=true (CLI) overrides.
     */
    void open(bool force = false);
    void close();     // Immediately return to keyboard mode.
    void startGame(uint8_t index); // Start a game directly (also used by CLI).

    enum State : uint8_t {
        STATE_IDLE = 0,
        STATE_BOOT_CHOOSER,
        STATE_SCREEN,
        STATE_TRANSITION,
        STATE_VALUE_EDIT,
        STATE_COLOR_PICKER,
        STATE_GAME,
    };

    enum ScreenId : uint8_t {
        SCR_MAIN = 0,
        SCR_KB_MENU,
        SCR_LAYERS,
        SCR_LAYER_OPTS,
        SCR_RENAME_LAYER,
        SCR_KEYGRID,
        SCR_KEY_ACTION,
        SCR_KEY_CHARS,
        SCR_KEY_MODS,
        SCR_KEY_LAYER_TARGET,
        SCR_KEY_LAYER_MODE,
        SCR_PRESETS,
        SCR_PRESET_OPTS,
        SCR_LED_MENU,
        SCR_LED_GENERAL,
        SCR_LED_LAYER_SEL,
        SCR_LED_LAYER,
        SCR_LED_PERKEY,
        SCR_LED_FLASH,
        SCR_LED_KEYPRESS,
        SCR_PALETTES,
        SCR_PALETTE_EDIT,
        SCR_HID_MENU,
        SCR_MULTIKEY,
        SCR_OLED_MENU,
        SCR_NAVKEYS,
        SCR_GAMES,
        SCR_CONFIRM,
        SCR_PICKER_FX,
    };

    struct Screen {
        ScreenId id;
        int16_t param;
        int16_t param2;
        uint8_t selected = 0; // list cursor, persists while the screen is stacked
    };

private:
    /* --- input / LEDs ------------------------------------------------------- */
    MenuInput readInput(uint32_t nowMs);
    void syncNavKeys();               // effective nav keys = globals (unless relocated)
    bool isNavKey(uint8_t key) const;
    void setNavOverlay(uint32_t nowMs, bool pulse); // drawn last: on top of everything
    void consumeNavKeys();            // held nav keys act again only after release
    void toast(const char *text);     // short feedback in the hint bar
    bool toastActive(uint32_t nowMs) const;
    enum ConfirmAction : uint8_t { CONFIRM_NONE = 0, CONFIRM_REMOVE_LAYER, CONFIRM_PRESET_SAVE, CONFIRM_PRESET_LOAD };
    void askConfirm(uint8_t action, int16_t param, const char *question);

    /* --- screen stack ---------------------------------------------------------- */
    void pushScreen(ScreenId id, int16_t param = 0, int16_t param2 = 0);
    void popScreen();
    void popToScreen(ScreenId id);    // back to the topmost screen with this id
    void drawFrame(Ssd1306 &display, int16_t xOff, uint32_t nowMs);
    void drawScreen(Screen &screen, Ssd1306 &display, int16_t xOff, uint32_t nowMs);
    void drawTransition(Ssd1306 &display, uint32_t nowMs);

    /* --- list screens ---------------------------------------------------------- */
    void handleScreen(const MenuInput &in, uint32_t nowMs);
    void buildList(Screen &screen, MenuList &list);
    int8_t handleList(Screen &screen, const MenuInput &in, MenuList &list);
    void drawListHints(Ssd1306 &display, int16_t xOff, const MenuList &list) const;

    /* --- key editor ------------------------------------------------------------ */
    void drawKeyGrid(Ssd1306 &display, int16_t xOff, const Screen &screen, uint32_t nowMs);
    void handleKeyGrid(Screen &screen, const MenuInput &in);
    void keyLabel(const KeyAction &action, char *out, uint8_t maxChars) const;
    void fillCharGrid();
    void drawCharGrid(Ssd1306 &display, int16_t xOff, uint32_t nowMs);
    void handleCharGrid(Screen &screen, const MenuInput &in);

    /* --- value editor ---------------------------------------------------------- */
    enum ValueTarget : uint8_t {
        VT_NONE = 0, VT_BRIGHTNESS, VT_FX_SPEED, VT_KEYPRESS_SPEED, VT_SLEEP_TIMEOUT,
        VT_HOLD, VT_FLASH_FADE, VT_BACKLIGHT, VT_LAYER_BRIGHT, VT_EFFECT,
        VT_KEYPRESS_ANIM, VT_SLEEP_ANIM, VT_MIX, VT_USB_MODE, VT_BT_MODE, VT_TXPOWER,
        VT_ROLLOVER, VT_OLED_SLEEP, VT_BOOT_TIME, VT_NAV_BRIGHT, VT_MK_ID,
        VT_LAYER_EFFECT, VT_MK_ENABLE, VT_MK_SLAVE_SAVE, VT_BOOT_MENU_ENABLE,
        VT_LED_ENABLE, VT_FLASH_ENABLE, VT_LED_RATE, VT_LED_DITHER,
        VT_LED_DITHER_BITS, VT_LED_DITHER_MIN, VT_LED_CLOCK, VT_LED_JITTER,
        VT_KP_COLOR_MODE, VT_KP_HUE_STEP,
        VT_UI_SEL_MIN, VT_UI_SEL_MAX, VT_UI_SEL_MS, VT_UI_NAV_BRIGHT, VT_UI_NAV_HUE,
        VT_UI_NAV_MS, VT_UI_NAV_EVERY, VT_OLED_BRIGHT, VT_MENU_HOLD_ENABLE,
    };
    void editValue(const char *title, uint16_t current, uint16_t min, uint16_t max,
                   uint16_t step, bool brightness, uint8_t target);
    void applyValue(uint16_t value);
    const char *valueName(uint8_t target, uint16_t value) const;
    void drawValueEdit(Ssd1306 &display, int16_t xOff);
    void handleValueEdit(const MenuInput &in);
    const char *_valueTitle = nullptr;
    uint8_t _valueTarget = VT_NONE;
    uint16_t _valueMin = 0;
    uint16_t _valueMax = 255;
    uint16_t _valueStep = 1;
    uint16_t _valueWorking = 0;
    uint16_t _valueOriginal = 0;        // restored on cancel for live-previewed targets
    uint16_t _valueMultiplier = 1;      // RIGHT option on plain values: x1 / x10 / x100
    bool _valueBrightness = false;      // RIGHT option on brightness: gamma ranges
    uint8_t _valueBrightnessRange = 0;  // 0: direct, 1: 0-50, 2: 50-100, 3: 100-255

    /* --- colour picker --------------------------------------------------------- */
    enum ColorTarget : uint8_t {
        CT_NONE = 0, CT_BACKLIGHT, CT_FLASH_NEXT, CT_FLASH_PREV, CT_LAYER_COLOR,
        CT_PERKEY, CT_PALETTE_STOP, CT_KEYPRESS
    };
    enum PickType : uint8_t { PICK_FIXED = 0, PICK_GRADIENT = 1, PICK_HUE = 2, PICK_TYPES = 3 };
    void startColorPicker(uint8_t target, int16_t param, int16_t param2, CRGB initial);
    void endColorPicker(bool apply);
    void applyColor(CRGB color);
    uint8_t pickerPaletteCount(uint8_t type) const;
    uint8_t pickerColorCount() const;
    CRGB pickerColor(uint8_t pos) const;
    const char *pickerPaletteName() const;
    void pickerSelect(uint8_t pos);
    void pickerUpdateColor();
    void relocateNavForPicker();
    void handleColorPicker(const MenuInput &in, uint32_t nowMs);
    void drawColorPicker(Ssd1306 &display, int16_t xOff, uint32_t nowMs);
    void renderPickerLeds(uint32_t nowMs);
    uint8_t _colorTarget = CT_NONE;
    int16_t _colorParam = 0;
    int16_t _colorParam2 = 0;
    uint8_t _pkType = PICK_FIXED;
    uint8_t _pkPalette = 0;
    uint8_t _pkSel = 0;           // selected colour position (picture order 0..34)
    int16_t _pkMorph = 0;         // -1000..1000: blend toward the left/right neighbour
    uint32_t _pkMorphShownMs = 0; // morph amount stays on screen for a while
    uint32_t _pkLastMs = 0;
    uint32_t _pkPaletteStepMs = 0;
    CRGB _pkColor = CRGB::White;
    bool _navRelocated = false;

    /* --- boot chooser ---------------------------------------------------------- */
    void drawBootChooser(Ssd1306 &display, uint32_t nowMs);
    void handleBootChooser(const MenuInput &in, uint32_t nowMs);

    MultiKey *_kbd = nullptr;
    State _state = STATE_IDLE;
    Screen _stack[10];
    uint8_t _depth = 0;
    uint32_t _stateEnteredMs = 0;
    uint32_t _lastActivityMs = 0;

    /* Transition (icon splash + slide). */
    bool _transitionForward = true;
    uint32_t _transitionStartedMs = 0;
    Screen _transitionTarget;

    /*
     * Effective nav keys (up, right, left, down, enter) and per-key press
     * tracking for taps, long presses and auto-repeat.
     */
    uint8_t _nav[5] = {};
    uint8_t _navPhys[5] = {};      // physical key captured at press time
    bool _navDown[5] = {};
    bool _navSuppressed[5] = {};   // held across a screen change: ignore until release
    bool _navLongFired[5] = {};
    uint32_t _navDownMs[5] = {};
    uint32_t _navNextRepeatMs[5] = {};

    /* Grid pickers. */
    uint8_t _gridCursor = 0;       // key grid: matrix index, or 255 = EXIT cell
    uint8_t _gridLastKey = 0;
    uint8_t _charPage = 0;
    uint8_t _charCursor = 0;       // cell on the page, or >= count: bottom-row button
    uint8_t _charUsages[32] = {};
    uint8_t _charCount = 0;

    /* Key editor state. */
    uint8_t _editLayer = 0;
    uint8_t _editKey = 0;
    uint8_t _editMods = 0;
    uint8_t _editUsage = 0;
    uint8_t _editTargetLayer = 0;

    /* Nav key binding (SCREEN > NAV KEYS): index waiting for a key, 255 = none. */
    uint8_t _navBindIndex = 255;
    uint32_t _navBindStartedMs = 0;

    /* Confirm dialog and feedback messages. */
    uint8_t _confirmAction = CONFIRM_NONE;
    int16_t _confirmParam = 0;
    char _confirmTitle[22] = {};
    char _toast[24] = {};
    uint32_t _toastMs = 0;

    /* Boot chooser / main-menu exit. */
    uint32_t _bootFlashStartedMs = 0; // 0 = not flashing
    bool _exited = false;             // EXIT used: menu only reopens after reboot
};
