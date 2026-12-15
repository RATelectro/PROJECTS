#pragma once

#include <Arduino.h>
#include "../../KeyboardConfig.h"

/*
 * Minimal SSD1306 128x64 driver over hardware I2C (via IoScheduler).
 *
 * Render into the framebuffer at any time and call update() every main-loop
 * iteration. update() never blocks: at most every 1000/OLED_FPS ms it diffs
 * the framebuffer against what the panel holds and hands the changed page
 * range to the IoScheduler, which streams it interrupt-driven in the I2C
 * part of each 1 ms scan slot (~80 bytes per slot at 1 MHz, so a full 1 KB
 * frame takes ~13 slots). An unplugged / power-cycled panel is detected by
 * NACKs and re-initialised every 500 ms until it answers.
 *
 * DISPLAY_ROTATE_180 (compile-time) flips both axes.
 */

/* UI glyphs usable inside drawText() strings. */
#define GLYPH_UP "\x01"
#define GLYPH_DOWN "\x02"
#define GLYPH_LEFT "\x03"
#define GLYPH_RIGHT "\x04"
#define GLYPH_ENTER "\x05"
#define GLYPH_UPDOWN "\x06"
#define GLYPH_LEFTRIGHT "\x07"

class Ssd1306 {
public:
    void begin();          // IoScheduler must be running; init is retried until ACKed
    void update();         // non-blocking; call every main-loop iteration
    void wake();
    void sleep();
    void setBrightness(uint8_t brightness);
    uint8_t brightness() const { return _contrast[1]; }

    void clear();
    void pixel(int16_t x, int16_t y, bool on = true);
    bool getPixel(int16_t x, int16_t y) const;
    void hline(int16_t x, int16_t y, int16_t w, bool on = true);
    void rect(int16_t x, int16_t y, int16_t w, int16_t h, bool on = true);
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on = true);
    void line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool on = true);
    void circle(int16_t cx, int16_t cy, int16_t r, bool on = true);
    void blit(int16_t x, int16_t y, uint8_t w, uint8_t h, const uint8_t *rows); // 1bpp row-major
    void drawChar(int16_t x, int16_t y, char c, bool on = true);
    void drawText(int16_t x, int16_t y, const char *text, bool on = true);
    uint8_t textWidth(const char *text) const;

    bool asleep() const { return _asleep; }
    bool online() const { return !_offline; }
    uint16_t frameCounter() const { return _frameCounter; }

    static constexpr uint8_t CHAR_W = 5; // 4 px glyph + 1 px spacing
    static constexpr uint8_t CHAR_H = 7; // 6 px glyph + 1 px spacing

private:
    enum Job : uint8_t { JOB_NONE = 0, JOB_INIT, JOB_COMMANDS, JOB_FRAME };

    void queueCommands(const uint8_t *commands, uint8_t count);
    bool submitInit();
    bool submitFrame(uint32_t now);
    void finishJob(bool ok, uint32_t now);

    uint8_t _buffer[Config::OLED_WIDTH * Config::OLED_HEIGHT / 8] = {}; // drawn by the UI
    uint8_t _shadow[Config::OLED_WIDTH * Config::OLED_HEIGHT / 8] = {}; // on (or going to) the panel
    uint8_t _window[6] = {};       // column/page window command for the job in flight
    uint8_t _contrast[2] = {0x81, 0xCF}; // contrast command for init and queued updates
    uint8_t _cmdQueue[16] = {};    // commands waiting for the bus (sleep/wake/brightness)
    uint8_t _cmdQueueLen = 0;
    uint8_t _jobCommands[32] = {}; // init or queued commands of the job in flight
    uint8_t _job = JOB_NONE;
    bool _asleep = false;
    bool _offline = true;          // panel not answering; update() retries init
    bool _forceFull = true;        // next frame sends every page
    uint8_t _nacks = 0;            // consecutive failed jobs
    uint32_t _initRetryMs = 0;     // next allowed init attempt while offline
    uint32_t _nextFrameMs = 0;
    uint32_t _lastFullMs = 0;
    uint16_t _frameCounter = 0;
};

extern Ssd1306 Display;
