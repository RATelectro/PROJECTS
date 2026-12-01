# Real-time I/O timing (firmware 3.1)

## 1. Requirement (enhanced prompt)

The keyboard runs three fast I/O processes on a single-core ESP32-C3. They must
be hardware-accelerated and deterministically timed, with the CPU only
sequencing them:

1. **Matrix scan, 1 kHz.** 7 rows × 5 columns, with debounce timing that does not
   depend on main-loop jitter.
2. **SSD1306 display, up to 50 fps, over the hardware I2C controller at 1 MHz.**
   GPIO7 (SCL) and GPIO8 (SDA) are also matrix rows 4 and 3. The I2C controller
   is initialised once. Between transfers the pins switch between I2C and GPIO
   with direct GPIO-matrix register writes, without Arduino `pinMode()`. A
   transfer must never be cut by a scan, and a scan must never run while a
   transfer is on the wire. One full frame (1 KB) is spread over the I2C gaps
   of several scan slots. The C3 I2C has no DMA, so the transfer runs on
   interrupts: the FIFO is refilled from the ISR. The existing rule still
   holds: SCL falls before SDA, and there is never a spurious START. Unplugging
   or power-cycling the panel must recover automatically.
3. **WS2812 strip (35 LEDs) over SPI with GDMA.**
   - Animations are processed (rendered) at 100 fps, with a run-time option of
     50 fps.
   - The strip is refreshed at 400 Hz with temporal dithering that is locked to
     each processed frame: 4 subframes, or 2 extra bits, at 100 fps; 8
     subframes, or 3 extra bits, at 50 fps. Low brightness levels and fades no
     longer step visibly.
   - Global brightness and colour correction are applied before dithering, in
     8.8 fixed point.
   - Rate and dithering are selectable from the CLI, the OLED menu and the
     configurator, and are stored in NVS.

Also required: diagnostics that prove the timing on real hardware (`RT STATUS`),
no change to the existing settings blobs or wire formats, and a timing diagram.

## 2. Design

One 1 MHz hardware timer (gptimer) defines **1 ms slots**. Everything is
anchored to that grid (`src/hw/IoScheduler.*`).

| t in slot | who | what |
|---|---|---|
| 0 | timer ISR | If an I2C transaction is still running, retry every 20 µs (never cut it). Switch GPIO7/8 to GPIO (latch high first, so there is no edge). Tie the I2C controller inputs to constant 1. Pending bus recovery runs here: 9 clocks + STOP. Rows low (SCL before SDA). Row 0 high. |
| +30 µs × 7 | timer ISR | Sample the columns of the settled row, then deactivate it before activating the next row. The settle wait is a timer alarm, not a busy loop. |
| ≈215 µs | timer ISR | Queue the 35-bit sample with a ms timestamp. Release SDA, then SCL. Wait for the pull-ups. Switch the pins back to I2C. Start the next display transaction. Every 2nd/3rd slot, notify the LED task (400 Hz on average). |
| ≈215 → 940 µs | I2C HW + I2C ISR | START, addr, control, data… STOP. The FIFO (32 bytes) is refilled on END_DETECT. Transactions chain while they fit before `slot end − 60 µs`. The byte time is learned from real transfers, so the budget stays honest. |
| 940 → 1000 µs | (guard) | Absorbs ISR latency. If a transaction overruns anyway, the next slot's scan waits for it. |

**Display.** The UI draws into `_buffer`. Every 20 ms, `Display.update()`:

- diffs `_buffer` against `_shadow` (what the panel holds), page by page;
- copies the changed page range into `_shadow`;
- submits one job: a 6-byte column/page window command plus a splittable data
  segment.

The transfer reads only `_shadow`, so frames never tear. Static screens cost no
bus time, and every page is resent once every 2 s to heal glitches. A full
frame is about 1032 bytes. At ≈76 bytes per slot (1 MHz) that is about 14 slots
(14 ms), so it fits the 20 ms frame period.

**LEDs.** The ledout task (priority 5) has two subframe clocks:

- **MAX (default):** free-running. Two DMA buffers alternate: one is on the
  wire while the next subframe is built. Each transfer is 420 data bytes
  (4 SPI bits per WS2812 bit at 3.2 MHz, 1.05 ms) plus a 300 µs low reset
  plus, with `LED JITTER 1`, a random 0–120 µs extension. That gives about
  740 evenly spaced subframes per second, with 8 subframes per 100 fps frame
  (16 at 50 fps).
- **GRID:** woken by the scheduler's 400 Hz tick (2/3 ms apart), with 4 or 8
  subframes per frame. Unchanged subframes are skipped, with a forced refresh
  every 100 ms.
- **Frame boundary** (first subframe of each frame): the task latches the
  newest published frame and asks the main loop to render the next one, so
  rendering is locked to the output.
- **Dithering:** each channel keeps 8.8 precision and is rounded to `bits`
  fractional bits. A fraction q/2^bits lights the channel one level higher in
  q of every 2^bits subframes, in bit-reversed order with a per-channel phase.
  The slowest flicker component is therefore subframe rate / 2^bits. Auto
  picks the most bits that keep it at 150 Hz or above: 2 bits (≈185 Hz) at
  MAX, 1 bit (200 Hz) at GRID.

**Matrix.** The ISR only samples. `MatrixScanner::update()` debounces the
queued samples using each sample's own timestamp (64-sample ring, so the main
loop may stall for up to 64 ms without losing samples).

## 3. Budgets (estimates; check with `RT STATUS`)

| item | cost |
|---|---|
| Scan window | 7 × 30 µs + ISR overhead ≈ 215–230 µs per slot (≈ +60 µs in a slot that runs a bus recovery) |
| I2C window | ≈ 710 µs per slot → ≈ 76 bytes at 1 MHz (fewer if `byte_ns` > 9000) |
| Full OLED frame | ≈ 14 slots. At 50 fps, a full-screen animation uses ≈ 70 % of the I2C time; a static menu uses ≈ 0 % |
| LED wire time | 1.02 ms per subframe; at 400 Hz the SPI is busy ≈ 41 % of the time (DMA, no CPU) |
| CPU, timer ISRs | 8 per slot × 3–5 µs ≈ 3–4 % |
| CPU, I2C ISRs | ≈ 3 per slot × 2 µs ≈ 0.6 % |
| CPU, ledout task | 400 Hz × ≈ 20–30 µs ≈ 1 % |
| CPU, LED render | 100 Hz × render time (main loop) |

## 4. Checking it on the device

1. Run `RT RESET`, wait 10 s, then run `RT STATUS`.
2. Compare the readings with these expected values:

| counter | expected |
|---|---|
| `slots` | ≈ 10000 |
| `scan_us` | ≈ 215–235 |
| `led_ticks` | ≈ 4000 |
| `led_subframes` | ≈ 4000 |
| `wd_kicks` | 0 |
| `overruns` | 0 |
| `sample_drops` | 0 |
| `i2c_err` | 0 with the panel connected |
| `oled` | `online` |
| `byte_ns` | 9000 is ideal at 1 MHz. Values above 13000 mean slow pull-up edges: consider stronger pull-ups or 400 kHz (`OLED_I2C_HZ`) |

3. Check `scan_delays`: it should stay small. It counts how often a transaction
   ran past the guard.
4. To see the dithering, set `LED BRIGHTNESS 4` and `LED EFFECT BREATHE`, then
   compare `LED DITHER 0` with `LED DITHER 1`, and `LED RATE 100` with
   `LED RATE 50`.
5. Unplug and replug the OLED while the keyboard runs. It should come back
   within about 0.5 s. `bus_recover` and `i2c_err` increase while it is
   unplugged.

## 5. Notes and suggestions

- **Faster scan, more I2C time.** Most of the 30 µs settle is a column
  discharging through the internal ≈45 kΩ pull-down, and rows 3 and 4 rising
  through the OLED pull-ups. Two changes would make a settle of 8–10 µs safe,
  giving about 20 % more I2C time per slot: briefly driving the columns low
  between rows, and driving rows 3 and 4 push-pull high during the scan window.
  Both need a test on the hardware.
- **I2C at 1 MHz** needs fast edges. Held keys on rows 3 and 4 load SDA and SCL
  through the column pull-downs: five keys on row 3 is about 9 kΩ to ground.
  Watch `byte_ns` and `i2c_err` while holding many keys on those rows.
- **WS2812 PWM beating.** The WS2812B-2020 runs its own PWM at about 2 kHz
  (clones about 1.5 kHz) on an uncalibrated oscillator, and a new value takes
  effect mid PWM cycle. Subframes therefore beat with each LED's PWM, which
  shows as a slow shimmer at a different speed on every LED. `LED JITTER 1`
  randomises the subframe timing, so the beat becomes fine noise.
- **Dither bits vs flicker.** Each extra bit halves the slowest flicker
  component: at MAX, 2 bits is about 185 Hz, 3 bits about 92 Hz, 4 bits
  about 46 Hz. The darkest levels (a 0↔1 toggle is 100 % modulation) can be
  excluded with `LED DITHERMIN`.
- **Gamma.** The 8.8 pipeline makes a real perceptual gamma curve practical,
  because low levels keep fractional precision instead of collapsing to 0/1.
  It is worth adding as an option.
- **Flash writes.** NVS saves pause the scan, the I2C and the LED clock for
  their duration (cache disabled; these interrupts are not IRAM-safe in the
  Arduino build). A key held during a save is seen right after it. A stalled
  timer is re-armed by `IoSched.service()` within 50 ms.
- **Key latency** is now about 1 ms sampling + 5 ms debounce + main-loop
  pickup (≤ 1–2 ms). Eager debounce would remove the 5 ms from presses:
  report on the first edge, then lock out for 5 ms.
