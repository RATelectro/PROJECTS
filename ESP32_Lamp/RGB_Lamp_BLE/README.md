# RGB Lamp BLE — 28× WS2812B, FastLED + Web Bluetooth

A self-contained RGB lamp project: an ESP32 Arduino sketch drives a 28-LED WS2812B
strip (data on **GPIO2**) with FastLED, and a single-file webapp connects to it over
BLE (Web Bluetooth) to control everything.

## Features

- **Static color** mode + **10 animations**:
  Rainbow Flow, Theater Chase, Cylon Scan, Twinkle, Fire, Ocean Waves, Breath,
  Comet, Confetti, Bounce
- Every animation has its own **palette** (24 to choose from) and **hue shift**,
  plus global **speed** and **brightness** sliders. The speed control is scaled
  so its maximum equals ~20% of the animation's original fastest rate.
- **Color picker** producing `#RRGGBB` hex values (native picker + manual hex entry)
- **4 daily schedule timers** — each switches mode + brightness at a set clock time
  (morning/day/evening/night presets by default)
- Everything is saved to **NVS flash** on every change and restored at boot:
  mode, speed, brightness, static color, all per-animation palettes and hue
  shifts, the 4 timers, and the synced clock (the clock resumes from the last
  saved value after a reboot; press **Sync time** to re-sync it exactly).

## Hardware

| Strip pin | ESP32        |
|-----------|--------------|
| DIN       | GPIO2        |
| +5V       | 5V (external supply recommended) |
| GND       | GND (common with ESP32) |

> GPIO2 is a boot-strapping pin on the classic ESP32 — a WS2812 data input is
> high-impedance and normally does not disturb boot. If your board ever fails to
> flash, change `LED_PIN` in `lamp.h` (e.g. to 4 or 16).

## Firmware

1. Install the **esp32** board core (3.x) and the **FastLED** library (3.10.x)
   via the Arduino IDE Library Manager.
2. Open `RGB_Lamp_BLE/RGB_Lamp_BLE.ino` and upload to the ESP32.
3. The lamp advertises as `RGB-Lamp-28` over BLE (Nordic UART Service:
   `6E400001-B5A3-F393-E0E9-E50E24DCCA9E`).

## Webapp

Open `webapp/index.html` in **Chrome or Edge** (desktop or Android).
Web Bluetooth requires a secure context: `file://` works in Chrome, otherwise serve
the folder, e.g. `python -m http.server 8000` and visit `http://localhost:8000`.

1. Click **Connect** and choose `RGB-Lamp-28`.
2. The page sends the current time automatically and loads the lamp state.
3. Pick a mode, tune speed/brightness, choose colors, palettes and hue shifts.
4. Configure the 4 timers and press **Save timers** — the lamp applies the latest
   enabled timer at-or-before the current time every minute (manual changes are kept
   until the next scheduled switch).

## Protocol (newline-terminated JSON over BLE UART)

Webapp → lamp (written in ≤18-byte chunks):

```json
{"t":"mode","v":0..10}
{"t":"speed","v":0..255}
{"t":"bri","v":1..255}
{"t":"color","v":"#RRGGBB"}
{"t":"pal","a":1..10,"v":0..23}
{"t":"shift","a":1..10,"v":0..255}
{"t":"timer","i":0..3,"en":0..1,"hh":0..23,"mm":0..59,"mode":0..10,"bri":1..255}
{"t":"time","hh":..,"mm":..,"ss":..}
{"t":"get"}
```

Lamp → webapp (18-byte notify chunks, reassembled and parsed as JSON):

```json
{"t":"state","mode":1,"speed":120,"bri":200,"color":"#FF5A00",
 "pal":[...11 values...],"shift":[...11 values...],
 "timers":[{"en":1,"hh":7,"mm":30,"mode":7,"bri":140}, ...4 entries...],
 "time":"12:34","timeok":1}
```

## Palettes

Rainbow, Rainbow Stripes, Cloud, Ocean, Heat, Lava, Forest, Party, Sunset, Sunrise,
Ice, Ember, Pastel, Neon, Candy, Emerald, Cyberpunk, Autumn, Winter, Spring, Coffee,
Galaxy, Vintage, Mint & Rose (24 total). Hue shift rotates all colors of the
selected palette by 0–255 (circular).
