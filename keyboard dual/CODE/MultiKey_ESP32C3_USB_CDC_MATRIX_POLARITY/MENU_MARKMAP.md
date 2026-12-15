---
markmap:
  colorFreezeLevel: 2
  initialExpandLevel: 2
  maxWidth: 260
  spacingVertical: 6
  spacingHorizontal: 80
  paddingX: 8
  autoFit: true
---

# MultiKey OLED Menu

## Global Controls

- **5 nav keys** (default picture keys)
  - UP `#11` · RIGHT `#17` · LEFT `#19` · DOWN `#25` · ENTER `#18`
  - Lit red on the matrix; ENTER green (`NAV LED BRIGHT`)
- **UP / DOWN**
  - Move cursor / change value
  - Hold = accelerating repeat (110 → 60 → 35 ms; step ×1 / ×4 / ×16)
- **RIGHT**
  - Open submenu
  - While editing: gamma ranges or step multiplier
- **ENTER**
  - Edit / run / save
- **LEFT**
  - Back / cancel edit
  - Long-LEFT in key grids = back
- **Yellow hint bar** (bottom)
  - Screen hints, 1-in-4 s long-press tips, action toasts (~2.2 s)
- **Transitions**
  - Target icon splash (~0.52 s) + slide (~0.16 s); key press skips animation

## Entry & Exit

- **Boot**
  - 1 s LED hello sweep
  - If `BOOT MENU = ON`: 2 s chooser — hold all 4 red corner keys
  - Otherwise / on timeout → Keyboard Mode (`MULTIKEY READY`)
- **Keyboard Mode**
  - If `CORNER HOLD OPEN = ON`: hold all 4 corner keys 0.8 s → Main Menu (even after EXIT)
  - OLED sleep after `SLEEP` timeout; key press wakes
- **CLI**
  - `MENU OPEN` forces the menu open (bypasses EXIT lock)

## Main Menu

- **KEY CFG**
  - **LAYERS**
    - `1..N <name> [* = base]` → **Layer Options**
      - SELECT AS BASE
      - EDIT KEYS → Keymap Grid (that layer)
      - RENAME (NEXT NAME): cycles BASE → NUMBERS → SYMBOLS → FN → MEDIA → GAMING → NAV → MACRO
    - + ADD LAYER (up to 8 layers)
    - - REMOVE LAST → Confirm NO / YES
  - **EDIT KEYS** → Keymap Grid (active layer)
  - **HOLD `<50..2000>` ms** (step 50)
    - Hold threshold for layer-key / hold events
  - **LABELS: EN / RU**
    - Toggles HID key labels on OLED
  - **PRESETS** (6 firmware slots: LED globals + device globals)
    - `SLOT 1..6 (SET / EMPTY)`
      - SAVE CONFIG → confirms OVERWRITE if SET
      - LOAD CONFIG → confirms LOAD if SET (applies LED + globals)
- **LED CFG**
  - **GENERAL**
    - ENABLED (ON / OFF)
    - BRIGHTNESS (`0..255`, gamma)
    - EFFECT (OFF / STATIC / RAINBOW / BREATHE / CUSTOM)
    - FX SPEED (`1..255`, 128 = 1×)
    - BACKLIGHT MIN (`0..255`, gamma)
    - BACKLIGHT `#RRGGBB` → Colour Picker
    - SLEEP (OFF / BREATHE / RAINBOW)
    - SLEEP TIMEOUT (`0..3600` s, step 5; 0 = NEVER)
    - MIX (10 modes)
      - ADD NORM · ADD CLIP · MAX · SCREEN · HUE
      - HUE BLEND · HUE RAND · INTERFERE · SHIMMER · DIFFERENCE
    - FX RATE (50 / 100 FPS)
    - DITHER (ON / OFF)
    - DITHER BITS (`0..4`, 0 = AUTO)
    - DITHER MIN LVL (`0..8`)
    - LED CLOCK (400HZ / MAX ~740 Hz)
    - LED JITTER (ON / OFF)
  - **PER-LAYER** → pick layer → **Layer LED**
    - BRIGHTNESS (`0..255`, gamma)
    - EFFECT (FOLLOW / OFF / STATIC / RAINBOW / BREATHE / CUSTOM)
    - COLOUR (`FOLLOW` or `#RRGGBB`) → Colour Picker
    - USE GLOBAL COLOUR (shown when a custom colour is set)
  - **PER-KEY** → Keymap Grid (`*` = custom colour) → Colour Picker
  - **LAYER CHANGE**
    - ENABLED (ON / OFF)
    - NEXT `#RRGGBB` → Colour Picker
    - PREV `#RRGGBB` → Colour Picker
    - FADE (`100..5000` ms, step 100)
  - **KEYPRESS FX**
    - ANIM (14): OFF · PULSE · SPARKLE · RIPPLE · CROSS · RING · FIREWORK · COMET · RAIN · HEARTBEAT · BLOOM · ORBIT · RAINBOW · STROBE
    - SPEED (`1..255`)
    - COLOUR (BASE / FIXED / RANDOM / CYCLE)
    - FIXED `#RRGGBB` → Colour Picker (selects FIXED mode)
    - CYCLE STEP (`1..255`)
  - **GRADIENT PALETTES** (16 slots)
    - Built-ins: RAINBOW · HEAT · OCEAN · FOREST · SUNSET · CANDY · GRAPE · MINT · GOLD · ICE · CORAL · LAGOON · MAGMA · VIOLET · NEON · RUST
    - Palette → STOP `1..8 #RRGGBB` → Colour Picker
    - + ADD STOP (max 8)
    - - DEL LAST STOP (min 2)
- **HID & CONNECT**
  - **USB** (HID / CFG)
  - **BT** (HID / COM)
  - **BT POWER** (`0..7`)
  - **ROLLOVER** (6KRO / NKRO)
  - **MULTIKEY**
    - ENABLED (ON / OFF)
    - KEYBOARD ID (`0..5`, 0 = Master)
    - SAVE SLAVE CFG (ON / OFF)
    - PUSH CONFIG NOW
    - PUSH TO SLOT (saves to master slot 1)
- **GAMES**
  - SNAKE
  - LIGHTS OUT
  - SIMON
  - PONG
  - REACTION
  - WHACK-A-MOLE
  - *(Hold LEFT 0.6 s to exit a game; no HID output)*
- **SCREEN**
  - **SLEEP** (`0..3600` s, step 5; 0 = NEVER)
  - **BRIGHTNESS** (`0..255`, gamma; live OLED preview, ENTER saves / LEFT reverts)
  - **NAV KEYS**
    - UP / RIGHT / LEFT / DOWN / ENTER = `KEY #N`
    - Press any key to bind (6 s timeout); binding an in-use key swaps them
  - **BOOT MENU** (ON / OFF)
  - **CORNER HOLD OPEN** (ON / OFF)
  - **BOOT TIME** (`1000..60000` ms, step 250)
  - **NAV LED BRIGHT** (`0..255`, gamma)
  - **PICKER LED FX**
    - SEL SWEEP MIN (`0..255`)
    - SEL SWEEP MAX (`0..255`)
    - SEL SWEEP PERIOD (`100..5000` ms, step 50)
    - NAV PULSE BRIGHT (`0..255`)
    - NAV PULSE HUE (`0..255`)
    - NAV PULSE LENGTH (`0..2000` ms, step 10)
    - NAV PULSE EVERY (`200..10000` ms, step 100)
- **EXIT MENU**
  - Leaves the menu tree; reopens only after reboot or CLI `MENU OPEN`

## Key Editor Sub-Flows

- **Keymap Grid** (7 wide × 5 tall)
  - Same picture order as the webapp (matrix rows left→right)
  - Cursor box; `EXIT` button below bottom row (UP returns to last key)
  - All 4 arrows move; pressing a physical key jumps cursor to it
  - ENTER or physical key opens editor
  - Bottom bar: `#N` + action (`L`/`S`/`T` + layer, `..` transparent, mod dot)
- **Key Action** (`KEY #N = <label>`)
  - HID KEY → **HID Usage Grid** → **Modifiers**
  - LAYER KEY → **Target Layer** → **Layer Mode**
  - TRANSPARENT (saves & returns to grid)
  - NONE / DISABLE (saves & returns to grid)
  - EXIT KEY EDITOR (leaves the table)
- **HID Usage Grid**
  - Pages: LETTERS (26) · DIGITS (21) · CONTROL (16) · F-KEYS (12) · MODIFIERS (8) · MISC (10)
  - Bottom buttons: `<PG` · `PG>` · `BACK`
  - Picking a usage opens Modifiers
- **Modifiers**
  - SAVE KEY
  - `[ ]` toggles: LCTRL · LSHIFT · LALT · LGUI · RCTRL · RSHIFT · RALT · RGUI
- **Layer Key Mode**
  - HOLD (MOMENTARY)
  - SWITCH (BASE)
  - TOGGLE (MODAL)

## Shared Overlays

- **Value Editor**
  - Bar + value + range
  - RIGHT: gamma ranges (0–50 / 50–100 / 100–255) or step ×1 / ×10 / ×100
  - ENTER saves · LEFT cancels
- **Colour Picker**
  - Types (tap RIGHT): FIXED (8 swatch palettes) · GRADIENT (16) · HUES (HUES / SOFT HUES / DARK HUES / GREYS)
  - Physical key click: select colour (re-click drops blend)
  - UP / DOWN tap: prev / next colour; hold: prev / next palette
  - LEFT / RIGHT hold: blend 0–100 % toward neighbour colour
  - ENTER picks · LEFT tap cancels
  - Nav keys pulse over palette & relocate off the selected key
- **Confirm Dialog**
  - NO (default) / YES (remove layer, overwrite / load preset)
