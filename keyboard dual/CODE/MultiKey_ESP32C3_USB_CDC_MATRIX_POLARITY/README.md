# MultiKey ESP32-C3 firmware

Matrix 7x5 keyboard firmware (BLE HID + USB CDC config), with addressable
RGB LEDs, an SSD1306 OLED menu system, multi-keyboard grouping and games.

## Layout

All platform modules under `src/` — the Arduino IDE compiles `.cpp` sources in
the sketch's `src/` folder (sources in other subfolders are ignored):

```
MultiKey_ESP32C3_USB_CDC_MATRIX_POLARITY.ino   setup()/loop(), board checks
KeyboardConfig.h/.cpp                          pins, sizes, compile-time flags
KeyAction.h / Keymaps.h/.cpp                   key action model + factory keymaps
KeyNames.h                                     EN/RU display labels for HID usages
MatrixScanner.h/.cpp                           debounce of the ISR matrix samples
Keyboard.h/.cpp                                MultiKey: ties everything together
HidKeyboard.h/.cpp                             BLE HID, runtime 6KRO/NKRO, reports
SerialCli.h/.cpp                               USB CDC command line (protocol v2)
KeymapStore.h/.cpp                             NVS blobs: keymaps v3, LED, globals,
                                               presets, multikey slots
Settings.h                                     packed settings structs + defaults
LedController.h/.cpp                           100/50 fps LED framebuffer engine
src/hw/IoScheduler.h/.cpp                       1 kHz slot timer: matrix scan ISR,
                                                I2C pin handover + interrupt I2C,
                                                400 Hz LED subframe clock (GRID mode)
src/led/LedOutput.h/.cpp                        WS2812 over SPI2+GDMA, ~740 Hz
                                                frame-locked temporal dithering
src/led/Palettes.h/.cpp                         16 palettes, crossfade evaluator
src/display/Ssd1306.h/.cpp                      SSD1306 driver (dirty-page frames
                                                over the scheduler's HW I2C)
src/display/Font4x6.h                           4x6 pixel font
src/display/Icons.h                             12x12 menu icons
src/menu/Menu.h/.cpp(h)                         list widget + input model
src/menu/MenuApp.h/.cpp                         boot chooser, all menus, key editor,
                                                colour picker, value editor, games host
src/multikey/LinkBle.h/.cpp                     master<->slave BLE link, COM port
src/games/Games.h/.cpp                          game interface + registry
src/games/Snake.cpp, LightsOut.cpp, Simon.cpp,  one game per file, each with a
  Pong.cpp, Reaction.cpp, WhackAMole.cpp          compile-time switch
```

## Arduino IDE settings

- Board: ESP32C3 Dev Module; USB CDC On Boot: Enabled.
- USB Mode: *Hardware CDC and JTAG* — USB is the config/flashing port. The
  ESP32-C3 USB Serial/JTAG controller has fixed descriptors and cannot
  enumerate as a custom USB HID keyboard. `USB HID` is therefore only a
  reserved setting on this target; native HID requires an ESP32-S2/S3 port
  or an external USB HID bridge.
- Libraries: FastLED 3.9+, Arduino-ESP32 3.x (BLE stack).

## Compile-time options (KeyboardConfig.h / -D flags)

- `DISPLAY_ROTATE_180` (0/1) — mount the OLED upside down.
- `MULTIKEY_SLOT_COUNT` (6) — preset/multikey config slots. **Everything fits
  with 6 slots** (see flash note below); drop to 1 if you ever need to shrink.
- `GAME_SNAKE`, `GAME_LIGHTS_OUT`, `GAME_SIMON`, `GAME_PONG`,
  `GAME_REACTION`, `GAME_WHACK_A_MOLE` (1/0) — games included.
- `MULTIKEY_ENABLE_USB_HID` (1) — reserved; native USB HID is not available
  on the ESP32-C3 target.
- `MULTIKEY_USE_NKRO` — legacy define; rollover is now a runtime setting.

## OLED display

The SSD1306 (SCL=GPIO7, SDA=GPIO8) shares pins with matrix rows 3/4. The
hardware I2C controller (1 MHz) is initialised once; every 1 ms scan slot
the IoScheduler routes the two pins to plain GPIO for the matrix scan and
back to the controller with GPIO-matrix register writes (no Arduino calls),
then streams display data interrupt-driven in the rest of the slot. Frames
are capped at 50 fps and only changed pages are sent (full refresh every
2 s). See TIMING.md for the full timing design.

Menu controls are the same everywhere: LEFT = back, RIGHT = open a
submenu, ENTER = edit / run / save, UP/DOWN = move or change a value (hold
to go faster; RIGHT while editing a value = step size or gamma ranges). The
SCREEN menu includes OLED brightness (SSD1306 contrast 0..255, default 207),
saved independently in NVS and retained through display reinitialization.
Adjusting it previews the contrast live as UP/DOWN moves (without writing
flash on every step); ENTER saves the level and LEFT restores the previous one.
The SCREEN menu's CORNER HOLD OPEN toggle (stored in the same NVS blob)
allows reopening the menu in keyboard mode — even after EXIT — by holding
all four corner keys for 0.8 s; the held chord is released on the host HID
side before the menu takes over. The
yellow band at the bottom of the panel always shows the hints for the
current screen (one second in four it shows the long-press tip instead);
results of actions flash there briefly, and removing a layer or loading /
overwriting a preset asks for confirmation. A key still held from the
previous screen does nothing until released. The keymap table (EDIT KEYS) uses all four arrows to move
and has an EXIT "key" below its bottom row.

Colour picker: the keyboard shows a palette (8 editable fixed palettes from
the webapp, the 16 gradient palettes, or generated hues; RIGHT switches the
type). Press a key to select its colour; UP/DOWN step through colours; hold
UP/DOWN to change palette; hold LEFT/RIGHT to blend toward the neighbouring
colour (the amount shows on screen, pressing the key again drops it); ENTER
picks, LEFT cancels. The selected key sweeps darker-brighter, the nav keys
show the palette and only flash their nav colours every 2 s, and move to a free corner if they cover the selected colour.

Boot: 1 s rainbow LED sweep → 2 s boot chooser (hold all four RED keys to
open the main menu, otherwise the window expires). The main menu has an EXIT
item; after EXIT it reopens only on reboot (or via the CLI `MENU OPEN`).
Menus use the
nav keys — in schematic picture numbering (cols 1..7 × rows 1..5, keys 1..35
left-to-right top-to-bottom): default 11 up / 17 right / 19 left / 25 down /
18 enter — lit red
at `menuNavBrightness` (direct 0..255, default 128); enter is a different
colour. Internally these are matrix indices 16/12/22/18/17.

## LEDs

The LED matrix is a framebuffer processed at 100 fps (or 50 fps, `LED RATE`)
and refreshed over SPI2 + GDMA with temporal dithering: free-running at
~740 subframes/s (`LED CLOCK MAX`, default) or 400 Hz from the scan slots
(`LED CLOCK GRID`). `LED DITHERBITS` (auto = 2 bits at MAX) trades finer low
levels against flicker frequency (subframe rate / 2^bits), `LED DITHERMIN`
rounds the darkest levels instead of dithering them, and `LED JITTER`
randomises the reset gap so the subframes do not beat with the LEDs' own
~2 kHz PWM. Animation planes (base effect,
layer-change flash, keypress fx, BLE indicator, menu/game overlay) are mixed
with a selectable algorithm (`MIX ADD NORM` default — adds and rescales so
hues stay saturated and never clip to white; also ADD CLIP / MAX / SCREEN /
HUE / HUE BLEND — overlapping colours blend on the colour wheel into new
colours, e.g. red + blue = magenta / HUE RAND — every LED where animations
overlap takes a random hue for as long as the overlap lasts / INTERFERE —
colours add as waves on the hue wheel, so alike colours reinforce and
opposite ones cancel into dark seams / SHIMMER — hue blend whose overlap
shimmers over time / DIFFERENCE — per-channel |a - b|). Every layer-change
flash and keypress effect is mixed straight onto the LEDs (base effect plus
all older effects), oldest first; only the menu/game overlay is drawn
unmixed on top. Every animation family has a speed parameter (128 = 1x). Backlight
is the minimum brightness of every key: dark keys show the backlight colour
at that level, dimmer keys are raised to it (blending from their own colour
toward the backlight colour as they get darker); it is off in LED sleep.
Per-layer LED settings (brightness, effect override, colour) are stored
inside the keymap and included in full configurator backups. Firmware global
preset slots do not include them.

## Multikey groups

`keyboard_0` is the master: it is the HID device toward the PC and merges
key events from slaves 1..5 into its reports (6KRO or NKRO). Slaves run their
own keymaps and advertise as `MK-S<id>`; the master scans, connects, and
forwards configuration (MULTIKEY PUSH). With "save slave changes" on, a
slave's local config edits are stored into the master's multikey config
slots. The multikey layout mode is stored in global settings so the
configurator can restore the view when a keymap is dumped or loaded.
Note: simultaneous BLE connections are limited by the NimBLE build
(default ~3); raise `CONFIG_BT_NIMBLE_MAX_CONNECTIONS` for 5 slaves.

## Games

Six games live in `games/`, one per file, and are selected from the GAMES
menu (or `GAME START <n>`). They use the LED matrix + OLED, never send HID,
and are never stored as configuration. Each file has a full description
(rules, controls, LED/display behaviour) and its estimated flash cost in a
comment at the top: Snake ~2.5 KB, Lights Out ~1.5 KB, Simon ~2 KB,
Pong ~2.5 KB, Reaction ~1.5 KB, Whack-a-mole ~1.5 KB (≈12 KB total with all
six enabled).

## FLASH usage

Previous builds consumed ~53%. The firmware 3.0 additions (LED engine,
display, menus, games, link, CLI) are estimated at +90…110 KB of program
space and ~6 KB of NVS — everything **fits with all 6 multikey slots** at
roughly 57-62% depending on the partition scheme. If your build exceeds the
budget, set `-D MULTIKEY_SLOT_COUNT=1` and disable games first.

## Serial protocol

See `SERIAL_PROTOCOL.md`. Protocol version 2.
