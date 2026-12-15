#pragma once

#include <Arduino.h>
#include <FastLED.h>
#include <atomic>
#include <driver/spi_master.h>
#include "../../KeyboardConfig.h"
#include "../../Settings.h"

/*
 * WS2812 output over SPI2 + GDMA with frame-locked temporal dithering.
 *
 * Pipeline:
 *   LedController (main loop) renders a frame at the processing rate (100 or
 *   50 fps) and publish()es it in 8-bit CRGB. publish() applies the global
 *   brightness and the TypicalLEDStrip colour correction in 8.8 fixed point.
 *
 *   The output task shows every processed frame as N subframes. Each
 *   channel's 8.8 value is rounded to `bits` fractional bits; a fraction
 *   q/2^bits lights the channel one level higher in q of every 2^bits
 *   subframes, in bit-reversed order (as evenly spread as possible) with a
 *   per-channel phase so neighbours do not blink in step. The lowest flicker
 *   component is therefore subframeRate / 2^bits.
 *
 *   Subframe clock:
 *     LED_CLOCK_GRID  400 Hz from the IoScheduler 1 ms slots (2/3 ms apart)
 *     LED_CLOCK_MAX   free-running back-to-back DMA, ~740 Hz, evenly spaced;
 *                     optional random reset-gap jitter decorrelates the
 *                     subframes from each LED's own ~2 kHz PWM clock, which
 *                     otherwise beats with them (slow per-LED shimmer).
 *
 *   Encoding: 4 SPI bits per WS2812 bit at 3.2 MHz (1000 = 0, 1100 = 1):
 *   T0H 312 ns, T0L 937 ns, T1H 625 ns, T1L 625 ns, 1.25 us per bit, all
 *   inside the WS2812B-2020 timing table. 35 LEDs = 420 bytes = 1.05 ms.
 */
class LedOutput {
public:
    bool begin();

    void configure(const LedOutputSettings &settings);
    LedOutputSettings settings() const;
    uint8_t rate() const { return _rate.load(); }
    bool dither() const { return _dither.load(); }

    /* Fractional bits and subframes per frame currently in use (diagnostics). */
    uint8_t activeBits() const { return _activeBits; }
    uint8_t subframesPerFrame() const { return _activePerFrame; }

    /* True once per processed frame period: time to render the next frame. */
    bool takeFrameRequest() { return _request.exchange(false); }

    /*
     * Hand over a frame in strip order. False if the previous frame has not
     * been latched yet (never happens when rendering on takeFrameRequest()).
     */
    bool publish(const CRGB *strip, uint8_t brightness);
    /* For blocking sequences (boot animation): waits until it is accepted. */
    void publishBlocking(const CRGB *strip, uint8_t brightness, uint32_t timeoutMs = 60);

    uint32_t transfers() const { return _transfers; }
    uint32_t subframes() const { return _subframes; }

    void taskLoop();

private:
    static constexpr uint16_t CHANNELS = Config::NUM_KEYS * 3; // GRB per LED
    static constexpr uint16_t LEAD_BYTES = 1;
    static constexpr uint16_t DATA_BYTES = CHANNELS * 4;
    static constexpr uint16_t GRID_TRAIL_BYTES = 2;       // grid mode: the gap is the reset
    static constexpr uint16_t RESET_BYTES = 120;          // 300 us of low at 3.2 MHz
    static constexpr uint16_t JITTER_MAX_BYTES = 48;      // up to +120 us
    static constexpr uint16_t DMA_BYTES = LEAD_BYTES + DATA_BYTES + RESET_BYTES + JITTER_MAX_BYTES;
    static constexpr uint8_t RESEND_EVERY = 40;           // grid mode: refresh an unchanged strip

    void latch(uint8_t fractionBits, uint8_t ditherMin);
    void buildSubframe(uint8_t bits);
    uint16_t encode(uint8_t *dst, uint16_t trailBytes);
    void drainQueue();
    void frameParameters(bool maxClock, uint8_t &perFrame, uint8_t &bits) const;

    spi_device_handle_t _dev = nullptr;
    uint8_t *_dma[2] = {nullptr, nullptr};
    spi_transaction_t _trans[2] = {};
    bool _queued[2] = {false, false};
    uint8_t _nextBuffer = 0;
    TaskHandle_t _task = nullptr;
    uint32_t _lut[256] = {}; // byte -> 32 SPI bits

    /*
     * Double-buffered 8.8 targets. The loop writes [_readIndex ^ 1] only
     * while !_pending; the task flips _readIndex only while _pending.
     */
    uint16_t _target[2][CHANNELS] = {};
    volatile uint8_t _readIndex = 0;
    std::atomic<bool> _pending{false};
    std::atomic<bool> _request{true};
    std::atomic<uint8_t> _rate{Config::LED_DEFAULT_RATE};
    std::atomic<bool> _dither{true};
    std::atomic<uint8_t> _bitsSetting{0};   // 0 = auto
    std::atomic<uint8_t> _clock{LED_CLOCK_MAX};
    std::atomic<bool> _jitter{true};
    std::atomic<uint8_t> _ditherMin{0};

    /* Task-private state. */
    uint8_t _base[CHANNELS] = {};  // integer level of the latched frame
    uint8_t _frac[CHANNELS] = {};  // fraction in 1/2^bits units
    uint8_t _phase[CHANNELS] = {}; // per-channel pattern offset
    uint8_t _current[CHANNELS] = {};
    uint8_t _lastSent[CHANNELS] = {};
    uint8_t _subframe = 0;
    uint8_t _sinceSend = RESEND_EVERY;
    uint8_t _activeBits = 0;
    uint8_t _activePerFrame = 0;
    uint32_t _transfers = 0;
    uint32_t _subframes = 0;
};
