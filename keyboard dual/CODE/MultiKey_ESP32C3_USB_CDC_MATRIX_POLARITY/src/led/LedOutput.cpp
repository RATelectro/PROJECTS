#include "LedOutput.h"
#include "../hw/IoScheduler.h"
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <string.h>

/* Grid clock: each processed frame is 400/rate = 4 or 8 subframes. */
static_assert(Config::LED_SUBFRAME_HZ == 400, "LedOutput grid mode assumes 400 Hz subframes");

namespace {

/* FastLED TypicalLEDStrip (0xFFB0F0), applied in GRB channel order. */
constexpr uint8_t CORRECTION_GRB[3] = {0xB0, 0xFF, 0xF0};

/*
 * Bit-reversed subframe ranks per fraction width: the ON subframes of a
 * fraction q are those with rank < q, which spreads them evenly.
 */
constexpr uint8_t RANKS[5][16] = {
    {0},
    {0, 1},
    {0, 2, 1, 3},
    {0, 4, 2, 6, 1, 5, 3, 7},
    {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15},
};

/* Approximate subframe rates, used to pick "auto" dither bits. */
constexpr uint32_t GRID_SUBFRAME_HZ = 400;
constexpr uint32_t MAX_SUBFRAME_HZ = 720; // 1.05 ms data + 0.3 ms reset + jitter + driver gap
constexpr uint32_t AUTO_MIN_FLICKER_HZ = 150;

void taskEntry(void *arg) {
    static_cast<LedOutput *>(arg)->taskLoop();
}

} /* namespace */

bool LedOutput::begin() {
    /* 4 SPI bits per WS2812 bit, MSB first: 1 -> 1100, 0 -> 1000. */
    for (uint16_t value = 0; value < 256; ++value) {
        uint32_t bits = 0;
        for (int8_t bit = 7; bit >= 0; --bit) {
            bits = (bits << 4) | (((value >> bit) & 1) ? 0b1100 : 0b1000);
        }
        _lut[value] = bits;
    }
    for (uint16_t c = 0; c < CHANNELS; ++c) {
        /* Decorrelate neighbours: different phase per LED and per channel. */
        _phase[c] = static_cast<uint8_t>((c * 5 + (c / 3) * 3) & 15);
    }

    for (uint8_t i = 0; i < 2; ++i) {
        _dma[i] = static_cast<uint8_t *>(heap_caps_calloc(1, DMA_BYTES, MALLOC_CAP_DMA));
        if (_dma[i] == nullptr) return false;
    }

    spi_bus_config_t bus = {};
    bus.mosi_io_num = Config::LED_PIN;
    bus.miso_io_num = -1;
    bus.sclk_io_num = -1;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.data_io_default_level = false; // line idles low = WS2812 reset level
    bus.max_transfer_sz = DMA_BYTES;
    bus.flags = SPICOMMON_BUSFLAG_MASTER;
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;

    spi_device_interface_config_t dev = {};
    dev.clock_speed_hz = Config::LED_SPI_HZ;
    dev.mode = 0;
    dev.spics_io_num = -1;
    dev.queue_size = 2; // MAX clock: one on the wire, one queued behind it
    dev.flags = SPI_DEVICE_NO_DUMMY;
    if (spi_bus_add_device(SPI2_HOST, &dev, &_dev) != ESP_OK) return false;

    /* Above the Arduino loop (1), well below the BLE stack. */
    if (xTaskCreate(taskEntry, "ledout", 3072, this, 5, &_task) != pdPASS) return false;
    IoSched.setLedTask(_task);
    return true;
}

void LedOutput::configure(const LedOutputSettings &s) {
    _rate.store(s.rate == 50 ? 50 : 100);
    _dither.store(s.dither != 0);
    _bitsSetting.store(s.ditherBits > 4 ? 4 : s.ditherBits);
    _clock.store(s.clock == LED_CLOCK_GRID ? LED_CLOCK_GRID : LED_CLOCK_MAX);
    _jitter.store(s.jitter != 0);
    _ditherMin.store(s.ditherMin > 8 ? 8 : s.ditherMin);
}

LedOutputSettings LedOutput::settings() const {
    LedOutputSettings s = {};
    s.rate = _rate.load();
    s.dither = _dither.load() ? 1 : 0;
    s.ditherBits = _bitsSetting.load();
    s.clock = _clock.load();
    s.jitter = _jitter.load() ? 1 : 0;
    s.ditherMin = _ditherMin.load();
    return s;
}

bool LedOutput::publish(const CRGB *strip, uint8_t brightness) {
    if (_pending.load()) return false;
    uint16_t *out = _target[_readIndex ^ 1];

    /* Per-channel 8.8 scale = correction * brightness / 255^2, as 0..65536. */
    uint32_t scale[3];
    for (uint8_t ch = 0; ch < 3; ++ch) {
        const uint32_t factor = static_cast<uint32_t>(CORRECTION_GRB[ch]) * brightness; // <= 65025
        scale[ch] = (factor * 65536UL + 32512UL) / 65025UL;
    }
    for (uint8_t led = 0; led < Config::NUM_KEYS; ++led) {
        const CRGB &c = strip[led];
        out[led * 3 + 0] = static_cast<uint16_t>((c.g * scale[0]) >> 8);
        out[led * 3 + 1] = static_cast<uint16_t>((c.r * scale[1]) >> 8);
        out[led * 3 + 2] = static_cast<uint16_t>((c.b * scale[2]) >> 8);
    }
    _pending.store(true);
    return true;
}

void LedOutput::publishBlocking(const CRGB *strip, uint8_t brightness, uint32_t timeoutMs) {
    const uint32_t start = millis();
    while (!publish(strip, brightness)) {
        if (static_cast<uint32_t>(millis() - start) >= timeoutMs) return;
        delay(1);
    }
}

void LedOutput::frameParameters(bool maxClock, uint8_t &perFrame, uint8_t &bits) const {
    const bool slow = _rate.load() == 50;
    perFrame = maxClock ? (slow ? 16 : 8) : (slow ? 8 : 4);
    const uint8_t maxBits = perFrame == 16 ? 4 : perFrame == 8 ? 3 : 2;
    if (!_dither.load()) {
        bits = 0;
        return;
    }
    const uint8_t wanted = _bitsSetting.load();
    if (wanted != 0) {
        bits = wanted < maxBits ? wanted : maxBits;
        return;
    }
    /* Auto: as many bits as keep the slowest dither component >= 150 Hz. */
    const uint32_t rate = maxClock ? MAX_SUBFRAME_HZ : GRID_SUBFRAME_HZ;
    bits = 1;
    while (bits < maxBits && (rate >> (bits + 1)) >= AUTO_MIN_FLICKER_HZ) ++bits;
}

void LedOutput::latch(uint8_t fractionBits, uint8_t ditherMin) {
    if (_pending.load()) {
        _readIndex ^= 1;
        _pending.store(false);
    }
    const uint16_t *in = _target[_readIndex];
    const uint8_t mask = static_cast<uint8_t>((1U << fractionBits) - 1U);
    const uint16_t half = static_cast<uint16_t>(0x80U >> fractionBits);
    for (uint16_t c = 0; c < CHANNELS; ++c) {
        /* Round the 8.8 value to 8.fractionBits. */
        const uint32_t v = (static_cast<uint32_t>(in[c]) + half) >> (8 - fractionBits);
        uint32_t base = v >> fractionBits;
        uint8_t frac = static_cast<uint8_t>(v & mask);
        if (frac != 0 && base < ditherMin) {
            /*
             * Darkest levels: a 0<->1 (or 1<->2) toggle is a 100 % (50 %)
             * brightness modulation; round instead of dithering.
             */
            if (frac >= (1U << fractionBits) / 2) ++base;
            frac = 0;
        }
        if (base >= 255) {
            base = 255;
            frac = 0;
        }
        _base[c] = static_cast<uint8_t>(base);
        _frac[c] = frac;
    }
}

void LedOutput::buildSubframe(uint8_t bits) {
    const uint8_t *rank = RANKS[bits];
    const uint8_t mask = static_cast<uint8_t>((1U << bits) - 1U);
    for (uint16_t c = 0; c < CHANNELS; ++c) {
        uint8_t level = _base[c];
        if (_frac[c] != 0 && rank[(_subframe + _phase[c]) & mask] < _frac[c]) ++level;
        _current[c] = level;
    }
}

uint16_t LedOutput::encode(uint8_t *dst, uint16_t trailBytes) {
    uint8_t *p = dst;
    for (uint16_t i = 0; i < LEAD_BYTES; ++i) *p++ = 0;
    for (uint16_t c = 0; c < CHANNELS; ++c) {
        const uint32_t bits = _lut[_current[c]];
        *p++ = static_cast<uint8_t>(bits >> 24);
        *p++ = static_cast<uint8_t>(bits >> 16);
        *p++ = static_cast<uint8_t>(bits >> 8);
        *p++ = static_cast<uint8_t>(bits);
    }
    memset(p, 0, trailBytes);
    p += trailBytes;
    return static_cast<uint16_t>(p - dst);
}

void LedOutput::drainQueue() {
    while (_queued[0] || _queued[1]) {
        spi_transaction_t *done = nullptr;
        if (spi_device_get_trans_result(_dev, &done, portMAX_DELAY) != ESP_OK) break;
        for (uint8_t i = 0; i < 2; ++i) {
            if (done == &_trans[i]) _queued[i] = false;
        }
    }
}

void LedOutput::taskLoop() {
    for (;;) {
        const bool maxClock = _clock.load() == LED_CLOCK_MAX;
        if (maxClock) {
            ulTaskNotifyTake(pdTRUE, 0); // grid ticks are not used: the DMA paces us
        } else {
            drainQueue();
            /*
             * 400 Hz from the IoScheduler; the timeout keeps the LEDs alive at
             * ~50 Hz should the scheduler ever stall.
             */
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        }

        uint8_t perFrame;
        uint8_t bits;
        frameParameters(maxClock, perFrame, bits);
        if (perFrame != _activePerFrame || bits != _activeBits) {
            _activePerFrame = perFrame;
            _activeBits = bits;
            _subframe = 0;
        }
        if (_subframe >= perFrame) _subframe = 0;
        if (_subframe == 0) {
            latch(bits, _ditherMin.load());
            _request.store(true); // loop: render the next frame now
        }
        buildSubframe(bits);
        ++_subframes;
        ++_subframe;

        if (!maxClock) {
            /*
             * Grid: unchanged subframes are skipped (the WS2812s hold their
             * PWM), apart from a periodic refresh that heals any glitch.
             */
            if (memcmp(_current, _lastSent, CHANNELS) != 0 || ++_sinceSend >= RESEND_EVERY) {
                const uint16_t length = encode(_dma[0], GRID_TRAIL_BYTES);
                _trans[0] = {};
                _trans[0].length = length * 8;
                _trans[0].tx_buffer = _dma[0];
                spi_device_transmit(_dev, &_trans[0]); // ~1.05 ms, task sleeps
                ++_transfers;
                memcpy(_lastSent, _current, CHANNELS);
                _sinceSend = 0;
            }
            continue;
        }

        /*
         * MAX: back-to-back, double-buffered. Wait until the buffer we are
         * about to fill is off the wire (the other one is transmitting now).
         */
        const uint8_t b = _nextBuffer;
        while (_queued[b]) {
            spi_transaction_t *done = nullptr;
            if (spi_device_get_trans_result(_dev, &done, portMAX_DELAY) != ESP_OK) break;
            for (uint8_t i = 0; i < 2; ++i) {
                if (done == &_trans[i]) _queued[i] = false;
            }
        }
        /*
         * The trailing low is the WS2812 reset; a random extension breaks
         * any fixed phase relation with the LEDs' internal PWM clocks.
         */
        const uint16_t trail = static_cast<uint16_t>(
            RESET_BYTES + (_jitter.load() ? esp_random() % (JITTER_MAX_BYTES + 1) : 0));
        const uint16_t length = encode(_dma[b], trail);
        _trans[b] = {};
        _trans[b].length = length * 8;
        _trans[b].tx_buffer = _dma[b];
        if (spi_device_queue_trans(_dev, &_trans[b], portMAX_DELAY) == ESP_OK) {
            _queued[b] = true;
            ++_transfers;
        }
        _nextBuffer ^= 1;
    }
}
