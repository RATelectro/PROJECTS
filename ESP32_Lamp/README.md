# ESP32-C3 Lamp Mesh

Arduino firmware for ESP32-C3 Super Mini boards driving WS2812B strips, plus a Web Bluetooth configuration app.

## Features

- Custom BLE mesh with up to three simultaneous links per node, two outgoing connections, flooded unicast/broadcast messages, TTL, duplicate suppression, CRC32, and fragmented messages.
- Automatic ID claims using scanned neighbors and RSSI, with conflict resolution and NVS persistence.
- One Web Bluetooth connection provides access to all reachable nodes.
- Apply without saving, save to NVS, revert stored settings, identify lamps, and store ten presets in the browser.
- Blink, smooth flash/breathe, and ID-ordered sequential breathe animations rendered by a fixed-rate 50 fps task, with SPI DMA output and a microsecond shared mesh timebase; optional PWM output is available on the built-in LED.
- Four-nearest-node RSSI reports, a normalized RSSI matrix, PC-to-bridge latency history, and a persistent activity log.
- Resumable, acknowledged, CRC-checked BLE OTA updates with optional streaming DEFLATE compression.
- Wi-Fi `ArduinoOTA` on the user-designated master, either as an access point or as a station on an existing network. Other nodes remain BLE-only.

This is a small custom BLE network, **not a Bluetooth Mesh (SIG) network**. Web Bluetooth cannot join a standard Bluetooth Mesh network directly.

## Hardware setup

Edit `BoardConfig.h` for your hardware. Defaults are:

| Function | Default |
|---|---|
| WS2812B data | GPIO2 |
| Strip length | 12 LEDs |
| WS2812B output | SPI2 with DMA, 50 fps |
| Built-in user LED PWM | GPIO8, active low |
| Firmware version | `1.3.4` |

The usual ESP32-C3 Super Mini has a single built-in LED, not an onboard RGB strip. Connect an external WS2812B strip with a suitable 5 V supply, common ground, and appropriate data-line level shifting/protection. Do not power a large strip from the board’s small regulator.

## Arduino IDE setup

Tested target configuration:

1. Install the Espressif Arduino core, version 3.3.2 or later 3.x.
2. Install these Library Manager packages:
   - **NimBLE-Arduino**, version 2.3.6 or 2.6.x
   - The WS2812B driver is already included under `src/`: Espressif’s Apache-2.0 `led_strip` SPI backend, pinned to upstream commit `6e8245736dc39758e738a8ec21d4ea8b94f50d99`. Adafruit NeoPixel and FastLED are not required.
   - DEFLATE decompression uses the included miniz `tinfl` sources (commit `347653fb1b4dec254f71cebe3b6ca40fdaeab458`, license in `src/MINIZ_LICENSE`). Browser compression uses native `CompressionStream`, so no JavaScript package is required.
   - **ArduinoJson**, version 7.x
3. Open `ESP32_Lamp.ino`.
4. Select **ESP32C3 Dev Module**.
5. Enable **USB CDC On Boot** for direct USB flashing and serial diagnostics.
6. Select **Minimal SPIFFS (1.9 MB APP with OTA/128KB SPIFFS)** under **Tools → Partition Scheme** and keep the included matching `partitions.csv` beside `ESP32_Lamp.ino`. The expected maximum application size is 1,966,080 bytes. Flash once over USB after changing partition tables, and use the same table for subsequent OTA updates. Do not use a `No OTA` scheme.
7. Flash the sketch normally over USB.

NVS settings survive normal application OTA updates. Changing partition tables or erasing flash can remove them.

## Run the webapp

Web Bluetooth requires a secure context and a browser that supports it, normally desktop Chrome or Edge. Safari and iOS browsers do not provide the required standard Web Bluetooth support.

On Windows, double-click **`Webapp_server.bat`**. It finds Python, starts the server in a minimized window (or reuses an existing server on port 8000), and opens Chrome. Set the `PORT` environment variable first if you need a different port.

Alternatively, from the project directory, run:

```bash
python -m http.server 8000 --directory webapp
```

Open `http://localhost:8000` in Chrome or Edge. HTTPS hosting also works. Opening `index.html` through `file://` is not supported.

Press **Connect Bluetooth** and choose any `Lamp-*` node. The app sends a discovery request through that Bluetooth bridge to the reachable mesh. Open **Master Wi-Fi** and use **Make connected node master** to designate the Wi-Fi master explicitly; this selection is stored in NVS and other nodes clear their master role.

## Configuration workflow

- **Apply** sends staged settings without changing the stored NVS configuration.
- **Save to NVS** always writes every discovered node’s complete current configuration to NVS, including unchanged nodes. Pending edits are applied first; the button also works when there are no pending changes.
- **Revert stored** asks all reachable nodes to reload their stored settings and discards local edits.
- **Identify** flashes the selected lamp’s strip and built-in LED.
- **Remove** deletes a node only from the webapp list. **Remove stale (>1 min)** cleans all entries not seen for over a minute. Neither action erases node NVS or firmware, and reachable nodes can reappear with their next heartbeat.
- **Show all for 2 min** temporarily restores advertising on hidden non-master nodes.
- **Presets** are stored in browser `localStorage`, not in every lamp. Loading a preset only stages it; Apply or Save is still required.

The node table and shared editor support an arbitrary number of discovered nodes without creating a separate browser tab for each lamp.

### Automatic IDs and visibility

An unassigned node scans before claiming an ID. It extends numbering beyond visible assigned and candidate neighbors, advertises its candidate during the claim window, and uses a random boot nonce to resolve competing claims. Previously stored duplicate IDs are also resolved from advertisements. RSSI is noisy and cannot reliably determine physical left-to-right order, so verify IDs with **Identify** and edit them manually if necessary.

Advertising hiding is **disabled by default**. If enabled, a non-master node hides its advertising after establishing a mesh connection. The designated master and current Bluetooth bridge remain visible, and existing mesh connections continue while advertising is hidden. Changing the default does not alter settings already stored in NVS; uncheck the option and use **Save to NVS** on previously configured nodes.

After power-on, allow approximately 20–30 seconds for ID claims, connections, and the first configuration responses. At 115200 baud, the serial log reports `Discovered node`, connection failures, and `Connected to node` for diagnostics. If several lamps appear as one ID, update every lamp to firmware 1.0.1 or later so advertised candidate claims and stored duplicate IDs can be repaired.

The lowest currently known node ID acts as the timebase root and broadcasts 64-bit microsecond synchronization every two seconds. Receivers timestamp incoming packets, estimate per-link delay, protect the shared clock offset across tasks, and smooth normal timing jitter. A dedicated timer-scheduled task renders 12 LEDs at 50 fps through the SPI DMA backend. Update every node to 1.1.0 or later because older nodes use the previous millisecond synchronization payload. This synchronizes animation phase at a practical visual level; it is not a precision clock or audio-grade synchronization system.

**Sequential breathe** uses the same low/high brightness and period controls as normal breathe. Nodes are ranked by fresh assigned mesh IDs, and each node’s phase offset is `rank × period / nodeCount`, so the wave travels from lowest to highest ID over exactly one period. Select this animation and a common period on every participating node. Relay-discovered nodes are included through forwarded heartbeats.

## BLE OTA from the webapp

1. In Arduino IDE, use **Sketch → Export compiled binary**.
2. Select the application image named similarly to `ESP32_Lamp.ino.bin`. Do not select the bootloader, partition table, or filesystem image.
3. Open **Firmware & System → BLE firmware update**.
4. Select the file and target nodes, then start the update, or press **Update all mesh nodes** to refresh discovery and queue every discovered node.
5. Keep the browser and lamps powered until every selected node verifies and reboots. The **Firmware / OTA** column in the Nodes table shows each node’s firmware version and queued, updating, verifying, rebooting, stopped, or failed status. Beside the file input, the webapp displays approximate per-node and total update times using actual compressed size and recent measured throughput; estimates update during transfer and after each completed node.

Updates run one node at a time and the Bluetooth-connected bridge is always last because rebooting it disconnects the browser. The full image is checked with CRC32 before the node reboots.

Two transfer modes are available:

- **Animation-friendly (default):** 160-byte acknowledged messages; rendering and time synchronization continue.
- **Fast update:** 1200-byte messages split by the existing CRC-protected fragmentation layer. Two messages are sent per sliding window using writes without response, with a 2 ms pause between fragments, then the final offset is acknowledged. Missing messages trigger up to three recovery attempts from the target’s confirmed offset; later failures abort safely. On the target, animation rendering, time synchronization, heartbeats, and new mesh-client attempts pause until the update finishes, fails, or times out. Other mesh nodes continue operating. Firmware 1.2.5 enlarges the BLE receive queue for these bursts.

Protocol frames are 244 bytes with 226 bytes of payload on firmware 1.2.6 and later. The project currently supports only this frame format; all nodes should run 1.2.6 or later for consistent mesh communication.

**Compressed OTA** is enabled by default. The browser compresses the selected application image once with raw DEFLATE and reuses it for every node. If compression would enlarge the file, it transfers the original bytes instead. Firmware 1.3.0 or later is required on targets.

For the 1,370,544-byte application used during development, measured compression results were:

| Algorithm | Compressed bytes | Ratio | Embedded suitability |
|---|---:|---:|---|
| Raw DEFLATE level 9 | 837,016 | 61.07% | Selected: good ratio and small streaming decoder |
| Browser default DEFLATE | 850,919 | 62.09% | Actual webapp path |
| Zstandard level 3 | 876,399 | 63.95% | Larger decoder |
| Heatshrink 12/8 | 1,059,250 | 77.29% | Very small decoder but weaker compression |
| bzip2 | 814,116 | 59.40% | Decoder too heavy for this application |
| LZMA | 717,460 | 52.35% | Best ratio but excessive decoder complexity/RAM |

The OTA header contains the compressed transfer size, actual uncompressed image size, and uncompressed image CRC32. Any size, CRC, or compression-mode change starts a new session instead of resuming incompatible data. `Update.begin(imageSize)` reserves the actual uncompressed size, and decompression streams through a 32 KB dictionary directly into flash. A full image is never allocated in RAM, so images using approximately 90% of the OTA slot are supported as long as `Update.begin` accepts their real size. Final validation requires the compressed offset, uncompressed offset, DEFLATE end marker, and full-image CRC32 to match.

Write-without-response is used only for fast OTA data. It does not bypass integrity checks: every frame and reassembled message has a CRC, offset acknowledgements detect missing data, the browser resumes from the target’s confirmed offset, and the complete image must still pass CRC32 before reboot.

If the connection drops, reconnect promptly and restart the same update. A node resumes the same image from its last acknowledged offset while its active OTA session remains valid; the firmware expires an inactive session after two minutes. A reboot or a different image starts over.

## Wi-Fi OTA from Arduino IDE

Open **Master Wi-Fi**, connect to the desired node, and press **Make connected node master**. Then choose:

- **Create access point:** enter an optional SSID and either an empty password for an open network or a password of at least eight characters. If SSID is blank, the node uses `lamp-ID-ota`. The usual AP address is `192.168.4.1`.
- **Join existing network:** enter the existing network SSID and password.
- Set an optional ArduinoOTA password, then **Apply** or **Save to NVS**.

Wi-Fi starts only on the designated master and follows its stored mode after reboot. Other nodes keep Wi-Fi disabled and remain BLE-only. The **Master Wi-Fi** tab shows state, IP address, and ArduinoOTA readiness; its settings are active only when the current Bluetooth bridge is the designated master, and are read-only through other nodes. For AP mode, connect the PC to the node’s Wi-Fi network. For station mode, keep the PC on the same network.

Arduino IDE should show a network port such as `lamp-1`. Select it and upload normally. If mDNS discovery is unavailable, use the ESP32 core’s `espota.py` tool directly, for example:

```bash
python espota.py -i 192.168.4.1 -f ESP32_Lamp.ino.bin
```

Add `-a YOUR_OTA_PASSWORD` when an OTA password is configured. The tool’s location depends on the installed Espressif core.

## BLE connection diagnostics

Firmware avoids Wi-Fi restarts unless Wi-Fi settings actually changed, limits scanning to approximately 30% duty cycle, and requests a ten-second BLE supervision timeout. Firmware 1.3.3 also uses nonblocking mesh writes, two-second connection-attempt caps, ten-second reconnect spacing, and cached service discovery on reconnect. During a PC session, only first-time outgoing mesh-client attempts are deferred; known peers may reconnect, incoming mesh connections remain accepted, and existing links stay active. The 115200-baud serial log prints incoming and outgoing connection events with hexadecimal disconnect reason codes. Firmware 1.3.4 limits each node to one outgoing mesh client to preserve incoming capacity and removes immediate link eviction and disconnect-time client deletion. Clients are reused on reconnect, and advertising data is rebuilt only when its contents actually change. Strong RSSI alone does not exclude supervision timeouts or a node restart; capture these codes if disconnections persist.

## Monitoring limitations

Standard Web Bluetooth does **not** expose RSSI for the active PC-to-node connection. The PC panel therefore displays round-trip latency and explicitly marks PC-link RSSI as unavailable. Node-to-node RSSI values come from each lamp’s BLE scan results and are available in the nearest-neighbor table and matrix.

## Security and scope

CRC32 detects accidental corruption; it does not authenticate senders or firmware. This version does not implement BLE pairing, encrypted mesh payloads, signed firmware, or automatic rollback. Wi-Fi credentials are returned in node configuration messages and are included in browser presets. Use the system only in a trusted environment, and add pairing/access control and firmware signatures before untrusted deployment.

Flooded routing favors simplicity over bandwidth efficiency. It is intended for a modest number of lamps; large networks and multi-hop firmware updates can be slow. Actual BLE range and reliability at 3 m spacing depend on antennas, enclosures, interference, and power settings.
