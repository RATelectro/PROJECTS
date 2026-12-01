# MultiKey ESP32-C3 Keyboard: compressed project context (as of 2026-11-28)

Compressed history for continuing in a new chat. It supersedes the older
`CHAT_CONTEXT_EXPORT.md` in the project root: everything from that file that is
still true is folded in here. Source code is not included; read it from the
project folder.

## 0. Where things are

- **Project root:** `C:\Users\ga\Desktop\CODE\`. It moved from `D:\CODE`, which no
  longer exists.
- **Firmware:** `MultiKey_ESP32C3_USB_CDC_MATRIX_POLARITY\`, an Arduino sketch.
  It is the only copy that is maintained.
- **Configurator web app:** `ESP32keyCfg\`. Runs in the browser over WebSerial
  (USB CDC). `test/harness.html` is a copy of `index.html`, so keep both in
  sync.
- **Other folders:**
  - `MultiKey_ESP32C3_AnimationFix\` is the reference that the animation pool
    was ported from. It is outdated now.
  - `MenuNavTest\` and `SSD1306_I2C_Test\` are old diagnostic sketches and are
    no longer needed.
- **Building:**
  - The user compiles and flashes with Arduino IDE. During this session the
    `C:\Program Files\Arduino IDE` folder became empty, so `arduino-cli` was not
    available.
  - The ESP32 core 3.3.12 (IDF 5.5) is still installed in
    `C:\Users\ga\AppData\Local\Arduino15\packages\esp32`.
  - The assistant syntax-checked every translation unit with the core's
    `riscv32-esp-elf-g++` and the cached `compile_commands.json`. That ran the
    compiler in `-fsyntax-only` mode with real flags, and all files passed. The
    final link was not checked.
  - Arduino board settings: ESP32C3 Dev Module, USB CDC On Boot = Enabled; the
    assistant's test builds used the Huge APP partition scheme.
- **Firmware version:** 3.1.0.
- **Hardware status:** none of this session's changes have been confirmed on
  the device yet. The user said they will test everything themselves.

## 1. Hardware (unchanged)

- **MCU:** ESP32-C3 Super Mini. It has a single core. UART0 pins are used by the
  matrix, so USB CDC On Boot is required.
- **Key matrix:** 7 rows × 5 columns with a diode per key.
  - `ROW_PINS = {20, 10, 9, 8, 7, 6, 5}`, driven active HIGH.
  - `COL_PINS = {21, 0, 1, 4, 3}`, INPUT_PULLDOWN.
  - The column series resistors are 1.5 kΩ. The original 6.8 kΩ broke rows 3/4.
    That was a hardware fault and has already been fixed.
- **OLED:** SSD1306 128×64 clone on I2C address 0x3C.
  - SDA is GPIO8 (row 3) and SCL is GPIO7 (row 4). Both are shared with the
    matrix rows.
  - The panel is two-coloured. It is mounted with the yellow band at the bottom
    and the firmware rotates the image 180°. After rotation, **the yellow band
    is the bottom 8 px (y 56–63)**, which is used for the hint bar.
  - The 1 px gap between the colour regions is normal for this panel.
- **LEDs:** 35 × WS2812B-2020 (mini) on GPIO2.
  - The LED index for a key is `(ROWS-1-row) + col*ROWS`.
  - From the datasheet: internal PWM about 2 kHz (clones about 1.5 kHz),
    T0H 220–380 ns, reset longer than 280 µs.
- **Radio:** BLE HID (NimBLE) plus a USB CDC command line.

## 2. Key numbering (always use this with the user)

- "Picture" keys 1–35 run left to right, top to bottom over 7 columns × 5 rows.
  - Firmware index for picture key N: `((N-1)%7)*5 + (N-1)/7`.
  - Picture key for firmware index i: `(i%5)*7 + i/5 + 1`.
  - Picture column = `i / 5`, picture row = `i % 5`.
- **Nav keys:** picture 11/17/19/25/18 are up/left/right/down/enter, which are
  firmware 16/12/22/18/17.
  - `oledNavKeys` is stored in the order `[up, RIGHT, LEFT, down, enter]`, so
    index 1 is RIGHT (key 12) and index 2 is LEFT (key 22).
- **Boot-menu corner keys:** picture 1/7/29/35, which are firmware 0/30/4/34.
- The OLED and the web app show keys as "#N" in picture numbering.

## 3. Architecture after this session

### 3.1 Real-time I/O scheduler (`src/hw/IoScheduler.*`)

- One 1 MHz gptimer divides time into 1 ms slots. Everything is in ISRs and
  register-level code.
- **Slot start:**
  - If an I2C transaction is still running, the scan is retried every 20 µs; a
    transaction is never cut.
  - GPIO7/8 are switched from the I2C controller to plain GPIO with captured
    GPIO-matrix words. The controller's inputs are tied to constant 1.
  - If a bus recovery is pending, it runs here (9 clocks + STOP).
  - All rows go low, **SCL before SDA**: a falling SDA while SCL is high would be
    a START, which wedges the panel. Row 0 is then driven high.
- **Row stepping:** each row is held for 7 × `ROW_SETTLE_US` (30 µs), and the
  wait is a timer alarm. Each row's columns are read with `GPIO.in`, and a row is
  deactivated before the next one is activated.
- **After the scan:**
  - The 35-bit sample and its ms timestamp go into a 64-entry ring buffer.
  - The bus is released (SDA, then SCL) and the pins go back to I2C.
  - Display transactions run until slot end − `I2C_SLOT_GUARD_US` (60).
  - An accumulator notifies the LED task at 400 Hz (every 2nd/3rd slot).
- **I2C engine:**
  - LL registers at `OLED_I2C_HZ` = 1 MHz.
  - Each transaction is START, addr, control, data, STOP. The 32-byte FIFO is
    refilled on the END_DETECT interrupt.
  - The byte time is learned from real transfers and used to budget each slot.
  - The timeout is 2 ms. NACK, timeout or abort fail the job and schedule a bus
    recovery.
- **Jobs:** up to 4 segments, `{control byte, data, len, splittable}`.
- **Watchdog:** `IoSched.service()` in the main loop re-arms the timer if no slot
  has run for 50 ms.
- **Diagnostics:** `RT STATUS` / `RT RESET`.

### 3.2 Matrix (`MatrixScanner.cpp`)

- Pops the ISR samples and debounces with each sample's own timestamp (5 ms).
- Reports at most one transition per key per `update()`.

### 3.3 Display (`src/display/Ssd1306.*`)

- Uses the scheduler's hardware I2C; the old bit-bang driver is gone.
- Double buffered: the UI draws into `_buffer` and the transfer reads `_shadow`.
- Frames are capped at 50 fps. Only the changed page range is sent, and a full
  refresh goes out every 2 s.
- Uses horizontal addressing with a column/page window.
- **Reconnect:** after 3 failed jobs the panel is marked offline, and the init
  plus a GDDRAM clear is retried every 500 ms.
- **UI glyphs:** codes \x01–\x07 (`GLYPH_UP/DOWN/LEFT/RIGHT/ENTER/UPDOWN/LEFTRIGHT`).
  Always concatenate them as separate string literals, because `"\x01B"` would
  parse as one hex escape.

### 3.4 LED output (`src/led/LedOutput.*`)

- **Transport:** SPI2 + GDMA. Each WS2812 bit is 4 SPI bits at 3.2 MHz
  (1000 = 0, 1100 = 1, 1.25 µs per bit, inside the datasheet timings).
  35 LEDs = 420 bytes ≈ 1.05 ms.
- **Pipeline:**
  - `publish()` applies global brightness and TypicalLEDStrip colour correction
    in 8.8 fixed point.
  - The LED task (priority 5) builds subframes and latches the next frame at
    frame boundaries, then asks the loop to render the next one. Rendering is
    therefore locked to the output.
- **Clocks:**
  - `MAX` (default): free-running double-buffered DMA. Each transfer is followed
    by a 300 µs reset plus optional random jitter of 0–120 µs. That gives about
    740 Hz, with 8 subframes per 100 fps frame or 16 per 50 fps frame.
  - `GRID`: the 400 Hz scheduler tick, with 4 or 8 subframes. Unchanged
    subframes are skipped, with a forced refresh every 100 ms.
- **Dithering:**
  - Each frame is ordered (bit-reversed ranks) with a per-channel phase.
  - `bits` sets the fractional bits: 0 = auto, which keeps the slowest flicker
    at 150 Hz or above (2 bits at MAX, 1 bit at GRID).
  - `ditherMin` rounds the darkest levels instead of dithering them.
- **Flicker at brightness ≤ 15:** the user reported it.
  - Suspected causes: beating with each LED's own PWM clock, plus 0↔1 dithering
    being a 100% brightness modulation.
  - Mitigations added: jitter, the MAX clock, the dither-bits trade-off and
    `ditherMin`.
  - **Not tested yet.** Ask the user which combination looks best and make it the
    default.
- **Settings:** `LedOutputSettings` (8 bytes, NVS key `ledout`, version 2) holds
  rate, dither, ditherBits, clock, jitter and ditherMin.

### 3.5 LED rendering (`LedController.*`)

- **Animation pool:** 32 events, ported from AnimationFix. Each event has a type,
  key, colour, speed, start time, duration and a random seed.
  - Layer-change flashes are events too.
  - Nothing is allocated on the heap. When the pool is full, the oldest event is
    recycled.
- **Frame:** base effect, then **each event mixed directly onto the frame, oldest
  first**, with the selected mix algorithm. After that come the BLE indicator,
  the backlight floor and the menu/game overlay (drawn on top, never mixed).
- **Mix modes (0–9):**
  - 0 ADD NORM, 1 ADD CLIP, 2 MAX, 3 SCREEN, 4 HUE (old, luma based).
  - 5 HUE BLEND: hues blend along the shorter arc of the colour wheel, weighted
    by brightness × saturation.
  - 6 HUE RAND: a random hue per mixed LED, held while the overlap lasts.
  - 7 INTERFERE: chroma vectors add on the hue wheel, so alike colours reinforce
    and opposite ones cancel.
  - 8 SHIMMER: HUE BLEND with a time-varying hue wobble and sparkle.
  - 9 DIFFERENCE: |a−b| per channel.
- **Keypress animations (0–13):**
  - Existing: OFF, PULSE, SPARKLE, RIPPLE.
  - New: CROSS, RING, FIREWORK, COMET, RAIN, HEARTBEAT, BLOOM, ORBIT, RAINBOW,
    STROBE.
  - Names are in `KEYPRESS_NAMES` (Settings.h). Shapes are drawn in picture
    coordinates in `renderKeypressShape()`.
- **Keypress colour** (`KeypressColorSettings`, NVS key `kpcolor`): BASE, FIXED,
  RANDOM or CYCLE (default, hue step 47 per press).
  - Root cause of the "ripple is always green" report: effects used the global
    colour, which is also the STATIC base colour (0,20,0). The ripples were the
    same green as the base, so mixing showed nothing.
- **Backlight:** it is the *minimum brightness of every key*.
  - Brightness is measured as the largest channel, and the setting is linear.
  - Dark keys show the backlight colour at the floor level. Dimmer keys are
    raised to the floor, blending toward the backlight colour as they get darker.
  - It is off while the LEDs sleep.
- **Frame rate:** set by `LED RATE` (100 or 50 fps).

### 3.6 Storage (`KeymapStore`)

- **Stack fix:** the four ~2 KB `KeymapData` scratch copies (`_candidate`,
  `_verify`, `_stored`, `_migrate`) are now members of `KeymapStore`.
  Previously, `saveLayer()` called from the menu nested three of them on the 8 KB
  loop stack. That overflowed it, and assigning a layer key from the menu froze
  and rebooted the keyboard.
- **NVS blobs:** `ledcfg`, `globals`, presets, `mksl*`, `ledout` (v2),
  `swatch` (8 fixed palettes), `uicfg` (picker LED FX) and `kpcolor`.
- **Fixed wire sizes:** `LedGlobalSettings` (135 B), `GlobalSettings` (24 B) and
  `PresetBlob` (159 B) have fixed sizes in the wire and preset formats. Never
  change them; new settings get their own blobs.

### 3.7 On-device menu (`src/menu/MenuApp.*`, `Menu.h`)

- **Controls:**
  - ◄ back / cancel; ► opens a submenu (shown with a ► arrow) or acts as the
    option while editing (step ×1/10/100, or gamma ranges for brightness).
  - ↵ edits, runs or saves; ▲▼ move or change the value.
  - Holding a key auto-repeats with acceleration (×1, ×4, ×16).
  - Lists stop at their ends while repeating; a fresh press wraps around.
- **Hint bar:** the yellow band shows the controls for the current screen. One
  second in four it shows the long-press tip instead.
- **Toasts:** action results show as inverted toasts for 2.2 s.
- **Confirmations:** removing a layer and loading or overwriting a preset ask
  first, with NO selected by default.
- **Held keys:** a nav key still held across a screen change does nothing until
  it is released. This fixed the colour picker closing as soon as the ENTER that
  opened it was released.
- **Transitions:** a white-on-black 2× icon with the screen name (520 ms), then
  a slide (160 ms). Any press ends the transition and is handled by the new
  screen.
- **Nav keys:** drawn last, on top of everything except games and the boot
  chooser.
- **Key table (EDIT KEYS):**
  - 7×5 cells with labels in the web editor style. Layer keys show as L/S/T plus
    the layer number (hold/switch/toggle), transparent as "..".
  - All four arrows move. The EXIT "key" sits in the yellow band below the table.
  - Pressing a physical key selects it.
  - The KEY TYPE list contains HID KEY, LAYER KEY, TRANSPARENT,
    NONE (DISABLE) and EXIT KEY EDITOR.
  - The HID grid has 6 pages (LETTERS, DIGITS, CONTROL, F-KEYS, MODIFIERS, MISC)
    and the bottom-row buttons <PG, PG> and BACK, followed by the modifier
    checklist with SAVE KEY.
- **Colour picker:**
  - The keys show a palette: colour i on picture key i+1.
  - Types, switched with ►: FIXED (8 swatch palettes editable in the web app),
    GRADIENT (the 16 gradient palettes) and HUES (vivid, soft, dark, greys).
  - Keys:
    - Press a key to select its colour. Pressing the selected key again drops
      the blend.
    - Tap ▲/▼ to step through colours; hold ▲/▼ to change palette.
    - Hold ◄/► to blend toward the neighbouring colour. The amount is shown on
      screen and stays until the key is pressed again.
    - Tap or hold ↵ to pick; tap ◄ to cancel.
  - **LED feedback:**
    - The selected key sweeps darker and brighter (sweep range and period are in
      `UiSettings`).
    - The nav keys show the palette colour under them and only **flash** their
      nav colours every 2 s (`navPulse*` settings).
    - If the selected colour sits under the nav cross, the cross moves to the
      farthest free spot. It returns to the centre on exit.
  - **OLED:** a mini-map of the keys, the hex value and R/G/B bars, or the blend
    amount while blending.
- **Settings screens:**
  - SCREEN → PICKER LED FX holds the `UiSettings` values.
  - LED CFG → GENERAL holds rate, dither, dither bits, dither min level, LED clock
    and LED jitter.
  - LED CFG → KEYPRESS FX holds animation, speed, colour mode, fixed colour and
    cycle step.
  - Colour items show their `#RRGGBB` value. A layer with its own colour has a
    USE GLOBAL COLOUR item.
- **Nav key binding:** binding a key that another direction already uses swaps
  the two.
- **Flows:** after editing a key the menu returns to the key table, not the main
  menu. Layer LED, hold time and layer colour are now saved to NVS.

### 3.8 Serial CLI additions (also documented in SERIAL_PROTOCOL.md)

- `LED MIX <0..9>`
- `LED KEYPRESS <name|0..13>`
- `LED KPCOLOR <BASE|FIXED [r g b]|RANDOM|CYCLE [step]>`
- `LED RATE <100|50>`
- `LED DITHER <0|1>`
- `LED DITHERBITS <0..4>`
- `LED DITHERMIN <0..8>`
- `LED CLOCK <GRID|MAX>`
- `LED JITTER <0|1>`
- `GET SWATCH <0..7>` replies with `OK SWATCH index count name colors=<hex>`
- `SET SWATCH <i> NAME <n>` and `SET SWATCH <i> COLORS <hex*count>` (the CLI
  line buffer is 256 characters, so the hex string is compact)
- `SWATCH RESET`
- `GET UI` and `SET UI <SEL_MIN|SEL_MAX|SEL_MS|NAV_BRIGHT|NAV_HUE|NAV_MS|NAV_EVERY> v`
- `RT STATUS` and `RT RESET`
- `LED STATUS` now also reports rate, dither, dither_bits, dither_min, clock,
  jitter, bits_now, subframes, kp_color, kp_rgb and kp_step.

### 3.9 Web app (ESP32keyCfg)

- Globals tab:
  - Mix mode dropdown with modes 0–9.
  - Rate, dither, dither bits, dither minimum, clock and jitter.
  - Keypress colour mode, fixed colour and cycle step.
  - Backlight relabelled as "minimum key brightness".
  - Colour picker palettes editor: 7×5 colour cells, name, count, hue-wheel and
    fade fill tools, and reset to factory.
  - Picker LED FX fields.
- `protocol.js` `KEYPRESS_ANIMS` has 14 names.
- **Known, pre-existing:** the regex in `protocol.js` `parseLedStatus` doesn't
  match the current `LED STATUS` line. `globals.js` `parseLed` (key=value) works.
- Node isn't installed, so the JS tests were not run.

## 4. Docs in the firmware folder

`README.md`, `SERIAL_PROTOCOL.md`, and **`TIMING.md`**, which covers the
real-time design, budgets, the RT STATUS check procedure and suggestions. The
timing diagram is published as a private artifact named "MultiKey C3 I/O Timing".

## 5. Bugs found and fixed (do not re-diagnose)

1. The 6.8 kΩ column resistors (hardware, fixed earlier).
2. I2C START glitches on hand-back; SCL-before-SDA ordering is still enforced.
3. Stale NVS globals (`GLOBAL_VERSION` was bumped to 2).
4. Menu selection reset; ScreenId/value collisions; LEFT/RIGHT swapped (all from
   earlier sessions).
5. The display never re-initialised. The current driver re-inits every 500 ms
   while offline.
6. Freeze and reboot when assigning a layer key: stack overflow in `KeymapStore`
   (fixed, see 3.6).
7. The HID KEY grid was empty (never filled in or routed). PER-KEY colour opened
   the key editor instead of the picker.
8. The picker closed on the release of the ENTER that opened it (held-key
   suppression added).
9. The old HUE mix made saturated colours dark because it used luma. The new hue
   modes use the largest channel.
10. Ripple always green and not mixing (keypress colour source, see 3.5).
11. Keypress events were mixed on a black scratch plane. They are now mixed
    directly onto the frame, oldest first.

## 6. Open items / next steps

- The user is testing everything on the hardware. Expect bug reports about the
  new menu, the picker, the scheduler (`RT STATUS`: about 1000 slots/s,
  `scan_us` about 215–235, `wd_kicks` 0, `i2c_err` 0) and the LED flicker
  options.
- Pick the default LED flicker settings once the user reports what looks best.
  Possible follow-up: a perceptual gamma curve in the 8.8 pipeline.
- Untested assumptions:
  - What happens when a gptimer alarm is set in the past (the 50 ms watchdog is
    the safety net).
  - The SPI idle level being low.
  - 1 MHz I2C with keys held on rows 3/4.
- Earlier suggestions, not implemented:
  - Faster scan: discharge the columns and drive rows 3/4 push-pull, for a
    settle of about 8–10 µs.
  - Eager debounce.
  - Fix `parseLedStatus` in the web app.

## 7. Working style notes

- The user communicates tersely. Reply plainly, cite file:line, and say exactly
  what to flash and what to watch for.
- Use picture key numbers with the user.
- Line endings are mixed (CRLF and LF) across files. Keep each file's own style
  when patching.
