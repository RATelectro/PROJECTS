#pragma once

#include <Arduino.h>
#include <driver/gptimer.h>
#include <esp_intr_alloc.h>
#include "../../KeyboardConfig.h"

/*
 * Real-time I/O scheduler: matrix scan + hardware-I2C display transport +
 * LED subframe clock, all driven by one hardware timer.
 *
 * The ESP32-C3 has a single core, so "parallel" work means peripherals doing
 * the transfers (I2C FSM + FIFO, SPI + GDMA) while the CPU only sequences them
 * from short interrupts. Time is divided into SCAN_PERIOD_US (1 ms) slots:
 *
 *   0 us        slot start (timer ISR): I2C must be idle; GPIO7/8 are switched
 *               from the I2C controller to plain GPIO with two GPIO-matrix
 *               register writes, rows 4 (SCL) then 3 (SDA) go low, row 0 high
 *   +30 us x 7  row ISRs: sample the columns of the settled row, step to the
 *               next row (the settle wait is a timer alarm, no busy loop)
 *   ~215 us     last row sampled -> sample queued for the main loop, bus
 *               released (SDA, then SCL), pins handed back to I2C, display
 *               transactions streamed until slot end - I2C_SLOT_GUARD_US
 *   every 2/3 slots (400 Hz average) the LED output task is notified
 *
 * Pin ordering rule (from the bit-bang era, still enforced): whenever SDA and
 * SCL are pulled low outside a transaction, SCL falls before SDA; a falling
 * SDA while SCL is high is a START and wedges the clone SSD1306.
 *
 * While the pins are GPIO, the I2C controller's SCL/SDA inputs are tied to
 * constant 1, so it never sees the scan toggling as bus activity.
 */

/* One complete matrix sample: bit (row * COLS + col) set = key closed. */
struct MatrixSample {
    uint32_t ms;
    uint64_t pressed;
};

/*
 * One part of an I2C job. Every transaction is
 *   START, address, control, data..., STOP
 * SSD1306 control bytes: 0x00 = command stream, 0x40 = GDDRAM data stream.
 * Splittable segments (GDDRAM data) are cut into as many transactions as the
 * slot budget needs; the SSD1306 address pointer continues across them.
 */
struct I2cSegment {
    uint8_t control;
    const uint8_t *data; // must stay valid and unchanged until the job ends
    uint16_t length;
    bool splittable;
};

enum I2cResult : uint8_t {
    I2C_RESULT_NONE = 0,
    I2C_RESULT_OK = 1,
    I2C_RESULT_ERROR = 2, // NACK / timeout / abort; the bus is recovered automatically
};

struct IoStats {
    uint32_t slots;           // scan slots completed
    uint32_t scanDelays;      // slot starts postponed because a transaction was still running
    uint32_t slotOverruns;    // slots that started late by more than half a slot
    uint32_t sampleDrops;     // matrix samples dropped (main loop stalled > ring size ms)
    uint32_t i2cTransactions;
    uint32_t i2cBytes;
    uint32_t i2cErrors;
    uint32_t i2cAborts;       // transactions killed because they ran past the next slot
    uint32_t busRecoveries;
    uint32_t ledTicks;
    uint32_t watchdogKicks;   // timer re-armed by service() after a stall
    uint32_t scanUsMax;       // longest slot start -> handback time seen
    uint32_t scanUsLast;
};

class IoScheduler {
public:
    static constexpr uint8_t MAX_SEGMENTS = 4;

    /*
     * Configures rows/cols/OLED pins, the I2C controller and the timer, then
     * starts scanning. Call once, before MatrixScanner/Display/LED begin().
     */
    bool begin();
    bool running() const { return _timer != nullptr; }

    /* Main-loop housekeeping: restarts the slot timer if it ever stops. */
    void service(uint32_t nowMs);

    /* Matrix samples, oldest first. False when the queue is empty. */
    bool popSample(MatrixSample &out);

    /* Display transport (main loop side). One job at a time. */
    bool i2cIdle() const { return _jobState == JOB_IDLE; }
    bool i2cSubmit(const I2cSegment *segments, uint8_t count);
    I2cResult i2cTakeResult();

    /* Task notified (xTaskNotifyGive) at LED_SUBFRAME_HZ. */
    void setLedTask(TaskHandle_t task) { _ledTask = task; }

    IoStats stats() const;
    void resetStats();
    uint32_t byteTimeNs() const; // learned I2C byte time (budgeting)

    /* Interrupt entry points (public only for the C callbacks). */
    bool onTimerAlarm(gptimer_handle_t timer);
    void onI2cInterrupt();

private:
    enum JobState : uint8_t { JOB_IDLE = 0, JOB_PENDING = 1, JOB_ACTIVE = 2 };
    enum Phase : uint8_t { PHASE_SLOT_START = 0 }; // 1..ROWS = row being settled

    void configurePins();
    bool configureI2c();
    void armAlarm(gptimer_handle_t timer, uint64_t target, uint64_t now);
    void pinsToGpio();
    void pinsToI2c();
    void busRecoverGpio();
    void tryStartTransaction(uint64_t now);
    void loadFifo(bool first);
    void failTransaction(bool abort);
    uint8_t streamByte(uint16_t position) const;

    gptimer_handle_t _timer = nullptr;
    intr_handle_t _i2cIntr = nullptr;
    TaskHandle_t _ledTask = nullptr;

    /* GPIO bit masks and captured GPIO-matrix configurations for the handover. */
    uint32_t _rowMask[Config::ROWS] = {};
    uint8_t _colPin[Config::COLS] = {};
    uint32_t _sdaMask = 0;
    uint32_t _sclMask = 0;
    uint32_t _sdaGpioOut = 0, _sclGpioOut = 0; // func_out_sel_cfg: plain GPIO
    uint32_t _sdaI2cOut = 0, _sclI2cOut = 0;   // func_out_sel_cfg: I2C controller
    uint32_t _sdaI2cIn = 0, _sclI2cIn = 0;     // func_in_sel_cfg: pin -> controller
    uint32_t _constOneIn = 0;                  // func_in_sel_cfg: constant 1 -> controller

    /* Slot state (timer ISR). */
    volatile uint8_t _phase = PHASE_SLOT_START;
    volatile bool _pinsAreI2c = false;
    uint64_t _slotStart = 0;      // timer count (us) of the next/current slot start
    uint64_t _scanStart = 0;      // actual start of the running scan
    uint64_t _txnStart = 0;       // start of the transaction in flight
    uint64_t _windowEnd = 0;      // no new I2C transaction may end after this
    uint64_t _scanBits = 0;
    uint32_t _ledAccumulator = 0;
    volatile bool _recoverBus = true; // first window starts with a bus recovery
    uint32_t _lastSlotSeenMs = 0;
    uint32_t _lastSlotCount = 0;

    /* Matrix sample ring (ISR producer, main loop consumer). */
    static constexpr uint8_t RING_SIZE = 64; // power of two
    MatrixSample _ring[RING_SIZE] = {};
    volatile uint8_t _ringHead = 0;
    volatile uint8_t _ringTail = 0;

    /* I2C job (main loop fills it while idle, ISRs run it). */
    I2cSegment _seg[MAX_SEGMENTS] = {};
    uint8_t _segCount = 0;
    uint8_t _segIndex = 0;
    uint16_t _segOffset = 0;
    uint16_t _txnData = 0;   // data bytes in the transaction in flight
    uint16_t _txnTotal = 0;  // address + control + data
    uint16_t _txnLoaded = 0; // bytes already pushed into the TX FIFO
    volatile uint8_t _jobState = JOB_IDLE;
    volatile uint8_t _result = I2C_RESULT_NONE;
    uint32_t _byteNs = 9000; // one byte + ACK on the wire

    IoStats _stats = {}; // written by the ISRs, copied under a lock by stats()
};

extern IoScheduler IoSched;
