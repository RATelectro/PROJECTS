#pragma once

#include <Arduino.h>
#include "../../KeyboardConfig.h"
#include "../display/Ssd1306.h"

/*
 * Menu input for one update tick. Nav keys are the logical up/right/left/
 * down/enter keys (their physical keys can move, e.g. in the colour picker).
 */
struct MenuInput {
    /* Press edges: one per physical press. */
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool enter = false;
    /* Press edges plus auto-repeat while held (accelerating). */
    bool upRep = false;
    bool downRep = false;
    bool leftRep = false;
    bool rightRep = false;
    uint8_t accel = 1;     // step multiplier of the repeating key: 1, 4 or 16
    /* Released before the long-press threshold. */
    bool tapUp = false;
    bool tapDown = false;
    bool tapLeft = false;
    bool tapRight = false;
    bool tapEnter = false;
    /* Reached the long-press threshold (fires once per press). */
    bool longUp = false;
    bool longDown = false;
    bool longLeft = false;
    bool longRight = false;
    bool longEnter = false;
    /* Currently held past the long-press threshold. */
    bool upHeld = false;
    bool downHeld = false;
    bool leftHeld = false;
    bool rightHeld = false;
    bool enterHeld = false;
    bool anyHeld = false;  // any key currently down
    /* First non-nav key press this tick (games, key editor, colour picker). */
    bool pressedBody = false;
    uint8_t bodyIndex = 0;
    uint8_t bodyRow = 0;
    uint8_t bodyCol = 0;
};

constexpr int8_t MENU_NONE = -1;
constexpr int8_t MENU_BACK = -2;    // left: leave this screen
constexpr int8_t MENU_HANDLED = -3; // consumed by a custom control

/* What activating an item does; drives the right/enter keys and the hints. */
enum MenuItemKind : uint8_t {
    ITEM_SUB = 0,    // opens a submenu: RIGHT (or ENTER)
    ITEM_EDIT = 1,   // edits a parameter: ENTER
    ITEM_ACTION = 2, // runs a command: ENTER
};

struct MenuItem {
    char label[22];
    int16_t value;
    uint8_t kind;
};

constexpr uint8_t MENU_MAX_ITEMS = 16;
/*
 * Title bar (y 0..8), 6 rows of 8 px, then the hint bar in the panel's
 * yellow band (y 56..63 after the 180 degree rotation).
 */
constexpr uint8_t MENU_VISIBLE_ROWS = 6;
constexpr int16_t MENU_HINT_Y = 57;

/* Draws the nav-key hint bar in the yellow band. */
inline void drawHintBar(Ssd1306 &d, int16_t xOff, const char *text) {
    d.drawText(xOff + 1, MENU_HINT_Y, text, true);
}

/* Feedback message: inverted band over the hint bar. */
inline void drawToastBar(Ssd1306 &d, int16_t xOff, const char *text) {
    d.fillRect(xOff, 56, Config::OLED_WIDTH, 8, true);
    d.drawText(xOff + 2, MENU_HINT_Y, text, false);
}

/* Long-press tips share the hint bar: shown one second in four. */
inline bool longTipPhase(uint32_t nowMs) {
    return (nowMs / 1000) % 4 == 3;
}

/*
 * Scrollable vertical list. The selected row is marked with a blinking ">"
 * at the left edge; submenu rows end with a right-arrow glyph.
 */
class MenuList {
public:
    void begin(const char *title) {
        _title = title;
        _count = 0;
        _top = 0;
        /*
         * _selected is deliberately NOT reset: the list is rebuilt every
         * tick and the menu app restores the cursor via select().
         */
    }

    int8_t addItem(const char *label, int16_t value = 0, uint8_t kind = ITEM_EDIT) {
        if (_count >= MENU_MAX_ITEMS) return -1;
        strncpy(_items[_count].label, label, sizeof(_items[0].label) - 1);
        _items[_count].label[sizeof(_items[0].label) - 1] = '\0';
        _items[_count].value = value;
        _items[_count].kind = kind;
        return static_cast<int8_t>(_count++);
    }

    /*
     * Returns the activated item index, MENU_BACK on left, else MENU_NONE.
     * Up/down auto-repeat; RIGHT only opens submenus, ENTER activates all.
     */
    int8_t handleInput(const MenuInput &in) {
        /* Auto-repeat stops at the ends; only a fresh press wraps around. */
        if (in.upRep && _count > 0) {
            if (_selected > 0) --_selected;
            else if (in.up) _selected = _count - 1;
        }
        if (in.downRep && _count > 0) {
            if (_selected + 1 < _count) ++_selected;
            else if (in.down) _selected = 0;
        }
        clampTop();
        if (in.left) return MENU_BACK;
        if (_count == 0) return MENU_NONE;
        if (in.enter) return _selected;
        if (in.right && _items[_selected].kind == ITEM_SUB) return _selected;
        return MENU_NONE;
    }

    void render(Ssd1306 &d, int16_t xOff, uint32_t nowMs) const {
        constexpr uint8_t TITLE_H = 9;
        for (uint8_t row = 0; row < MENU_VISIBLE_ROWS && _top + row < _count; ++row) {
            const uint8_t index = _top + row;
            const int16_t y = static_cast<int16_t>(TITLE_H + row * 8);
            const bool isSelected = index == _selected;
            const char *label = _items[index].label;
            const bool sub = _items[index].kind == ITEM_SUB;
            const uint8_t labelWidth = d.textWidth(label);

            if (isSelected && ((nowMs / 400) & 1) == 0) d.drawText(xOff, y + 1, ">", true);

            const int16_t textLeft = xOff + 7;
            const int16_t textRight = xOff + Config::OLED_WIDTH - (sub ? 8 : 2);
            int16_t textX = textLeft;
            if (isSelected && labelWidth > textRight - textLeft) {
                /* Long labels of the selected row scroll back and forth. */
                const uint16_t span = labelWidth - (textRight - textLeft);
                const uint32_t phase = (nowMs / 3) % (2UL * span + 40);
                const int16_t shift = phase <= span ? static_cast<int16_t>(phase)
                                      : phase <= span + 40 ? static_cast<int16_t>(span)
                                                           : static_cast<int16_t>(2 * span + 40 - phase);
                textX = textLeft - shift;
            }
            d.drawText(textX, y + 1, label, true);
            if (sub) {
                d.fillRect(textRight + 1, y, Config::OLED_WIDTH - (textRight - xOff) - 1, 8, false);
                d.drawText(textRight + 2, y + 1, GLYPH_RIGHT, true);
            }
        }
        if (_count > MENU_VISIBLE_ROWS) {
            /* Scroll position mark on the right edge of the list area. */
            const int16_t barH = 48;
            const int16_t knob = static_cast<int16_t>(barH * MENU_VISIBLE_ROWS / _count);
            const int16_t knobY = static_cast<int16_t>(9 + (barH - knob) * _top / (_count - MENU_VISIBLE_ROWS));
            d.fillRect(xOff + Config::OLED_WIDTH - 1, knobY, 1, knob, true);
        }
        if (_title != nullptr) {
            d.fillRect(xOff, 0, Config::OLED_WIDTH, 8, false);
            d.drawText(xOff + 1, 0, _title, true);
            d.hline(xOff, 8, Config::OLED_WIDTH, true);
        }
    }

    uint8_t count() const { return _count; }
    uint8_t selected() const { return _selected; }
    void select(uint8_t index) {
        if (index >= _count) index = _count ? _count - 1 : 0;
        _selected = index;
        clampTop();
    }
    int16_t value(uint8_t index) const { return _items[index].value; }
    uint8_t kind(uint8_t index) const { return _items[index].kind; }
    const char *label(uint8_t index) const { return _items[index].label; }
    const char *title() const { return _title; }

private:
    void clampTop() {
        if (_selected < _top) _top = _selected;
        if (_selected >= _top + MENU_VISIBLE_ROWS) _top = _selected - MENU_VISIBLE_ROWS + 1;
    }

    MenuItem _items[MENU_MAX_ITEMS];
    const char *_title = nullptr;
    uint8_t _count = 0;
    uint8_t _selected = 0;
    uint8_t _top = 0;
};
