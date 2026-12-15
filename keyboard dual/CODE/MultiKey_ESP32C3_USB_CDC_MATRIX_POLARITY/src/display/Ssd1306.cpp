#include "Ssd1306.h"
#include "../../KeyboardConfig.h"
#include "../hw/IoScheduler.h"
#include "Font4x6.h"

Ssd1306 Display;

/*
 * Transport: hardware I2C through IoScheduler. The scheduler owns GPIO7/8,
 * switching them between the matrix scan and the I2C controller every slot,
 * and streams jobs (lists of command/data segments) in the I2C part of each
 * slot. This driver only decides *what* to send:
 *   - frames are double-buffered: drawing goes to _buffer, the transfer reads
 *     _shadow (what the panel shows), so a frame in flight never tears;
 *   - only the page range that changed is sent (static menus cost no bus
 *     time), plus a full refresh every OLED_FULL_REFRESH_MS that heals any
 *     GDDRAM glitch;
 *   - horizontal addressing with a column/page window, so one frame is one
 *     6-byte command segment + one splittable data segment.
 *
 * Reconnect handling: a job that fails (NACK on the address byte = panel
 * unplugged, cold or wedged) counts as a miss; 3 misses in a row declare the
 * panel offline, then the full init + GDDRAM clear is retried every 500 ms
 * until the panel answers. The scheduler does the 9-clock bus recovery.
 */
namespace {

inline uint16_t bufferIndex(uint8_t x, uint8_t y) {
#if DISPLAY_ROTATE_180
    x = Config::OLED_WIDTH - 1 - x;
    y = Config::OLED_HEIGHT - 1 - y;
#endif
    return static_cast<uint16_t>(x) + static_cast<uint16_t>(y / 8) * Config::OLED_WIDTH;
}

inline uint8_t bufferBit(uint8_t y) {
#if DISPLAY_ROTATE_180
    y = Config::OLED_HEIGHT - 1 - y;
#endif
    return static_cast<uint8_t>(y & 7);
}

constexpr uint8_t PAGES = Config::OLED_HEIGHT / 8;
constexpr uint16_t PAGE_BYTES = Config::OLED_WIDTH;

constexpr uint8_t INIT_SEQUENCE[] = {
    0xAE,       // display off
    0xD5, 0x80, // clock divide
    0xA8, 0x3F, // multiplex 64
    0xD3, 0x00, // display offset
    0x40,       // start line 0
    0x8D, 0x14, // charge pump on
    0x20, 0x00, // horizontal addressing (column/page window set per frame)
    0xA1,       // segment remap
    0xC8,       // COM scan dec
    0xDA, 0x12, // COM pins
    0x81, 0xCF, // contrast (patched with the saved value in submitInit)
    0xD9, 0xF1, // pre-charge
    0xDB, 0x40, // VCOMH level
    0xA4,       // resume RAM
    0xA6,       // non-inverted
    0xAF        // display on
};

constexpr uint8_t INIT_CONTRAST_VALUE_INDEX = 17;
static_assert(INIT_SEQUENCE[INIT_CONTRAST_VALUE_INDEX] == 0xCF, "unexpected SSD1306 init layout");

} /* namespace */

void Ssd1306::begin() {
    /*
     * Pins, bus recovery and the I2C controller belong to IoScheduler, which
     * must already be running. First init attempt once the panel has had
     * 50 ms to power up; update() keeps retrying until it answers.
     */
    clear();
    _offline = true;
    _initRetryMs = millis() + 50;
}

void Ssd1306::queueCommands(const uint8_t *commands, uint8_t count) {
    if (_cmdQueueLen + count > sizeof(_cmdQueue)) return;
    memcpy(_cmdQueue + _cmdQueueLen, commands, count);
    _cmdQueueLen = static_cast<uint8_t>(_cmdQueueLen + count);
}

void Ssd1306::sleep() {
    if (_asleep) return;
    static const uint8_t SLEEP[] = {0xAE, 0x8D, 0x10}; // display off, charge pump off
    queueCommands(SLEEP, sizeof(SLEEP));
    _asleep = true;
}

void Ssd1306::wake() {
    if (!_asleep) return;
    static const uint8_t WAKE[] = {0x8D, 0x14, 0xAF}; // charge pump on, display on
    queueCommands(WAKE, sizeof(WAKE));
    _asleep = false;
    _nextFrameMs = millis();
}

void Ssd1306::setBrightness(uint8_t brightness) {
    _contrast[1] = brightness;
    for (uint8_t i = 0; i + 1 < _cmdQueueLen; ++i) {
        if (_cmdQueue[i] == 0x81) {
            _cmdQueue[i + 1] = brightness;
            return;
        }
    }
    /*
     * Some compatible panels ignore a lone contrast command while displaying.
     * Keep the transition in one I2C stream so the off period is only a few bytes.
     */
    const uint8_t update[] = {0xAE, 0x81, brightness, static_cast<uint8_t>(_asleep ? 0xAE : 0xAF)};
    queueCommands(update, sizeof(update));
}

bool Ssd1306::submitInit() {
    /*
     * Init stream, then wipe the whole GDDRAM so nothing from before a reset
     * lingers: the shadow is zeroed and sent as one full frame.
     */
    memset(_shadow, 0, sizeof(_shadow));
    memcpy(_jobCommands, INIT_SEQUENCE, sizeof(INIT_SEQUENCE));
    _jobCommands[INIT_CONTRAST_VALUE_INDEX] = _contrast[1];
    _window[0] = 0x21; _window[1] = 0; _window[2] = Config::OLED_WIDTH - 1;
    _window[3] = 0x22; _window[4] = 0; _window[5] = PAGES - 1;
    const I2cSegment segments[] = {
        {0x00, _jobCommands, sizeof(INIT_SEQUENCE), false},
        {0x00, _window, sizeof(_window), false},
        {0x40, _shadow, sizeof(_shadow), true},
    };
    if (!IoSched.i2cSubmit(segments, 3)) return false;
    _job = JOB_INIT;
    return true;
}

bool Ssd1306::submitFrame(uint32_t now) {
    _nextFrameMs = now + 1000 / Config::OLED_FPS;
    if (static_cast<uint32_t>(now - _lastFullMs) >= Config::OLED_FULL_REFRESH_MS) _forceFull = true;

    int8_t first = -1;
    int8_t last = -1;
    for (uint8_t page = 0; page < PAGES; ++page) {
        const uint16_t offset = page * PAGE_BYTES;
        if (_forceFull || memcmp(_buffer + offset, _shadow + offset, PAGE_BYTES) != 0) {
            if (first < 0) first = static_cast<int8_t>(page);
            last = static_cast<int8_t>(page);
        }
    }
    if (first < 0) return false; // nothing changed: no bus traffic at all
    if (_forceFull) _lastFullMs = now;
    _forceFull = false;

    const uint16_t offset = static_cast<uint16_t>(first) * PAGE_BYTES;
    const uint16_t length = static_cast<uint16_t>(last - first + 1) * PAGE_BYTES;
    memcpy(_shadow + offset, _buffer + offset, length);
    _window[0] = 0x21; _window[1] = 0; _window[2] = Config::OLED_WIDTH - 1;
    _window[3] = 0x22; _window[4] = static_cast<uint8_t>(first); _window[5] = static_cast<uint8_t>(last);
    const I2cSegment segments[] = {
        {0x00, _window, sizeof(_window), false},
        {0x40, _shadow + offset, length, true},
    };
    if (!IoSched.i2cSubmit(segments, 2)) return false;
    _job = JOB_FRAME;
    ++_frameCounter;
    return true;
}

void Ssd1306::finishJob(bool ok, uint32_t now) {
    const uint8_t job = _job;
    _job = JOB_NONE;
    if (ok) {
        _nacks = 0;
        if (job == JOB_INIT) {
            _offline = false;
            _lastFullMs = now;
            _nextFrameMs = now;
            if (_asleep) { // re-apply the sleep state the init just undid
                _asleep = false;
                sleep();
            }
        }
        return;
    }
    if (job == JOB_INIT) return; // still offline; retried at _initRetryMs
    _forceFull = true;           // panel content unknown now
    if (++_nacks >= 3) {
        /* Several jobs went unanswered: unplugged, power-cycled or wedged. */
        _offline = true;
        _nacks = 0;
        _initRetryMs = now + 500;
    }
}

void Ssd1306::update() {
    if (!IoSched.i2cIdle()) return; // a job is streaming in the slot windows
    const uint32_t now = millis();
    if (_job != JOB_NONE) finishJob(IoSched.i2cTakeResult() == I2C_RESULT_OK, now);

    if (_offline) {
        if (static_cast<int32_t>(now - _initRetryMs) >= 0) {
            _initRetryMs = now + 500;
            submitInit();
        }
        return;
    }
    if (_cmdQueueLen != 0) {
        memcpy(_jobCommands, _cmdQueue, _cmdQueueLen);
        const I2cSegment segment = {0x00, _jobCommands, _cmdQueueLen, false};
        if (IoSched.i2cSubmit(&segment, 1)) {
            _job = JOB_COMMANDS;
            _cmdQueueLen = 0;
        }
        return;
    }
    if (_asleep) return;
    if (static_cast<int32_t>(now - _nextFrameMs) < 0) return;
    submitFrame(now);
}

void Ssd1306::clear() {
    memset(_buffer, 0, sizeof(_buffer));
}

void Ssd1306::pixel(int16_t x, int16_t y, bool on) {
    if (x < 0 || y < 0 || x >= Config::OLED_WIDTH || y >= Config::OLED_HEIGHT) return;
    const uint16_t index = bufferIndex(static_cast<uint8_t>(x), static_cast<uint8_t>(y));
    const uint8_t mask = static_cast<uint8_t>(1U << bufferBit(static_cast<uint8_t>(y)));
    if (on) _buffer[index] |= mask;
    else _buffer[index] &= static_cast<uint8_t>(~mask);
}

bool Ssd1306::getPixel(int16_t x, int16_t y) const {
    if (x < 0 || y < 0 || x >= Config::OLED_WIDTH || y >= Config::OLED_HEIGHT) return false;
    const uint16_t index = bufferIndex(static_cast<uint8_t>(x), static_cast<uint8_t>(y));
    return (_buffer[index] >> bufferBit(static_cast<uint8_t>(y))) & 1;
}

void Ssd1306::hline(int16_t x, int16_t y, int16_t w, bool on) {
    for (int16_t i = 0; i < w; ++i) pixel(x + i, y, on);
}

void Ssd1306::rect(int16_t x, int16_t y, int16_t w, int16_t h, bool on) {
    hline(x, y, w, on);
    hline(x, y + h - 1, w, on);
    for (int16_t i = 1; i + 1 < h; ++i) {
        pixel(x, y + i, on);
        pixel(x + w - 1, y + i, on);
    }
}

void Ssd1306::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on) {
    for (int16_t j = 0; j < h; ++j) hline(x, y + j, w, on);
}

void Ssd1306::line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool on) {
    const int16_t dx = abs(x1 - x0);
    const int16_t dy = abs(y1 - y0);
    const int16_t sx = x0 < x1 ? 1 : -1;
    const int16_t sy = y0 < y1 ? 1 : -1;
    int16_t err = dx - dy;
    while (true) {
        pixel(x0, y0, on);
        if (x0 == x1 && y0 == y1) break;
        const int16_t e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

void Ssd1306::circle(int16_t cx, int16_t cy, int16_t r, bool on) {
    int16_t x = -r;
    int16_t y = 0;
    int16_t err = 2 - 2 * r;
    while (x < 0) {
        pixel(cx - x, cy + y, on);
        pixel(cx - y, cy - x, on);
        pixel(cx + x, cy - y, on);
        pixel(cx + y, cy + x, on);
        r = err;
        if (r <= y) err += ++y * 2 + 1;
        if (r > x || err > y) err += ++x * 2 + 1;
    }
}

void Ssd1306::blit(int16_t x, int16_t y, uint8_t w, uint8_t h, const uint8_t *rows) {
    for (uint8_t j = 0; j < h; ++j) {
        for (uint8_t i = 0; i < w; ++i) {
            const bool on = (rows[j] >> (7 - i)) & 1;
            pixel(x + i, y + j, on);
        }
    }
}

/* UI glyphs on control codes 1..7 (see GLYPH_* in Ssd1306.h), same 4x6 cell. */
static const uint8_t UI_GLYPHS[7][6] = {
    { 0x6, 0xF, 0x6, 0x6, 0x6, 0x0 }, // 1 up arrow
    { 0x6, 0x6, 0x6, 0xF, 0x6, 0x0 }, // 2 down arrow
    { 0x0, 0x4, 0xF, 0x4, 0x0, 0x0 }, // 3 left arrow
    { 0x0, 0x2, 0xF, 0x2, 0x0, 0x0 }, // 4 right arrow
    { 0x1, 0x1, 0x5, 0xF, 0x4, 0x0 }, // 5 enter
    { 0x4, 0xE, 0x0, 0xE, 0x4, 0x0 }, // 6 up/down
    { 0x0, 0x6, 0xF, 0x6, 0x0, 0x0 }, // 7 left/right
};

void Ssd1306::drawChar(int16_t x, int16_t y, char c, bool on) {
    if (c >= 1 && c <= 7) {
        const uint8_t *glyph = UI_GLYPHS[c - 1];
        for (uint8_t row = 0; row < 6; ++row) {
            for (uint8_t col = 0; col < 4; ++col) {
                if ((glyph[row] >> (3 - col)) & 1) pixel(x + col, y + row, on);
            }
        }
        return;
    }
    if (c < 32 || c > 126) c = '?';
    const uint8_t *glyph = FONT4X6[static_cast<uint8_t>(c) - 32];
    for (uint8_t row = 0; row < 6; ++row) {
        const uint8_t bits = pgm_read_byte_near(glyph + row);
        for (uint8_t col = 0; col < 4; ++col) {
            if ((bits >> (3 - col)) & 1) pixel(x + col, y + row, on);
        }
    }
}

void Ssd1306::drawText(int16_t x, int16_t y, const char *text, bool on) {
    int16_t cursor = x;
    while (*text != '\0') {
        if (*text == '\n') {
            cursor = x;
            y += CHAR_H;
        } else {
            drawChar(cursor, y, *text, on);
            cursor += CHAR_W;
        }
        ++text;
    }
}

uint8_t Ssd1306::textWidth(const char *text) const {
    uint8_t width = 0;
    while (text[width] != '\0') ++width;
    return width * CHAR_W;
}
