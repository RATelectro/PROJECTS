# HeaterCtl web configurator

Browser-based configurator for the ESP32-C3 heater controller
(`../heater_controller/heater_controller.ino`). Talks to the device over
Web Bluetooth using the Nordic UART service the firmware exposes as
"HeaterCtl".

## Run it

Web Bluetooth only works in a **secure context** and in **Chrome / Edge**
(desktop or Android — not Firefox, not Safari, not iOS):

```sh
cd webapp
python -m http.server 8000
# then open http://localhost:8000
```

Any static server works (`npx serve`, etc.). HTTPS also works if you host it.

## What it does

- **Connect** — pairs with the "HeaterCtl" device, subscribes to the TX
  characteristic (6E400003), requests a `STATUS` frame and automatically
  pulls the history log (`LOG`).
- **Live cards** — temperature (with a swatch showing the LED strip color the
  firmware computes), humidity, heater state + mode (AUTO/MANUAL/PID), PID
  output. Refreshed from the 2 s telemetry frame.
- **Control** — `RELAY:ON` / `RELAY:OFF` / `RELAY:AUTO`, PID toggle
  (`PID:1` / `PID:0`).
- **Thresholds** — edits send `TLOW:` / `THIGH:` / `HLOW:` / `HHIGH:`.
  Fields track telemetry but are not overwritten while you type in them.
- **PID coefficients** — sends `KP:` / `KI:` / `KD:`, and shows the same
  tuning in the **Xp / Ti / Td** form, recomputed live as you type:
  Xp = 255/Kp (proportional band, °C of input swing for 0→100 % output),
  Ti = Kp/Ki (integral time), Td = Kd/Kp (derivative time).
  Note: the firmware does not broadcast Kp/Ki/Kd in telemetry, so the fields
  start empty (placeholders = firmware defaults).
- **Climate history graph** — temperature + humidity. Two merged sources:
  the on-device 7-day log (5-minute samples, 2016 points in NVS) and the
  browser's own recording of the 2 s telemetry (kept 24 h), which is shown
  by default so the graph has data immediately. If the log download times
  out or arrives incomplete, the live recording is used on its own. Range
  selector: **1 h / 3 h / 12 h / 1 day / 3 days / 7 days**. The device has
  no RTC, so log sample times are anchored to "now" when the log is
  downloaded (power-off gaps are absorbed silently).
- **PID internals graph** — P, I and D terms plus the 0..255 output.
  P/I/D stream live from telemetry (2 s cadence, kept 24 h in the browser,
  session-only); the output trace additionally includes the 5-minute device
  log, so it covers the full 7 days. Same range selector.
- **SAVE** — sends `SAVE` to persist settings to NVS (firmware also
  auto-saves on every mutating command).
- **Log** — sent commands, `OK`/`ERR` replies, and `EVENT:...` threshold
  crossings as they arrive.

## LOG protocol (firmware -> browser)

On `LOG` the device streams:

```
LOG:BEGIN;N:2016;CAP:2016;STEP:300
L:21.34,47,128;21.36,47,128;...   (8 samples per line, oldest first)
...
LOG:END
```

Each sample is `temperature,humidity,output`; `x` marks an invalid sensor
reading (drawn as a gap in the graph). The browser anchors the newest sample
to the moment `LOG:END` arrives and steps back 300 s per sample.

## Notes

- The device accepts one BLE connection at a time; disconnect nRF Connect /
  Serial Bluetooth Terminal before connecting here.
- Telemetry strings where a sensor reads invalid show `--`.
