#include "IoScheduler.h"

#include <driver/gpio.h>
#include <esp_private/periph_ctrl.h>
#include <esp_rom_gpio.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <hal/i2c_ll.h>
#include <soc/gpio_sig_map.h>
#include <soc/gpio_struct.h>
#include <soc/interrupts.h>

IoScheduler IoSched;

static_assert(Config::MATRIX_ROW_ACTIVE_LEVEL == HIGH && Config::MATRIX_ROW_INACTIVE_LEVEL == LOW,
              "IoScheduler drives rows active-high (out_w1ts) / inactive-low (out_w1tc)");
static_assert(Config::ROWS * Config::COLS <= 64, "matrix sample is a 64-bit mask");

namespace {

i2c_dev_t *const HW = &I2C0;

constexpr uint32_t XTAL_HZ = 40000000;      // ESP32-C3 crystal = I2C source clock
constexpr uint32_t MIN_ALARM_LEAD_US = 6;   // never arm an alarm closer than this
constexpr uint32_t SCAN_RETRY_US = 20;      // slot start postponed while I2C is busy
constexpr uint32_t TXN_OVERHEAD_US = 12;    // START/STOP + interrupt latency per transaction
constexpr uint16_t MIN_SPLIT_BYTES = 16;    // don't start tiny tail transactions
constexpr uint32_t WATCHDOG_MS = 50;        // service() re-arms the timer after this stall

constexpr uint32_t I2C_ERROR_INTR = I2C_LL_INTR_NACK | I2C_LL_INTR_TIMEOUT |
                                    I2C_LL_INTR_ARBITRATION | I2C_LL_INTR_ST_TO;

portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

inline void compilerBarrier() { __asm__ __volatile__("" ::: "memory"); }

bool IRAM_ATTR timerCallback(gptimer_handle_t timer, const gptimer_alarm_event_data_t *, void *ctx) {
    return static_cast<IoScheduler *>(ctx)->onTimerAlarm(timer);
}

void IRAM_ATTR i2cIsr(void *ctx) {
    static_cast<IoScheduler *>(ctx)->onI2cInterrupt();
}

} // namespace

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void IoScheduler::configurePins() {
    const uint8_t sda = Config::OLED_PIN_SDA;
    const uint8_t scl = Config::OLED_PIN_SCL;
    _sdaMask = 1UL << sda;
    _sclMask = 1UL << scl;

    uint64_t pushPullRows = 0;
    for (uint8_t row = 0; row < Config::ROWS; ++row) {
        const uint8_t pin = Config::ROW_PINS[row];
        _rowMask[row] = 1UL << pin;
        if (pin != sda && pin != scl) pushPullRows |= 1ULL << pin;
    }
    for (uint8_t col = 0; col < Config::COLS; ++col) _colPin[col] = Config::COL_PINS[col];

    // Plain rows: push-pull outputs, inactive (low).
    GPIO.out_w1tc.val = static_cast<uint32_t>(pushPullRows);
    gpio_config_t rows = {};
    rows.pin_bit_mask = pushPullRows;
    rows.mode = GPIO_MODE_OUTPUT;
    gpio_config(&rows);

    // Columns: inputs with pull-downs.
    uint64_t colMask = 0;
    for (uint8_t col = 0; col < Config::COLS; ++col) colMask |= 1ULL << _colPin[col];
    gpio_config_t cols = {};
    cols.pin_bit_mask = colMask;
    cols.mode = GPIO_MODE_INPUT;
    cols.pull_down_en = GPIO_PULLDOWN_ENABLE;
    gpio_config(&cols);

    // OLED pins (rows 3/4): open-drain with input enabled (the I2C controller
    // reads ACKs and SCL back through the pad). Released = high = bus idle.
    GPIO.out_w1ts.val = _sdaMask | _sclMask;
    gpio_config_t oled = {};
    oled.pin_bit_mask = (1ULL << sda) | (1ULL << scl);
    oled.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    gpio_config(&oled);

    // Capture the GPIO-matrix words for both owners so the handover in the
    // timer ISR is a handful of plain register writes.
    esp_rom_gpio_connect_out_signal(sda, SIG_GPIO_OUT_IDX, false, false);
    esp_rom_gpio_connect_out_signal(scl, SIG_GPIO_OUT_IDX, false, false);
    _sdaGpioOut = GPIO.func_out_sel_cfg[sda].val;
    _sclGpioOut = GPIO.func_out_sel_cfg[scl].val;

    esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ONE_INPUT, I2CEXT0_SDA_IN_IDX, false);
    _constOneIn = GPIO.func_in_sel_cfg[I2CEXT0_SDA_IN_IDX].val;
    esp_rom_gpio_connect_in_signal(sda, I2CEXT0_SDA_IN_IDX, false);
    esp_rom_gpio_connect_in_signal(scl, I2CEXT0_SCL_IN_IDX, false);
    _sdaI2cIn = GPIO.func_in_sel_cfg[I2CEXT0_SDA_IN_IDX].val;
    _sclI2cIn = GPIO.func_in_sel_cfg[I2CEXT0_SCL_IN_IDX].val;

    esp_rom_gpio_connect_out_signal(sda, I2CEXT0_SDA_OUT_IDX, false, false);
    esp_rom_gpio_connect_out_signal(scl, I2CEXT0_SCL_OUT_IDX, false, false);
    _sdaI2cOut = GPIO.func_out_sel_cfg[sda].val;
    _sclI2cOut = GPIO.func_out_sel_cfg[scl].val;
    _pinsAreI2c = true;
}

bool IoScheduler::configureI2c() {
    PERIPH_RCC_ATOMIC() {
        i2c_ll_enable_bus_clock(0, true);
        i2c_ll_reset_register(0);
    }
    i2c_ll_enable_controller_clock(HW, true);
    i2c_ll_set_mode(HW, I2C_BUS_MODE_MASTER);
    i2c_ll_enable_pins_open_drain(HW, true);
    i2c_ll_enable_arbitration(HW, false);
    i2c_ll_master_rx_full_ack_level(HW, 0);
    i2c_ll_set_data_mode(HW, I2C_DATA_MODE_MSB_FIRST, I2C_DATA_MODE_MSB_FIRST);
    i2c_ll_enable_fifo_mode(HW, true);
    i2c_ll_txfifo_rst(HW);
    i2c_ll_rxfifo_rst(HW);

    i2c_ll_set_source_clk(HW, I2C_CLK_SRC_XTAL);
    i2c_hal_clk_config_t clk = {};
    i2c_ll_master_cal_bus_clk(XTAL_HZ, Config::OLED_I2C_HZ, &clk);
    i2c_ll_master_set_bus_timing(HW, &clk);
    // The calculated timeout is ~10 SCL periods; a transaction paused on an
    // END command (SCL held low while the FIFO refill interrupt is pending)
    // would trip it whenever that ISR is delayed. Real hangs are caught by
    // the slot logic (abort after a whole slot), so allow 2 ms here.
    i2c_ll_set_tout(HW, static_cast<int>(i2c_ll_calculate_timeout_us_to_reg_val(XTAL_HZ, 2000)));
    i2c_ll_master_set_filter(HW, 7);
    i2c_ll_update(HW);

    i2c_ll_disable_intr_mask(HW, I2C_LL_INTR_MASK);
    i2c_ll_clear_intr_mask(HW, I2C_LL_INTR_MASK);
    // Same priority level as the timer interrupt: the two ISRs never nest,
    // so they can share the job state without locks.
    if (esp_intr_alloc(ETS_I2C_EXT0_INTR_SOURCE, ESP_INTR_FLAG_LEVEL1, i2cIsr, this, &_i2cIntr) != ESP_OK) {
        return false;
    }
    i2c_ll_master_enable_tx_it(HW);

    // Nominal byte time (8 data bits + ACK). Refined from real transfers in
    // onI2cInterrupt(), which also captures pull-up rise time and ISR latency.
    _byteNs = static_cast<uint32_t>(9000000000ULL / Config::OLED_I2C_HZ);
    return true;
}

bool IoScheduler::begin() {
    if (_timer != nullptr) return true;
    configurePins();
    if (!configureI2c()) return false;

    gptimer_config_t cfg = {};
    cfg.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    cfg.direction = GPTIMER_COUNT_UP;
    cfg.resolution_hz = 1000000; // 1 count = 1 us
    cfg.intr_priority = 1;
    if (gptimer_new_timer(&cfg, &_timer) != ESP_OK) {
        _timer = nullptr;
        return false;
    }
    gptimer_event_callbacks_t cbs = {};
    cbs.on_alarm = timerCallback;
    gptimer_register_event_callbacks(_timer, &cbs, this);
    gptimer_enable(_timer);

    _phase = PHASE_SLOT_START;
    _slotStart = Config::SCAN_PERIOD_US;
    _windowEnd = 0;
    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = _slotStart;
    gptimer_set_alarm_action(_timer, &alarm);
    gptimer_start(_timer);
    _lastSlotSeenMs = millis();
    return true;
}

// ---------------------------------------------------------------------------
// Pin handover
// ---------------------------------------------------------------------------

void IRAM_ATTR IoScheduler::pinsToGpio() {
    // GPIO latch = released first: the switch itself makes no edge (the idle
    // bus is high, and so is the latch).
    GPIO.out_w1ts.val = _sdaMask | _sclMask;
    GPIO.func_out_sel_cfg[Config::OLED_PIN_SCL].val = _sclGpioOut;
    GPIO.func_out_sel_cfg[Config::OLED_PIN_SDA].val = _sdaGpioOut;
    // The controller must not see the scan toggling as bus traffic.
    GPIO.func_in_sel_cfg[I2CEXT0_SCL_IN_IDX].val = _constOneIn;
    GPIO.func_in_sel_cfg[I2CEXT0_SDA_IN_IDX].val = _constOneIn;
    _pinsAreI2c = false;
}

void IRAM_ATTR IoScheduler::pinsToI2c() {
    GPIO.func_in_sel_cfg[I2CEXT0_SCL_IN_IDX].val = _sclI2cIn;
    GPIO.func_in_sel_cfg[I2CEXT0_SDA_IN_IDX].val = _sdaI2cIn;
    GPIO.func_out_sel_cfg[Config::OLED_PIN_SCL].val = _sclI2cOut;
    GPIO.func_out_sel_cfg[Config::OLED_PIN_SDA].val = _sdaI2cOut;
    _pinsAreI2c = true;
}

// Pins in GPIO mode, both released. Flush a slave left mid-byte (unplug,
// reset, aborted transfer): 9 SCL clocks, then a clean STOP.
void IRAM_ATTR IoScheduler::busRecoverGpio() {
    GPIO.out_w1ts.val = _sdaMask;
    for (uint8_t i = 0; i < 9; ++i) {
        GPIO.out_w1tc.val = _sclMask;
        esp_rom_delay_us(2);
        GPIO.out_w1ts.val = _sclMask;
        esp_rom_delay_us(2);
    }
    GPIO.out_w1tc.val = _sclMask; // SCL low first ...
    esp_rom_delay_us(2);
    GPIO.out_w1tc.val = _sdaMask; // ... so SDA falling is not a START
    esp_rom_delay_us(2);
    GPIO.out_w1ts.val = _sclMask;
    esp_rom_delay_us(2);
    GPIO.out_w1ts.val = _sdaMask; // SDA rising while SCL high = STOP
    esp_rom_delay_us(2);
}

// ---------------------------------------------------------------------------
// Timer ISR: slot start, row stepping, handback
// ---------------------------------------------------------------------------

void IRAM_ATTR IoScheduler::armAlarm(gptimer_handle_t timer, uint64_t target, uint64_t now) {
    if (target < now + MIN_ALARM_LEAD_US) target = now + MIN_ALARM_LEAD_US;
    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = target;
    gptimer_set_alarm_action(timer, &alarm);
}

bool IRAM_ATTR IoScheduler::onTimerAlarm(gptimer_handle_t timer) {
    uint64_t now = 0;
    gptimer_get_raw_count(timer, &now);

    if (_phase == PHASE_SLOT_START) {
        if (_jobState == JOB_ACTIVE) {
            // A display transaction is still on the wire: never cut it short,
            // just start the scan a little later (the slack is ~1 ms anyway).
            if (now > _windowEnd + Config::SCAN_PERIOD_US) {
                failTransaction(true); // hung for a whole slot: kill it
            } else {
                ++_stats.scanDelays;
                armAlarm(timer, now + SCAN_RETRY_US, now);
                return false;
            }
        }
        if (now > _slotStart + Config::SCAN_PERIOD_US / 2) {
            ++_stats.slotOverruns;
            _slotStart = now; // re-anchor the grid instead of bursting
        }
        _scanStart = now;

        pinsToGpio();
        if (_recoverBus) {
            _recoverBus = false;
            busRecoverGpio();
            ++_stats.busRecoveries;
        }
        // All rows inactive: SCL (row 4) falls before SDA (row 3).
        GPIO.out_w1tc.val = _sclMask;
        GPIO.out_w1tc.val = _sdaMask;
        for (uint8_t row = 0; row < Config::ROWS; ++row) GPIO.out_w1tc.val = _rowMask[row];

        _scanBits = 0;
        GPIO.out_w1ts.val = _rowMask[0];
        _phase = 1;
        gptimer_get_raw_count(timer, &now);
        armAlarm(timer, now + Config::ROW_SETTLE_US, now);
        return false;
    }

    // Row (_phase - 1) has settled: sample its columns.
    const uint8_t row = _phase - 1;
    const uint32_t in = GPIO.in.val;
    for (uint8_t col = 0; col < Config::COLS; ++col) {
        if (((in >> _colPin[col]) & 1U) == Config::MATRIX_PRESSED_LEVEL) {
            _scanBits |= 1ULL << (row * Config::COLS + col);
        }
    }
    // Deactivate before activating the next row: when row 3 (SDA) falls,
    // row 4 (SCL) is still low, so no START can form.
    GPIO.out_w1tc.val = _rowMask[row];
    if (_phase < Config::ROWS) {
        GPIO.out_w1ts.val = _rowMask[_phase];
        _phase = _phase + 1;
        armAlarm(timer, now + Config::ROW_SETTLE_US, now);
        return false;
    }

    // Scan complete: queue the sample for the main loop.
    const uint8_t head = _ringHead;
    const uint8_t nextHead = static_cast<uint8_t>((head + 1) & (RING_SIZE - 1));
    if (nextHead == _ringTail) {
        ++_stats.sampleDrops;
    } else {
        _ring[head].ms = static_cast<uint32_t>(esp_timer_get_time() / 1000);
        _ring[head].pressed = _scanBits;
        compilerBarrier();
        _ringHead = nextHead;
    }

    // Release the bus (SDA, then SCL: no START, no STOP) and wait for the
    // pull-ups before the controller takes the pins back.
    GPIO.out_w1ts.val = _sdaMask;
    GPIO.out_w1ts.val = _sclMask;
    const uint32_t both = _sdaMask | _sclMask;
    for (uint8_t i = 0; i < 20 && (GPIO.in.val & both) != both; ++i) esp_rom_delay_us(1);
    pinsToI2c();

    gptimer_get_raw_count(timer, &now);
    const uint32_t scanUs = static_cast<uint32_t>(now - _scanStart);
    _stats.scanUsLast = scanUs;
    if (scanUs > _stats.scanUsMax) _stats.scanUsMax = scanUs;
    ++_stats.slots;

    _phase = PHASE_SLOT_START;
    _slotStart += Config::SCAN_PERIOD_US;
    _windowEnd = _slotStart - Config::I2C_SLOT_GUARD_US;
    tryStartTransaction(now);

    BaseType_t woken = pdFALSE;
    _ledAccumulator += Config::LED_SUBFRAME_HZ;
    if (_ledAccumulator >= 1000000UL / Config::SCAN_PERIOD_US) {
        _ledAccumulator -= 1000000UL / Config::SCAN_PERIOD_US;
        ++_stats.ledTicks;
        if (_ledTask != nullptr) vTaskNotifyGiveFromISR(_ledTask, &woken);
    }

    armAlarm(timer, _slotStart, now);
    return woken == pdTRUE;
}

// ---------------------------------------------------------------------------
// I2C engine (runs inside the I2C window of each slot)
// ---------------------------------------------------------------------------

uint8_t IRAM_ATTR IoScheduler::streamByte(uint16_t position) const {
    if (position == 0) return static_cast<uint8_t>(Config::OLED_I2C_ADDR << 1); // write
    if (position == 1) return _seg[_segIndex].control;
    return _seg[_segIndex].data[_segOffset + position - 2];
}

void IRAM_ATTR IoScheduler::loadFifo(bool first) {
    uint8_t buffer[SOC_I2C_FIFO_LEN];
    uint8_t count = 0;
    while (count < SOC_I2C_FIFO_LEN && _txnLoaded < _txnTotal) {
        buffer[count++] = streamByte(_txnLoaded);
        _txnLoaded = _txnLoaded + 1;
    }
    i2c_ll_write_txfifo(HW, buffer, count);

    int index = 0;
    i2c_ll_hw_cmd_t cmd;
    if (first) {
        cmd.val = 0;
        cmd.op_code = I2C_LL_CMD_RESTART;
        i2c_ll_master_write_cmd_reg(HW, cmd, index++);
    }
    cmd.val = 0;
    cmd.op_code = I2C_LL_CMD_WRITE;
    cmd.byte_num = count;
    cmd.ack_en = 1;  // a missing ACK raises the NACK interrupt
    cmd.ack_exp = 0;
    i2c_ll_master_write_cmd_reg(HW, cmd, index++);
    // END pauses the controller (SCL held low) until the FIFO is refilled
    // from the END_DETECT interrupt; STOP finishes the transaction.
    cmd.val = 0;
    cmd.op_code = _txnLoaded >= _txnTotal ? I2C_LL_CMD_STOP : I2C_LL_CMD_END;
    i2c_ll_master_write_cmd_reg(HW, cmd, index);
    i2c_ll_update(HW);
    i2c_ll_start_trans(HW);
}

void IRAM_ATTR IoScheduler::tryStartTransaction(uint64_t now) {
    if (_jobState != JOB_PENDING || !_pinsAreI2c) return;
    while (_segIndex < _segCount && _segOffset >= _seg[_segIndex].length) {
        ++_segIndex;
        _segOffset = 0;
    }
    if (_segIndex >= _segCount) {
        _result = I2C_RESULT_OK;
        compilerBarrier();
        _jobState = JOB_IDLE;
        return;
    }
    if (now + TXN_OVERHEAD_US >= _windowEnd) return; // window closed: next slot
    const uint32_t budgetNs = static_cast<uint32_t>(_windowEnd - now - TXN_OVERHEAD_US) * 1000U;
    const uint32_t maxStream = budgetNs / _byteNs;
    if (maxStream <= 2) return;
    const uint32_t maxData = maxStream - 2; // minus address + control byte

    const I2cSegment &seg = _seg[_segIndex];
    const uint32_t remaining = seg.length - _segOffset;
    uint32_t count;
    if (!seg.splittable) {
        if (remaining > maxData) return; // commands go out whole, next window
        count = remaining;
    } else {
        count = remaining < maxData ? remaining : maxData;
        if (count < remaining && count < MIN_SPLIT_BYTES) return;
    }
    _txnData = static_cast<uint16_t>(count);
    _txnTotal = static_cast<uint16_t>(count + 2);
    _txnLoaded = 0;
    _txnStart = now;
    _jobState = JOB_ACTIVE;
    loadFifo(true);
}

void IRAM_ATTR IoScheduler::failTransaction(bool abort) {
    HW->ctr.fsm_rst = 1;
    i2c_ll_txfifo_rst(HW);
    i2c_ll_rxfifo_rst(HW);
    HW->int_clr.val = I2C_LL_INTR_MASK;
    i2c_ll_update(HW);
    if (abort) ++_stats.i2cAborts;
    else ++_stats.i2cErrors;
    _recoverBus = true; // 9 clocks + STOP at the next slot start
    _result = I2C_RESULT_ERROR;
    compilerBarrier();
    _jobState = JOB_IDLE;
}

void IRAM_ATTR IoScheduler::onI2cInterrupt() {
    const uint32_t status = HW->int_status.val;
    HW->int_clr.val = status;
    if (_jobState != JOB_ACTIVE) return;

    if (status & I2C_ERROR_INTR) {
        failTransaction(false);
        return;
    }
    if (status & I2C_LL_INTR_END_DETECT) {
        loadFifo(false);
        return;
    }
    if (status & I2C_LL_INTR_MST_COMPLETE) {
        uint64_t now = 0;
        gptimer_get_raw_count(_timer, &now);
        ++_stats.i2cTransactions;
        _stats.i2cBytes += _txnTotal;

        // Learn the real byte time (pull-up rise time stretches SCL, FIFO
        // refills add latency) so the slot budget stays honest.
        const uint32_t elapsedNs = static_cast<uint32_t>(now - _txnStart) * 1000U;
        if (_txnTotal >= 16 && elapsedNs > TXN_OVERHEAD_US * 1000U) {
            const uint32_t nominal = static_cast<uint32_t>(9000000000ULL / Config::OLED_I2C_HZ);
            uint32_t measured = (elapsedNs - TXN_OVERHEAD_US * 1000U) / _txnTotal;
            if (measured < nominal) measured = nominal;
            if (measured > nominal * 4) measured = nominal * 4;
            _byteNs = (_byteNs * 3 + measured) / 4;
        }

        _segOffset = static_cast<uint16_t>(_segOffset + _txnData);
        _jobState = JOB_PENDING;
        tryStartTransaction(now); // chain while the window lasts
    }
}

// ---------------------------------------------------------------------------
// Main-loop side
// ---------------------------------------------------------------------------

bool IoScheduler::popSample(MatrixSample &out) {
    const uint8_t tail = _ringTail;
    if (tail == _ringHead) return false;
    compilerBarrier();
    out = _ring[tail];
    compilerBarrier();
    _ringTail = static_cast<uint8_t>((tail + 1) & (RING_SIZE - 1));
    return true;
}

bool IoScheduler::i2cSubmit(const I2cSegment *segments, uint8_t count) {
    if (_jobState != JOB_IDLE || count == 0 || count > MAX_SEGMENTS) return false;
    for (uint8_t i = 0; i < count; ++i) _seg[i] = segments[i];
    _segCount = count;
    _segIndex = 0;
    _segOffset = 0;
    _result = I2C_RESULT_NONE;
    compilerBarrier();
    _jobState = JOB_PENDING; // picked up by the next I2C window
    return true;
}

I2cResult IoScheduler::i2cTakeResult() {
    const uint8_t result = _result;
    _result = I2C_RESULT_NONE;
    return static_cast<I2cResult>(result);
}

void IoScheduler::service(uint32_t nowMs) {
    if (_timer == nullptr) return;
    const uint32_t slots = _stats.slots;
    if (slots != _lastSlotCount) {
        _lastSlotCount = slots;
        _lastSlotSeenMs = nowMs;
        return;
    }
    if (static_cast<uint32_t>(nowMs - _lastSlotSeenMs) < WATCHDOG_MS) return;

    // No slot completed for WATCHDOG_MS (e.g. an alarm armed in the past
    // after a long flash write): restart the slot grid.
    portENTER_CRITICAL(&g_mux);
    uint64_t now = 0;
    gptimer_get_raw_count(_timer, &now);
    _phase = PHASE_SLOT_START;
    _slotStart = now + 100;
    armAlarm(_timer, _slotStart, now);
    ++_stats.watchdogKicks;
    portEXIT_CRITICAL(&g_mux);
    _lastSlotSeenMs = nowMs;
}

IoStats IoScheduler::stats() const {
    portENTER_CRITICAL(&g_mux);
    const IoStats copy = _stats;
    portEXIT_CRITICAL(&g_mux);
    return copy;
}

void IoScheduler::resetStats() {
    portENTER_CRITICAL(&g_mux);
    _stats = IoStats{};
    portEXIT_CRITICAL(&g_mux);
    _lastSlotCount = 0;
}

uint32_t IoScheduler::byteTimeNs() const {
    return _byteNs;
}
