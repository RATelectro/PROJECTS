# ESP32 Lamp firmware 1.3.0 variant

This directory preserves the feature set of the 1.3.0 delivery (the 09.27 compressed-OTA version), before the 1.3.1 OTA diagnostic fields and the 1.3.2 incoming-link eviction change.

Use the current webapp from the parent directory. The variant retains compatibility with:

- 244-byte protocol frames
- DEFLATE-compressed OTA metadata and streaming decompression
- Sliding-window OTA and writes without response
- Persistent user-selected Wi-Fi master
- Sequential breathe animation
- SPI/DMA rendering at 50 fps

Build `ESP32_Lamp_v1.3.0.ino` in this directory for **ESP32C3 Dev Module**, using the included `partitions.csv` (two 1.9 MB OTA slots). Install NimBLE-Arduino and ArduinoJson as described in the parent `README.md`. No Adafruit NeoPixel or FastLED library is required.

This variant is intended for comparison and recovery testing, not as the current main firmware. The main directory contains the latest fixes and diagnostics.
