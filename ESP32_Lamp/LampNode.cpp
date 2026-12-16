#include "LampNode.h"

#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <Update.h>
#include <WiFi.h>
#include <math.h>

#include "BoardConfig.h"
#include "MeshProtocol.h"
#include "src/led_strip.h"
#include "src/miniz_tinfl.h"

namespace {
constexpr char SERVICE_UUID[] = "6e400001-b5a3-f393-e0a9-e50e24dc41a0";
constexpr char RX_UUID[] = "6e400002-b5a3-f393-e0a9-e50e24dc41a0";
constexpr char TX_UUID[] = "6e400003-b5a3-f393-e0a9-e50e24dc41a0";
constexpr uint16_t INVALID_HANDLE = 0xFFFF;
constexpr uint32_t AUTO_ID_FIRST_ATTEMPT_MS = 6500;
constexpr uint32_t AUTO_ID_CLAIM_QUIET_MS = 3500;
constexpr size_t REASSEMBLY_SLOTS = 4;
constexpr size_t MAX_REASSEMBLY_CHUNKS = (mesh::MAX_MESSAGE_SIZE + mesh::MAX_CHUNK_DATA - 1) / mesh::MAX_CHUNK_DATA;

struct Settings {
  uint16_t id = 0;
  char name[24] = "Lamp";
  bool enabled = true;
  uint8_t brightness = 160;
  char color[8] = "#FF8020";
  uint8_t animation = 0;
  uint32_t periodMs = 1000;
  uint8_t onPercent = 50;
  uint8_t lowPercent = 8;
  uint8_t highPercent = 100;
  bool mirrorBuiltin = true;
  bool hideNonMaster = false;
  bool master = false;
  uint8_t wifiMode = 0;
  char wifiSsid[33] = "";
  char wifiPassword[65] = "";
  char otaPassword[65] = "";
};

enum class EventKind : uint8_t {
  PACKET,
  SCAN,
  INCOMING_CONNECT,
  INCOMING_DISCONNECT,
  OUTGOING_DISCONNECT
};

struct Event {
  EventKind kind;
  uint16_t handle;
  uint16_t length;
  uint16_t nodeId;
  uint32_t nonce;
  int8_t rssi;
  int64_t receivedUs;
  uint8_t addressType;
  bool assigned;
  char address[18];
  NimBLEClient* client;
  uint8_t data[mesh::MAX_FRAME_SIZE];
};

struct Link {
  bool used = false;
  bool outgoing = false;
  bool web = false;
  uint16_t handle = INVALID_HANDLE;
  uint16_t peerId = 0;
  uint32_t lastSeen = 0;
  NimBLEClient* client = nullptr;
  NimBLERemoteCharacteristic* rx = nullptr;
};

struct Neighbor {
  bool used = false;
  uint16_t id = 0;
  uint32_t nonce = 0;
  int rssi = -127;
  uint8_t addressType = 0;
  bool assigned = false;
  bool wasConnected = false;
  uint32_t lastSeen = 0;
  String address;
};

struct SeenMessage {
  uint16_t source = 0;
  uint16_t sequence = 0;
};

struct Reassembly {
  bool used = false;
  uint16_t source = 0;
  uint16_t destination = 0;
  uint16_t transfer = 0;
  uint16_t total = 0;
  uint16_t receivedBytes = 0;
  uint8_t receivedChunks = 0;
  uint8_t originalType = 0;
  uint32_t expectedCrc = 0;
  uint32_t lastTouch = 0;
  bool present[MAX_REASSEMBLY_CHUNKS] = {};
  uint8_t data[mesh::MAX_MESSAGE_SIZE] = {};
};
}

struct LampNode::Impl {
  Preferences preferences;
  Settings settings;
  led_strip_handle_t strip = nullptr;
  QueueHandle_t events = nullptr;
  NimBLEServer* server = nullptr;
  NimBLECharacteristic* tx = nullptr;
  Link links[board::MAX_MESH_LINKS];
  Neighbor neighbors[board::MAX_NEIGHBORS];
  SeenMessage seen[48];
  Reassembly reassembly[REASSEMBLY_SLOTS];
  size_t seenPosition = 0;
  uint16_t nextSequence = 1;
  uint32_t bootNonce = 0;
  uint32_t startedAt = 0;
  uint32_t lastHeartbeat = 0;
  uint32_t lastTimeSync = 0;
  uint32_t lastConnectAttempt = 0;
  uint32_t identifyUntil = 0;
  uint32_t restartAt = 0;
  uint32_t visibilityUntil = 0;
  uint16_t candidateId = 0;
  uint32_t candidateNonce = 0;
  uint32_t candidateStarted = 0;
  uint32_t autoIdNextAttempt = 0;
  bool candidateConflict = false;
  bool webConnected = false;
   int64_t timeOffsetUs = 0;
  portMUX_TYPE timeMux = portMUX_INITIALIZER_UNLOCKED;
  int64_t incomingFrameTimeUs = 0;
  uint16_t timeRoot = mesh::BROADCAST_ID;
  uint32_t timeRootLastSeen = 0;
  bool wifiOtaStarted = false;
  bool wifiOtaActive = false;
  uint32_t wifiRetryAt = 0;
  bool spiFrameInFlight = false;
  TaskHandle_t animationTaskHandle = nullptr;
  bool bleOtaActive = false;
  bool fastOtaActive = false;
  uint32_t bleOtaSize = 0;
  uint32_t bleOtaImageSize = 0;
  uint32_t bleOtaReceived = 0;
  uint32_t bleOtaImageReceived = 0;
  uint32_t bleOtaExpectedCrc = 0;
  bool bleOtaCompressed = false;
  bool bleOtaInflateDone = false;
  int32_t bleOtaErrorCode = 0;
  tinfl_decompressor bleOtaInflator;
  size_t bleOtaDictOffset = 0;
  uint8_t bleOtaDict[TINFL_LZ_DICT_SIZE];
  uint32_t bleOtaCrc = 0;
  uint32_t bleOtaLastProgress = 0;

  void begin();
  void loop();
  void loadSettings();
  bool saveSettings();
  void settingsToJson(JsonDocument& document, bool includeSecrets = true);
  bool applyJsonSettings(JsonObjectConst object, String& error);
  void sendConfig(uint16_t destination, uint16_t sequence);
  void sendError(uint16_t destination, uint16_t sequence, const String& error);
  void sendAck(uint16_t destination, uint16_t sequence, const char* command = nullptr);
  void sendJson(uint8_t type, uint16_t destination, uint16_t sequence, JsonDocument& document);
  void sendMessage(uint8_t type, uint16_t destination, uint16_t sequence,
                   const uint8_t* payload, size_t length);
  void sendFrame(const mesh::Frame& frame, uint16_t excludedHandle = INVALID_HANDLE);
  void forwardFrame(const mesh::Frame& frame, uint16_t incomingHandle);
  bool wasSeen(uint16_t source, uint16_t sequence);
  void remember(uint16_t source, uint16_t sequence);
  uint16_t allocateSequence();
  Link* linkByHandle(uint16_t handle);
  Link* linkByClient(NimBLEClient* client);
  Link* allocateLink();
  size_t outgoingLinkCount();
  bool connectedToAddress(const String& address);
  bool connectedToNode(uint16_t id);
  void removeLink(uint16_t handle);
  void enqueuePacket(uint16_t handle, const uint8_t* data, size_t length);
  void handleEvent(const Event& event);
  void handleScan(const Event& event);
  void handlePacket(uint16_t handle, const uint8_t* data, size_t length, int64_t receivedUs);
  void handleFrame(const mesh::Frame& frame, uint16_t incomingHandle, bool forward = true);
  bool handleChunk(const mesh::Frame& frame, mesh::Frame& complete);
  void handleMessage(const mesh::Frame& frame, uint16_t incomingHandle);
  void handleCommand(const mesh::Frame& frame);
  void handleOtaBegin(const mesh::Frame& frame);
  void handleOtaData(const mesh::Frame& frame);
  void handleOtaEnd(const mesh::Frame& frame);
  bool writeOtaImage(const uint8_t* data, size_t length);
  bool writeCompressedOtaData(const uint8_t* data, size_t length);
  void sendOtaStatus(uint16_t destination, uint16_t sequence, bool ok,
                     const char* error = nullptr, bool done = false);
  void resetBleOtaMode();
  void heartbeat();
  void advertiseHello();
  void updateAutoId();
  void handleIdClaim(const mesh::Frame& frame);
  void chooseCandidateId();
  void resolveDuplicate(uint32_t otherNonce);
  void refreshAdvertising();
  void updateAdvertisingPolicy();
  void connectToNeighbor();
  bool connectTo(Neighbor& neighbor);
  void updateTimeSync();
  void handleTimeSync(const mesh::Frame& frame);
  uint16_t electedTimeRoot();
  uint64_t meshMicros();
  uint32_t meshMillis();
  static void animationTaskEntry(void* argument);
  void animationTask();
  void updateWifi();
  void startWifi();
  void stopWifi();
  void configureArduinoOta();
  void updateLeds();
  void setBuiltin(uint8_t duty);
  void setStatusColor(uint8_t red, uint8_t green, uint8_t blue, uint8_t duty);
  uint8_t neighborCount();
  uint16_t lowestKnownId();
};

static LampNode::Impl* activeImpl = nullptr;

class ServerCallbacks final : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
    if (activeImpl == nullptr || activeImpl->events == nullptr) return;
    Serial.printf("BLE incoming connected, handle %u\n", info.getConnHandle());
    Event event{};
    event.kind = EventKind::INCOMING_CONNECT;
    event.handle = info.getConnHandle();
    xQueueSend(activeImpl->events, &event, 0);
  }

  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int reason) override {
    if (activeImpl == nullptr || activeImpl->events == nullptr) return;
    Serial.printf("BLE incoming disconnected, handle %u, reason 0x%X\n", info.getConnHandle(), reason);
    Event event{};
    event.kind = EventKind::INCOMING_DISCONNECT;
    event.handle = info.getConnHandle();
    xQueueSend(activeImpl->events, &event, 0);
  }
};

class ClientCallbacks final : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* client, int reason) override {
    if (activeImpl == nullptr || activeImpl->events == nullptr) return;
    Serial.printf("BLE outgoing disconnected, handle %u, reason 0x%X\n", client->getConnHandle(), reason);
    Event event{};
    event.kind = EventKind::OUTGOING_DISCONNECT;
    event.client = client;
    event.handle = client->getConnHandle();
    xQueueSend(activeImpl->events, &event, 0);
  }
};

class RxCallbacks final : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo& info) override {
    if (activeImpl != nullptr) {
      const NimBLEAttValue value = characteristic->getValue();
      activeImpl->enqueuePacket(info.getConnHandle(), value.data(), value.size());
    }
  }
};

class ScanCallbacks final : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    if (activeImpl == nullptr || activeImpl->events == nullptr || !device->haveManufacturerData()) {
      return;
    }
    const std::string manufacturer = device->getManufacturerData();
    if ((manufacturer.size() != 11 && manufacturer.size() != 12) ||
        static_cast<uint8_t>(manufacturer[0]) != 0xFF ||
        static_cast<uint8_t>(manufacturer[1]) != 0xFF || manufacturer[2] != 'L' ||
        manufacturer[3] != 'M' || manufacturer[4] != mesh::PROTOCOL_VERSION) {
      return;
    }

    Event event{};
    event.kind = EventKind::SCAN;
    event.rssi = device->getRSSI();
    event.addressType = device->getAddressType();
    event.assigned = manufacturer.size() < 12 || manufacturer[11] != 0;
    const auto* bytes = reinterpret_cast<const uint8_t*>(manufacturer.data());
    event.nodeId = mesh::read16(bytes + 5);
    event.nonce = mesh::read32(bytes + 7);
    strncpy(event.address, device->getAddress().toString().c_str(), sizeof(event.address) - 1);
    xQueueSend(activeImpl->events, &event, 0);
  }
};

static ServerCallbacks serverCallbacks;
static ClientCallbacks clientCallbacks;
static RxCallbacks rxCallbacks;
static ScanCallbacks scanCallbacks;

static void remoteNotification(NimBLERemoteCharacteristic* characteristic, uint8_t* data,
                               size_t length, bool) {
  if (activeImpl == nullptr) return;
  NimBLEClient* client = characteristic->getClient();
  if (client != nullptr) {
    activeImpl->enqueuePacket(client->getConnHandle(), data, length);
  }
}

static void copyString(char* destination, size_t destinationSize, const char* source) {
  if (source == nullptr) source = "";
  strncpy(destination, source, destinationSize - 1);
  destination[destinationSize - 1] = '\0';
}

void LampNode::Impl::begin() {
  activeImpl = this;
  startedAt = millis();
  bootNonce = esp_random();
  nextSequence = static_cast<uint16_t>(esp_random()) | 1;
  events = xQueueCreate(48, sizeof(Event));
  loadSettings();

  led_strip_config_t stripConfig = {};
  stripConfig.strip_gpio_num = board::STRIP_DATA_PIN;
  stripConfig.max_leds = board::STRIP_LED_COUNT;
  stripConfig.led_model = LED_MODEL_WS2812;
  stripConfig.color_component_format.format.r_pos = 1;
  stripConfig.color_component_format.format.g_pos = 0;
  stripConfig.color_component_format.format.b_pos = 2;
  stripConfig.color_component_format.format.bytes_per_color = 1;
  stripConfig.color_component_format.format.num_components = 3;
  led_strip_spi_config_t spiConfig = {};
  spiConfig.clk_src = SPI_CLK_SRC_DEFAULT;
  spiConfig.spi_bus = SPI2_HOST;
  spiConfig.flags.with_dma = 1;
  const esp_err_t stripResult = led_strip_new_spi_device(&stripConfig, &spiConfig, &strip);
  if (stripResult != ESP_OK) {
    Serial.printf("SPI DMA LED strip initialization failed: %d\n", stripResult);
  } else {
    led_strip_clear(strip);
  }
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(board::USER_LED_PIN, board::USER_LED_PWM_FREQUENCY, board::USER_LED_PWM_RESOLUTION);
#else
  ledcSetup(0, board::USER_LED_PWM_FREQUENCY, board::USER_LED_PWM_RESOLUTION);
  ledcAttachPin(board::USER_LED_PIN, 0);
#endif
  setBuiltin(0);

  String deviceName = settings.id == 0 ? String("Lamp-setup-") + String(bootNonce & 0xFFFF, HEX)
                                       : String("Lamp-") + settings.id;
  NimBLEDevice::init(deviceName.c_str());
  // Maximum BLE TX power for ESP32-C3 (+20 dBm) for advertising, scanning and connections.
  NimBLEDevice::setPower(20, NimBLETxPowerType::All);
  NimBLEDevice::setMTU(247);
  server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCallbacks);
  NimBLEService* service = server->createService(SERVICE_UUID);
  NimBLECharacteristic* rx = service->createCharacteristic(
      RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR, mesh::MAX_FRAME_SIZE);
  rx->setCallbacks(&rxCallbacks);
  tx = service->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY, mesh::MAX_FRAME_SIZE);
  service->start();
  server->start();

  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, true);
  scan->setActiveScan(true);
  scan->setInterval(200);
  scan->setWindow(60);
  scan->setMaxResults(0);
  scan->start(0, true, true);
  refreshAdvertising();
  autoIdNextAttempt = startedAt + AUTO_ID_FIRST_ATTEMPT_MS + bootNonce % 2500;

  configureArduinoOta();
  startWifi();
  xTaskCreate(animationTaskEntry, "lamp-animation", 4096, this, 3, &animationTaskHandle);
  Serial.printf("Lamp firmware %s, ID %u, nonce %08lX\n", ESP32_LAMP_FIRMWARE_VERSION,
                settings.id, static_cast<unsigned long>(bootNonce));
}

void LampNode::Impl::loop() {
  Event event;
  while (xQueueReceive(events, &event, 0) == pdTRUE) {
    handleEvent(event);
  }

  updateAutoId();
  connectToNeighbor();
  updateAdvertisingPolicy();
  updateWifi();
  updateTimeSync();

  const uint32_t now = millis();
  if (bleOtaActive && now - bleOtaLastProgress > 120000) {
    Update.abort();
    resetBleOtaMode();
    Serial.println("BLE OTA timed out");
  }
  if (!fastOtaActive && now - lastHeartbeat >= board::HEARTBEAT_INTERVAL_MS) {
    lastHeartbeat = now;
    heartbeat();
  }
   if (restartAt != 0 && static_cast<int32_t>(now - restartAt) >= 0) {
    ESP.restart();
  }
  delay(10);
}

void LampNode::Impl::loadSettings() {
  preferences.begin("lamp-mesh", false);
  const String serialized = preferences.getString("settings", "");
  if (serialized.isEmpty()) {
    saveSettings();
    return;
  }
  JsonDocument document;
  if (deserializeJson(document, serialized) != DeserializationError::Ok) {
    Serial.println("Stored settings are invalid; using defaults");
    return;
  }
  String error;
  if (!applyJsonSettings(document.as<JsonObjectConst>(), error)) {
    Serial.printf("Stored settings rejected: %s\n", error.c_str());
  }
}

bool LampNode::Impl::saveSettings() {
  JsonDocument document;
  settingsToJson(document, true);
  String serialized;
  serializeJson(document, serialized);
  return preferences.putString("settings", serialized) == serialized.length();
}

void LampNode::Impl::settingsToJson(JsonDocument& document, bool includeSecrets) {
  document["id"] = settings.id;
  document["name"] = settings.name;
  document["enabled"] = settings.enabled;
  document["brightness"] = settings.brightness;
  document["color"] = settings.color;
  document["animation"] = settings.animation;
  document["period"] = settings.periodMs;
  document["on"] = settings.onPercent;
  document["low"] = settings.lowPercent;
  document["high"] = settings.highPercent;
  document["mirror"] = settings.mirrorBuiltin;
  document["hide"] = settings.hideNonMaster;
  document["master"] = settings.master;
  document["wifiMode"] = settings.wifiMode;
  document["wifiSsid"] = settings.wifiSsid;
  document["wifiPassword"] = includeSecrets ? settings.wifiPassword : "";
  document["otaPassword"] = includeSecrets ? settings.otaPassword : "";
  document["fw"] = ESP32_LAMP_FIRMWARE_VERSION;
  document["ledCount"] = board::STRIP_LED_COUNT;
  document["connected"] = webConnected;
  const char* wifiStatus = "Off";
  if (settings.master && settings.wifiMode != 0) {
    if (wifiOtaActive) wifiStatus = "OTA update in progress";
    else if (wifiOtaStarted) wifiStatus = "ArduinoOTA ready";
    else if (settings.wifiMode == 1) wifiStatus = "Starting access point";
    else wifiStatus = WiFi.status() == WL_CONNECTED ? "Connected" : "Connecting";
  }
  document["wifiStatus"] = wifiStatus;
  String wifiIp = "—";
  if (settings.master && settings.wifiMode == 1 && WiFi.getMode() == WIFI_AP) {
    wifiIp = WiFi.softAPIP().toString();
  } else if (settings.master && settings.wifiMode == 2 && WiFi.status() == WL_CONNECTED) {
    wifiIp = WiFi.localIP().toString();
  }
  document["wifiIp"] = wifiIp;
  document["otaReady"] = wifiOtaStarted;
}

bool LampNode::Impl::applyJsonSettings(JsonObjectConst object, String& error) {
  if (object["id"].is<uint16_t>()) {
    const uint16_t id = object["id"].as<uint16_t>();
    if (id > 999) {
      error = "Node ID must be between 0 and 999";
      return false;
    }
    settings.id = id;
  }
  if (object["name"].is<const char*>()) {
    copyString(settings.name, sizeof(settings.name), object["name"].as<const char*>());
  }
  if (object["enabled"].is<bool>()) settings.enabled = object["enabled"].as<bool>();
  if (object["master"].is<bool>()) settings.master = object["master"].as<bool>();
  if (object["brightness"].is<uint8_t>()) settings.brightness = object["brightness"].as<uint8_t>();
  if (object["color"].is<const char*>()) {
    const char* color = object["color"].as<const char*>();
    if (strlen(color) != 7 || color[0] != '#') {
      error = "Color must use #RRGGBB format";
      return false;
    }
    copyString(settings.color, sizeof(settings.color), color);
  }
  if (object["animation"].is<uint8_t>()) {
    const uint8_t animation = object["animation"].as<uint8_t>();
    if (animation > 2) {
      error = "Unknown animation";
      return false;
    }
    settings.animation = animation;
  }
  if (object["period"].is<uint32_t>()) {
    const uint32_t period = object["period"].as<uint32_t>();
    if (period < 100 || period > 60000) {
      error = "Period must be between 100 and 60000 ms";
      return false;
    }
    settings.periodMs = period;
  }
  if (object["on"].is<uint8_t>()) settings.onPercent = min<uint8_t>(100, object["on"].as<uint8_t>());
  if (object["low"].is<uint8_t>()) settings.lowPercent = min<uint8_t>(100, object["low"].as<uint8_t>());
  if (object["high"].is<uint8_t>()) settings.highPercent = min<uint8_t>(100, object["high"].as<uint8_t>());
  if (object["mirror"].is<bool>()) settings.mirrorBuiltin = object["mirror"].as<bool>();
  if (object["hide"].is<bool>()) settings.hideNonMaster = object["hide"].as<bool>();
  if (object["wifiMode"].is<uint8_t>()) {
    const uint8_t mode = object["wifiMode"].as<uint8_t>();
    if (mode > 2) {
      error = "Wi-Fi mode must be off, AP, or STA";
      return false;
    }
    settings.wifiMode = mode;
  }
  if (object["wifiSsid"].is<const char*>()) {
    copyString(settings.wifiSsid, sizeof(settings.wifiSsid), object["wifiSsid"].as<const char*>());
  }
  if (object["wifiPassword"].is<const char*>()) {
    copyString(settings.wifiPassword, sizeof(settings.wifiPassword), object["wifiPassword"].as<const char*>());
  }
  if (object["otaPassword"].is<const char*>()) {
    copyString(settings.otaPassword, sizeof(settings.otaPassword), object["otaPassword"].as<const char*>());
  }
  return true;
}

void LampNode::Impl::sendConfig(uint16_t destination, uint16_t sequence) {
  JsonDocument document;
  settingsToJson(document, true);
  sendJson(mesh::CONFIG, destination, sequence, document);
}

void LampNode::Impl::sendError(uint16_t destination, uint16_t sequence, const String& error) {
  JsonDocument document;
  document["ok"] = false;
  document["error"] = error;
  sendJson(mesh::ERROR, destination, sequence, document);
}

void LampNode::Impl::sendAck(uint16_t destination, uint16_t sequence, const char* command) {
  JsonDocument document;
  document["ok"] = true;
  document["id"] = settings.id;
  if (command != nullptr) document["command"] = command;
  sendJson(mesh::ACK, destination, sequence, document);
}

void LampNode::Impl::sendJson(uint8_t type, uint16_t destination, uint16_t sequence,
                              JsonDocument& document) {
  uint8_t output[mesh::MAX_MESSAGE_SIZE];
  const size_t length = serializeJson(document, output, sizeof(output));
  if (length == 0 || length >= sizeof(output)) {
    Serial.println("JSON message too large");
    return;
  }
  sendMessage(type, destination, sequence, output, length);
}

void LampNode::Impl::sendMessage(uint8_t type, uint16_t destination, uint16_t sequence,
                                 const uint8_t* payload, size_t length) {
  if (length > mesh::MAX_MESSAGE_SIZE || (length > 0 && payload == nullptr)) return;
  if (sequence == 0) sequence = allocateSequence();
  remember(settings.id, sequence);

  if (length <= mesh::MAX_PAYLOAD) {
    mesh::Frame frame{type, 0, settings.id, destination, sequence,
                      board::DEFAULT_MESH_TTL, payload, length};
    sendFrame(frame);
    return;
  }

  const uint32_t expectedCrc = mesh::crc32(payload, length);
  for (size_t offset = 0; offset < length; offset += mesh::MAX_CHUNK_DATA) {
    const size_t partLength = min(mesh::MAX_CHUNK_DATA, length - offset);
    uint8_t part[mesh::MAX_PAYLOAD];
    part[0] = type;
    mesh::write16(part + 1, sequence);
    mesh::write16(part + 3, offset);
    mesh::write16(part + 5, length);
    mesh::write32(part + 7, expectedCrc);
    memcpy(part + mesh::CHUNK_HEADER_SIZE, payload + offset, partLength);
    const uint16_t chunkSequence = allocateSequence();
    remember(settings.id, chunkSequence);
    mesh::Frame frame{mesh::CHUNK, 0, settings.id, destination, chunkSequence,
                      board::DEFAULT_MESH_TTL, part, mesh::CHUNK_HEADER_SIZE + partLength};
    sendFrame(frame);
    delay(2);
  }
}

void LampNode::Impl::sendFrame(const mesh::Frame& frame, uint16_t excludedHandle) {
  uint8_t encoded[mesh::MAX_FRAME_SIZE];
  const size_t length = mesh::encodeFrame(frame, encoded, sizeof(encoded));
  if (length == 0) return;

  for (Link& link : links) {
    if (!link.used || link.handle == excludedHandle) continue;
    if (link.outgoing) {
      if (link.client != nullptr && link.client->isConnected() && link.rx != nullptr) {
        link.rx->writeValue(encoded, length, false);
      }
    } else if (tx != nullptr) {
      tx->notify(encoded, length, link.handle);
    }
    delay(2);
  }
}

void LampNode::Impl::forwardFrame(const mesh::Frame& frame, uint16_t incomingHandle) {
  if (frame.ttl <= 1) return;
  mesh::Frame forwarded = frame;
  forwarded.ttl--;
  sendFrame(forwarded, incomingHandle);
}

bool LampNode::Impl::wasSeen(uint16_t source, uint16_t sequence) {
  for (const SeenMessage& message : seen) {
    if (message.sequence == sequence && message.source == source) return true;
  }
  return false;
}

void LampNode::Impl::remember(uint16_t source, uint16_t sequence) {
  seen[seenPosition] = {source, sequence};
  seenPosition = (seenPosition + 1) % (sizeof(seen) / sizeof(seen[0]));
}

uint16_t LampNode::Impl::allocateSequence() {
  const uint16_t result = nextSequence++;
  if (nextSequence == 0) nextSequence = 1;
  return result;
}

Link* LampNode::Impl::linkByHandle(uint16_t handle) {
  for (Link& link : links) {
    if (link.used && link.handle == handle) return &link;
  }
  return nullptr;
}

Link* LampNode::Impl::linkByClient(NimBLEClient* client) {
  for (Link& link : links) {
    if (link.used && link.client == client) return &link;
  }
  return nullptr;
}

Link* LampNode::Impl::allocateLink() {
  for (Link& link : links) {
    if (!link.used) {
      link = Link{};
      link.used = true;
      link.lastSeen = millis();
      return &link;
    }
  }
  return nullptr;
}

size_t LampNode::Impl::outgoingLinkCount() {
  size_t count = 0;
  for (const Link& link : links) {
    if (link.used && link.outgoing) ++count;
  }
  return count;
}

bool LampNode::Impl::connectedToAddress(const String& address) {
  for (const Neighbor& neighbor : neighbors) {
    if (!neighbor.used || neighbor.address != address) continue;
    for (const Link& link : links) {
      if (link.used && link.peerId != 0 && link.peerId == neighbor.id) return true;
    }
  }
  return false;
}

bool LampNode::Impl::connectedToNode(uint16_t id) {
  for (const Link& link : links) {
    if (link.used && link.peerId == id) return true;
  }
  return false;
}

void LampNode::Impl::removeLink(uint16_t handle) {
  Link* link = linkByHandle(handle);
  if (link == nullptr) return;
  *link = Link{};
  webConnected = false;
  for (const Link& remaining : links) {
    if (remaining.used && remaining.web) webConnected = true;
  }
}

void LampNode::Impl::enqueuePacket(uint16_t handle, const uint8_t* data, size_t length) {
  if (events == nullptr || data == nullptr || length == 0 || length > mesh::MAX_FRAME_SIZE) return;
  Event event{};
  event.kind = EventKind::PACKET;
  event.handle = handle;
  event.receivedUs = esp_timer_get_time();
  event.length = length;
  memcpy(event.data, data, length);
  xQueueSend(events, &event, 0);
}

void LampNode::Impl::handleEvent(const Event& event) {
  switch (event.kind) {
    case EventKind::PACKET:
      handlePacket(event.handle, event.data, event.length, event.receivedUs);
      break;
    case EventKind::SCAN:
      handleScan(event);
      break;
    case EventKind::INCOMING_CONNECT: {
      Link* link = allocateLink();
      if (link == nullptr) {
        Serial.printf("Rejecting incoming BLE connection %u: no available link\n", event.handle);
        server->disconnect(event.handle);
        break;
      }
      link->handle = event.handle;
      link->outgoing = false;
      break;
    }
    case EventKind::INCOMING_DISCONNECT:
      removeLink(event.handle);
      break;
    case EventKind::OUTGOING_DISCONNECT: {
      Link* link = linkByClient(event.client);
      if (link != nullptr) removeLink(link->handle);
      break;
    }
  }
}

void LampNode::Impl::handleScan(const Event& event) {
  if (event.nonce == bootNonce) return;
  Neighbor* selected = nullptr;
  Neighbor* oldest = &neighbors[0];
  for (Neighbor& neighbor : neighbors) {
    if (neighbor.used && neighbor.address == event.address) {
      selected = &neighbor;
      break;
    }
    if (!neighbor.used && selected == nullptr) selected = &neighbor;
    if (neighbor.lastSeen < oldest->lastSeen) oldest = &neighbor;
  }
  if (selected == nullptr) selected = oldest;
  const bool isNew = !selected->used;
  selected->used = true;
  selected->id = event.nodeId;
  selected->nonce = event.nonce;
  selected->rssi = selected->lastSeen == 0 ? event.rssi : (selected->rssi * 3 + event.rssi) / 4;
  selected->addressType = event.addressType;
  selected->assigned = event.assigned;
  selected->lastSeen = millis();
  selected->address = event.address;
  if (isNew) {
    Serial.printf("Discovered node %u (%s) at %d dBm\n", event.nodeId,
                  event.assigned ? "assigned" : "candidate", event.rssi);
  }
  if (settings.id != 0 && event.assigned && event.nodeId == settings.id &&
      event.nonce < bootNonce) {
    resolveDuplicate(event.nonce);
  }
  if (candidateId != 0 && event.nodeId == candidateId &&
      (event.assigned || event.nonce < bootNonce)) {
    candidateConflict = true;
  }
}

void LampNode::Impl::handlePacket(uint16_t handle, const uint8_t* data, size_t length, int64_t receivedUs) {
  mesh::Frame frame;
  if (!mesh::decodeFrame(data, length, frame)) {
    Serial.println("Rejected invalid mesh frame");
    return;
  }
  incomingFrameTimeUs = receivedUs;
  handleFrame(frame, handle, true);
}

void LampNode::Impl::handleFrame(const mesh::Frame& frame, uint16_t incomingHandle, bool forward) {
  if (wasSeen(frame.source, frame.sequence)) return;
  remember(frame.source, frame.sequence);
  if (Link* link = linkByHandle(incomingHandle)) link->lastSeen = millis();

  const bool addressedHere = frame.destination == mesh::BROADCAST_ID ||
                             (settings.id != 0 && frame.destination == settings.id);
  if (forward && frame.type != mesh::WEB_HELLO && frame.ttl > 1 &&
      (!addressedHere || frame.destination == mesh::BROADCAST_ID || frame.destination == mesh::WEB_ID)) {
    forwardFrame(frame, incomingHandle);
  }
  if (!addressedHere) return;

  if (frame.type == mesh::CHUNK) {
    mesh::Frame complete;
    if (handleChunk(frame, complete)) handleMessage(complete, incomingHandle);
    return;
  }
  handleMessage(frame, incomingHandle);
}

bool LampNode::Impl::handleChunk(const mesh::Frame& frame, mesh::Frame& complete) {
  if (frame.payloadLength < mesh::CHUNK_HEADER_SIZE) return false;
  const uint8_t originalType = frame.payload[0];
  const uint16_t transfer = mesh::read16(frame.payload + 1);
  const uint16_t offset = mesh::read16(frame.payload + 3);
  const uint16_t total = mesh::read16(frame.payload + 5);
  const uint32_t expectedCrc = mesh::read32(frame.payload + 7);
  const size_t dataLength = frame.payloadLength - mesh::CHUNK_HEADER_SIZE;
  if (total <= mesh::MAX_PAYLOAD || total > mesh::MAX_MESSAGE_SIZE ||
      offset % mesh::MAX_CHUNK_DATA != 0 || offset + dataLength > total ||
      offset / mesh::MAX_CHUNK_DATA >= MAX_REASSEMBLY_CHUNKS ||
      (offset + mesh::MAX_CHUNK_DATA < total && dataLength != mesh::MAX_CHUNK_DATA)) {
    return false;
  }

  Reassembly* slot = nullptr;
  Reassembly* oldest = &reassembly[0];
  for (Reassembly& candidate : reassembly) {
    if (candidate.used && candidate.source == frame.source && candidate.transfer == transfer) {
      slot = &candidate;
      break;
    }
    if (!candidate.used && slot == nullptr) slot = &candidate;
    if (candidate.lastTouch < oldest->lastTouch) oldest = &candidate;
  }
  if (slot == nullptr) slot = oldest;
  if (slot->used && (slot->source != frame.source || slot->transfer != transfer ||
                     slot->total != total || slot->expectedCrc != expectedCrc)) {
    *slot = Reassembly{};
  }
  if (!slot->used) {
    *slot = Reassembly{};
    slot->used = true;
    slot->source = frame.source;
    slot->destination = frame.destination;
    slot->transfer = transfer;
    slot->total = total;
    slot->originalType = originalType;
    slot->expectedCrc = expectedCrc;
  }
  if (slot->originalType != originalType || slot->expectedCrc != expectedCrc) return false;

  const uint16_t chunkIndex = offset / mesh::MAX_CHUNK_DATA;
  if (!slot->present[chunkIndex]) {
    memcpy(slot->data + offset, frame.payload + mesh::CHUNK_HEADER_SIZE, dataLength);
    slot->present[chunkIndex] = true;
    slot->receivedBytes += dataLength;
    slot->receivedChunks++;
  }
  slot->lastTouch = millis();
  const uint8_t expectedChunks = (total + mesh::MAX_CHUNK_DATA - 1) / mesh::MAX_CHUNK_DATA;
  if (slot->receivedChunks != expectedChunks || slot->receivedBytes != total) return false;
  if (mesh::crc32(slot->data, total) != expectedCrc) {
    *slot = Reassembly{};
    return false;
  }

  complete = mesh::Frame{slot->originalType, 0, slot->source, slot->destination,
                         slot->transfer, frame.ttl, slot->data, slot->total};
  return true;
}

void LampNode::Impl::handleMessage(const mesh::Frame& frame, uint16_t incomingHandle) {
  if (frame.type == mesh::WEB_HELLO) {
    if (Link* link = linkByHandle(incomingHandle)) {
      link->web = true;
      link->lastSeen = millis();
    }
    webConnected = true;
    updateAdvertisingPolicy();
    sendConfig(mesh::WEB_ID, frame.sequence);
    return;
  }

  if (frame.type == mesh::HELLO) {
    if (Link* link = linkByHandle(incomingHandle)) {
      link->peerId = frame.source;
      link->web = false;
    }
    for (Neighbor& neighbor : neighbors) {
      if (neighbor.used && neighbor.id == frame.source) neighbor.wasConnected = true;
    }
    return;
  }

  if (frame.type == mesh::MASTER_CLAIM) {
    if (frame.source != settings.id && settings.master) {
      settings.master = false;
      saveSettings();
      stopWifi();
      updateAdvertisingPolicy();
      sendConfig(mesh::WEB_ID, allocateSequence());
    }
    return;
  }

  if (frame.type == mesh::HEARTBEAT) {
    JsonDocument document;
    if (deserializeJson(document, frame.payload, frame.payloadLength) == DeserializationError::Ok) {
      const uint32_t nonce = document["nonce"] | 0;
      if ((document["master"] | false) && settings.master && frame.source < settings.id) {
        settings.master = false;
        saveSettings();
        stopWifi();
        updateAdvertisingPolicy();
        sendConfig(mesh::WEB_ID, allocateSequence());
      }
      if (frame.source == settings.id && settings.id != 0 && nonce != bootNonce) {
        resolveDuplicate(nonce);
      }
      Neighbor* heartbeatNode = nullptr;
      Neighbor* oldest = &neighbors[0];
      for (Neighbor& neighbor : neighbors) {
        if (neighbor.used && neighbor.id == frame.source) heartbeatNode = &neighbor;
        if (neighbor.lastSeen < oldest->lastSeen) oldest = &neighbor;
      }
      if (heartbeatNode == nullptr) {
        for (Neighbor& neighbor : neighbors) {
          if (!neighbor.used) {
            heartbeatNode = &neighbor;
            break;
          }
        }
        if (heartbeatNode == nullptr) heartbeatNode = oldest;
        *heartbeatNode = Neighbor{};
        heartbeatNode->used = true;
        heartbeatNode->id = frame.source;
        heartbeatNode->assigned = true;
      }
      heartbeatNode->lastSeen = millis();
      heartbeatNode->nonce = nonce;
      if (candidateId != 0 && frame.source == candidateId) candidateConflict = true;
    }
    return;
  }

  if (frame.type == mesh::ID_CLAIM) {
    handleIdClaim(frame);
    return;
  }
  if (frame.type == mesh::TIME_SYNC) {
    handleTimeSync(frame);
    return;
  }
  if (frame.type == mesh::GET_CONFIG) {
    sendConfig(frame.source, frame.sequence);
    return;
  }
  if (frame.type == mesh::SET_CONFIG) {
    JsonDocument document;
    if (deserializeJson(document, frame.payload, frame.payloadLength) != DeserializationError::Ok) {
      sendError(frame.source, frame.sequence, "Invalid settings JSON");
      return;
    }
    const bool save = document["save"] | false;
    const uint16_t previousId = settings.id;
    const bool previousHide = settings.hideNonMaster;
    const uint8_t previousWifiMode = settings.wifiMode;
    const String previousWifiSsid = settings.wifiSsid;
    const String previousWifiPassword = settings.wifiPassword;
    const String previousOtaPassword = settings.otaPassword;
    String error;
    if (!applyJsonSettings(document.as<JsonObjectConst>(), error)) {
      sendError(frame.source, frame.sequence, error);
      return;
    }
    if (save && !saveSettings()) {
      sendError(frame.source, frame.sequence, "NVS write failed");
      return;
    }
    if (previousId != settings.id || previousHide != settings.hideNonMaster) refreshAdvertising();
    const bool wifiChanged = previousWifiMode != settings.wifiMode || previousWifiSsid != settings.wifiSsid ||
                             previousWifiPassword != settings.wifiPassword ||
                             previousOtaPassword != settings.otaPassword;
    if (wifiChanged) {
      stopWifi();
      startWifi();
    }
    sendConfig(frame.source, frame.sequence);
    return;
  }
  if (frame.type == mesh::GET_NEIGHBORS) {
    JsonDocument document;
    document["id"] = settings.id;
    JsonArray list = document["neighbors"].to<JsonArray>();
    uint16_t selected[4] = {};
    for (size_t position = 0; position < 4; ++position) {
      int best = -1;
      for (size_t i = 0; i < board::MAX_NEIGHBORS; ++i) {
        if (!neighbors[i].used || neighbors[i].id == 0 ||
            millis() - neighbors[i].lastSeen > board::NEIGHBOR_TIMEOUT_MS) continue;
        bool alreadySelected = false;
        for (size_t j = 0; j < position; ++j) {
          if (selected[j] == i) alreadySelected = true;
        }
        if (!alreadySelected && (best < 0 || neighbors[i].rssi > neighbors[best].rssi)) best = i;
      }
      if (best < 0) break;
      selected[position] = best;
      JsonArray entry = list.add<JsonArray>();
      entry.add(neighbors[best].id);
      entry.add(neighbors[best].rssi);
    }
    sendJson(mesh::NEIGHBORS, frame.source, frame.sequence, document);
    return;
  }
  if (frame.type == mesh::COMMAND) {
    handleCommand(frame);
    return;
  }
  if (frame.type == mesh::OTA_BEGIN) {
    handleOtaBegin(frame);
    return;
  }
  if (frame.type == mesh::OTA_DATA) {
    handleOtaData(frame);
    return;
  }
  if (frame.type == mesh::OTA_END) {
    handleOtaEnd(frame);
  }
}

void LampNode::Impl::handleCommand(const mesh::Frame& frame) {
  JsonDocument document;
  if (deserializeJson(document, frame.payload, frame.payloadLength) != DeserializationError::Ok) {
    sendError(frame.source, frame.sequence, "Invalid command JSON");
    return;
  }
  const String command = document["command"] | "";
  if (command == "identify") {
    const uint32_t duration = min<uint32_t>(30000, document["duration"] | 8000);
    identifyUntil = millis() + duration;
  } else if (command == "revert") {
    const uint16_t previousId = settings.id;
    const bool previousHide = settings.hideNonMaster;
    const uint8_t previousWifiMode = settings.wifiMode;
    const String previousWifiSsid = settings.wifiSsid;
    const String previousWifiPassword = settings.wifiPassword;
    const String previousOtaPassword = settings.otaPassword;
    loadSettings();
    if (previousId != settings.id || previousHide != settings.hideNonMaster) refreshAdvertising();
    if (previousWifiMode != settings.wifiMode || previousWifiSsid != settings.wifiSsid ||
        previousWifiPassword != settings.wifiPassword || previousOtaPassword != settings.otaPassword) {
      stopWifi();
      startWifi();
    }
  } else if (command == "showAll") {
    visibilityUntil = millis() + 120000;
    updateAdvertisingPolicy();
  } else if (command == "clearId") {
    settings.id = 0;
    saveSettings();
    candidateId = 0;
    autoIdNextAttempt = millis() + 1000;
  } else if (command == "setMaster") {
    const bool becomeMaster = document["master"] | true;
    settings.master = becomeMaster;
    if (!saveSettings()) {
      sendError(frame.source, frame.sequence, "Could not store master selection");
      return;
    }
    if (becomeMaster) {
      uint8_t claim[2];
      mesh::write16(claim, settings.id);
      sendMessage(mesh::MASTER_CLAIM, mesh::BROADCAST_ID, allocateSequence(), claim, sizeof(claim));
      startWifi();
    } else {
      stopWifi();
    }
    updateAdvertisingPolicy();
  } else if (command == "restart") {
    restartAt = millis() + 1000;
  } else {
    sendError(frame.source, frame.sequence, "Unknown command");
    return;
  }
  sendAck(frame.source, frame.sequence, command.c_str());
}

void LampNode::Impl::heartbeat() {
  if (settings.id == 0) return;
  JsonDocument document;
  document["id"] = settings.id;
  document["name"] = settings.name;
  document["nonce"] = bootNonce;
  document["fw"] = ESP32_LAMP_FIRMWARE_VERSION;
  document["color"] = settings.color;
  document["animation"] = settings.animation;
  document["master"] = settings.master;
  document["links"] = neighborCount();
  sendJson(mesh::HEARTBEAT, mesh::BROADCAST_ID, allocateSequence(), document);
}

void LampNode::Impl::advertiseHello() {
  const char payload = 0;
  sendMessage(mesh::HELLO, mesh::BROADCAST_ID, allocateSequence(),
              reinterpret_cast<const uint8_t*>(&payload), 0);
}

void LampNode::Impl::updateAutoId() {
  if (settings.id != 0) return;
  const uint32_t now = millis();
  if (candidateId == 0) {
    if (static_cast<int32_t>(now - autoIdNextAttempt) >= 0) chooseCandidateId();
    return;
  }
  if (candidateConflict) {
    candidateId = 0;
    candidateConflict = false;
    autoIdNextAttempt = now + 500 + bootNonce % 1500;
    refreshAdvertising();
    return;
  }
  if (now - candidateStarted >= AUTO_ID_CLAIM_QUIET_MS) {
    settings.id = candidateId;
    candidateId = 0;
    if (!saveSettings()) Serial.println("Failed to store automatically assigned ID");
    Serial.printf("Automatic ID assigned: %u\n", settings.id);
    refreshAdvertising();
    heartbeat();
  }
}

void LampNode::Impl::chooseCandidateId() {
  uint16_t maximum = 0;
  uint16_t strongestId = 0;
  int strongestRssi = -127;
  const uint32_t now = millis();
  for (const Neighbor& neighbor : neighbors) {
    if (!neighbor.used || neighbor.id == 0 || now - neighbor.lastSeen > board::NEIGHBOR_TIMEOUT_MS) continue;
    maximum = max(maximum, neighbor.id);
    if (neighbor.rssi > strongestRssi) {
      strongestRssi = neighbor.rssi;
      strongestId = neighbor.id;
    }
  }
  uint16_t candidate = strongestId == 0 ? 1 : strongestId + 1;
  if (candidate <= maximum) candidate = maximum + 1;
  if (candidate == 0 || candidate > 999) {
    autoIdNextAttempt = now + 10000;
    return;
  }
  candidateId = candidate;
  candidateNonce = bootNonce;
  candidateStarted = now;
  candidateConflict = false;
  refreshAdvertising();
  JsonDocument document;
  document["id"] = candidateId;
  document["nonce"] = candidateNonce;
  sendJson(mesh::ID_CLAIM, mesh::BROADCAST_ID, allocateSequence(), document);
  Serial.printf("Claiming automatic ID %u\n", candidateId);
}

void LampNode::Impl::handleIdClaim(const mesh::Frame& frame) {
  JsonDocument document;
  if (deserializeJson(document, frame.payload, frame.payloadLength) != DeserializationError::Ok) return;
  const uint16_t claimedId = document["id"] | 0;
  const uint32_t nonce = document["nonce"] | 0;
  if (claimedId == 0 || claimedId > 999 || nonce == bootNonce) return;
  if (settings.id == claimedId && settings.id != 0) {
    resolveDuplicate(nonce);
  } else if (candidateId == claimedId && nonce != candidateNonce) {
    if (nonce < candidateNonce) {
      candidateConflict = true;
    } else {
      JsonDocument claim;
      claim["id"] = candidateId;
      claim["nonce"] = candidateNonce;
      sendJson(mesh::ID_CLAIM, mesh::BROADCAST_ID, allocateSequence(), claim);
    }
  }
}

void LampNode::Impl::resolveDuplicate(uint32_t otherNonce) {
  if (otherNonce == 0 || otherNonce == bootNonce) return;
  if (otherNonce < bootNonce) {
    Serial.println("Duplicate ID lost to lower boot nonce; assigning a new ID");
    settings.id = 0;
    candidateId = 0;
    candidateConflict = false;
    autoIdNextAttempt = millis() + 1000 + bootNonce % 1000;
    saveSettings();
    refreshAdvertising();
  } else {
    heartbeat();
  }
}

void LampNode::Impl::refreshAdvertising() {
  if (server == nullptr) return;
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  if (advertising->isAdvertising()) advertising->stop();

  NimBLEAdvertisementData advertisement;
  advertisement.setCompleteServices(NimBLEUUID(SERVICE_UUID));
  NimBLEAdvertisementData response;
  String name = settings.id == 0 ? String("Lamp-setup-") + String(bootNonce & 0xFFFF, HEX)
                                 : String("Lamp-") + settings.id;
  response.setName(name.c_str());
  char manufacturer[12];
  manufacturer[0] = static_cast<char>(0xFF);
  manufacturer[1] = static_cast<char>(0xFF);
  manufacturer[2] = 'L';
  manufacturer[3] = 'M';
  manufacturer[4] = mesh::PROTOCOL_VERSION;
  mesh::write16(reinterpret_cast<uint8_t*>(manufacturer) + 5,
                candidateId == 0 ? settings.id : candidateId);
  mesh::write32(reinterpret_cast<uint8_t*>(manufacturer) + 7, bootNonce);
  manufacturer[11] = settings.id == 0 ? 0 : 1;
  response.setManufacturerData(std::string(manufacturer, sizeof(manufacturer)));
  advertising->setAdvertisementData(advertisement);
  advertising->setScanResponseData(response);
  updateAdvertisingPolicy();
}

void LampNode::Impl::updateAdvertisingPolicy() {
  if (server == nullptr) return;
  bool meshConnected = false;
  for (const Link& link : links) {
    if (link.used && !link.web && link.peerId != 0) meshConnected = true;
  }
  const bool visible = !settings.hideNonMaster || !meshConnected || settings.master || webConnected || settings.id == 0 ||
                       static_cast<int32_t>(visibilityUntil - millis()) > 0;
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  if (visible && !advertising->isAdvertising()) {
    advertising->start();
  } else if (!visible && advertising->isAdvertising()) {
    advertising->stop();
  }
}

void LampNode::Impl::connectToNeighbor() {
  const uint32_t now = millis();
  if (fastOtaActive || settings.id == 0 || now - startedAt < 9000 || now - lastConnectAttempt < 10000 ||
      outgoingLinkCount() >= board::MAX_OUTGOING_LINKS) return;
  lastConnectAttempt = now;

  int best = -1;
  for (size_t i = 0; i < board::MAX_NEIGHBORS; ++i) {
    const Neighbor& neighbor = neighbors[i];
    if (!neighbor.used || neighbor.id == 0 || neighbor.address.isEmpty() ||
        (webConnected && !neighbor.wasConnected) ||
        now - neighbor.lastSeen > board::NEIGHBOR_TIMEOUT_MS || connectedToNode(neighbor.id) ||
        bootNonce > neighbor.nonce) continue;
    if (best < 0 || neighbor.rssi > neighbors[best].rssi) best = i;
  }
  if (best >= 0) connectTo(neighbors[best]);
}

bool LampNode::Impl::connectTo(Neighbor& neighbor) {
  NimBLEScan* scan = NimBLEDevice::getScan();
  if (scan->isScanning()) scan->stop();
  NimBLEClient* client = NimBLEDevice::getDisconnectedClient();
  if (client == nullptr) {
    client = NimBLEDevice::createClient();
  }
  if (client == nullptr) {
    scan->start(0, true, true);
    return false;
  }
  client->setClientCallbacks(&clientCallbacks, false);
  client->setConnectionParams(24, 48, 0, 1000);
  client->setConnectTimeout(2000);
  NimBLEAddress address(std::string(neighbor.address.c_str()), neighbor.addressType);
  if (!client->connect(address, false, false, true)) {
    Serial.printf("Connection to node %u failed, error %d\n", neighbor.id, client->getLastError());
    scan->start(0, true, true);
    return false;
  }
  NimBLERemoteService* service = client->getService(SERVICE_UUID);
  NimBLERemoteCharacteristic* remoteRx = service == nullptr ? nullptr : service->getCharacteristic(RX_UUID);
  NimBLERemoteCharacteristic* remoteTx = service == nullptr ? nullptr : service->getCharacteristic(TX_UUID);
  if (remoteRx == nullptr || remoteTx == nullptr || !remoteTx->subscribe(true, remoteNotification)) {
    Serial.printf("Node %u did not expose the mesh service\n", neighbor.id);
    client->disconnect();
    scan->start(0, true, true);
    return false;
  }

  Link* link = allocateLink();
  if (link == nullptr) {
    client->disconnect();
    scan->start(0, true, true);
    return false;
  }
  link->outgoing = true;
  link->client = client;
  link->handle = client->getConnHandle();
  link->peerId = neighbor.id;
  link->rx = remoteRx;
  neighbor.wasConnected = true;
  advertiseHello();
  scan->start(0, true, true);
  Serial.printf("Connected to node %u at %d dBm\n", neighbor.id, neighbor.rssi);
  return true;
}

uint16_t LampNode::Impl::lowestKnownId() {
  uint16_t lowest = settings.id == 0 ? mesh::BROADCAST_ID : settings.id;
  const uint32_t now = millis();
  for (const Neighbor& neighbor : neighbors) {
    if (neighbor.used && neighbor.id != 0 && now - neighbor.lastSeen <= board::NEIGHBOR_TIMEOUT_MS) {
      lowest = min(lowest, neighbor.id);
    }
  }
  return lowest;
}

uint16_t LampNode::Impl::electedTimeRoot() {
  if (settings.id != 0 && settings.id <= lowestKnownId()) return settings.id;
  return timeRoot;
}

uint64_t LampNode::Impl::meshMicros() {
  portENTER_CRITICAL(&timeMux);
  const int64_t offset = timeOffsetUs;
  portEXIT_CRITICAL(&timeMux);
  return static_cast<uint64_t>(esp_timer_get_time() + offset);
}

uint32_t LampNode::Impl::meshMillis() {
  return meshMicros() / 1000;
}

void LampNode::Impl::updateTimeSync() {
  const uint32_t now = millis();
  if (fastOtaActive || settings.id == 0 || now - lastTimeSync < board::TIME_SYNC_INTERVAL_MS) return;
  lastTimeSync = now;
  if (settings.id != lowestKnownId()) return;
  uint8_t payload[10];
  mesh::write16(payload, settings.id);
  mesh::write64(payload + 2, meshMicros());
  timeRoot = settings.id;
  timeRootLastSeen = now;
  sendMessage(mesh::TIME_SYNC, mesh::BROADCAST_ID, allocateSequence(), payload, sizeof(payload));
}

void LampNode::Impl::handleTimeSync(const mesh::Frame& frame) {
  if (frame.payloadLength != 10 && frame.payloadLength != 6) return;
  const uint16_t root = mesh::read16(frame.payload);
  const uint64_t rootTimeUs = frame.payloadLength == 10
                                  ? mesh::read64(frame.payload + 2)
                                  : static_cast<uint64_t>(mesh::read32(frame.payload + 2)) * 1000;
  const uint32_t now = millis();
  if (timeRoot != mesh::BROADCAST_ID && root > timeRoot && now - timeRootLastSeen < 15000) return;
  const int64_t receivedUs = incomingFrameTimeUs == 0 ? esp_timer_get_time() : incomingFrameTimeUs;
  const uint8_t links = frame.ttl <= board::DEFAULT_MESH_TTL
                            ? board::DEFAULT_MESH_TTL - frame.ttl + 1
                            : 1;
  const int64_t estimatedRootUs = rootTimeUs + links * board::TIME_SYNC_LINK_COMPENSATION_US;
  const int64_t desiredOffset = estimatedRootUs - receivedUs;
  portENTER_CRITICAL(&timeMux);
  const int64_t delta = desiredOffset - timeOffsetUs;
  if (root != timeRoot || delta > 250000 || delta < -250000) {
    timeOffsetUs = desiredOffset;
  } else {
    timeOffsetUs += delta / 8;
  }
  portEXIT_CRITICAL(&timeMux);
  timeRoot = root;
  timeRootLastSeen = now;
}

uint8_t LampNode::Impl::neighborCount() {
  uint8_t count = 0;
  const uint32_t now = millis();
  for (const Neighbor& neighbor : neighbors) {
    if (neighbor.used && neighbor.id != 0 && now - neighbor.lastSeen <= board::NEIGHBOR_TIMEOUT_MS) ++count;
  }
  return count;
}

void LampNode::Impl::configureArduinoOta() {
  ArduinoOTA.setPort(3232);
  ArduinoOTA
      .onStart([this]() {
        wifiOtaActive = true;
        if (bleOtaActive) {
          Update.abort();
          resetBleOtaMode();
        }
        Serial.println("Wi-Fi OTA started");
      })
      .onEnd([this]() {
        wifiOtaActive = false;
        Serial.println("Wi-Fi OTA finished");
      })
      .onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("Wi-Fi OTA: %u%%\r", total == 0 ? 0 : progress * 100 / total);
      })
      .onError([this](ota_error_t error) {
        wifiOtaActive = false;
        Serial.printf("Wi-Fi OTA error %u\n", error);
      });
}

void LampNode::Impl::startWifi() {
  if (!settings.master || settings.wifiMode == 0 || wifiOtaStarted || WiFi.getMode() != WIFI_OFF) return;
  String hostname = String("lamp-") + settings.id;
  ArduinoOTA.setHostname(hostname.c_str());
  if (strlen(settings.otaPassword) > 0) ArduinoOTA.setPassword(settings.otaPassword);
  else ArduinoOTA.setPassword(nullptr);

  if (settings.wifiMode == 1) {
    String ssid = strlen(settings.wifiSsid) > 0 ? settings.wifiSsid : hostname + "-ota";
    const char* password = strlen(settings.wifiPassword) >= 8 ? settings.wifiPassword : nullptr;
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(ssid.c_str(), password)) {
      Serial.println("Failed to start OTA access point");
      WiFi.mode(WIFI_OFF);
      return;
    }
    ArduinoOTA.begin();
    wifiOtaStarted = true;
    Serial.printf("OTA AP %s, IP %s\n", ssid.c_str(), WiFi.softAPIP().toString().c_str());
  } else if (settings.wifiMode == 2 && strlen(settings.wifiSsid) > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(hostname.c_str());
    WiFi.begin(settings.wifiSsid, settings.wifiPassword);
    wifiRetryAt = millis() + 30000;
    Serial.printf("Connecting to Wi-Fi %s for OTA\n", settings.wifiSsid);
  }
}

void LampNode::Impl::stopWifi() {
  if (wifiOtaActive) return;
  if (wifiOtaStarted) ArduinoOTA.end();
  wifiOtaStarted = false;
  WiFi.disconnect();
  WiFi.mode(WIFI_OFF);
}

void LampNode::Impl::updateWifi() {
  if (!settings.master || settings.wifiMode == 0) {
    if (WiFi.getMode() != WIFI_OFF) stopWifi();
    return;
  }
  if (WiFi.getMode() == WIFI_OFF) startWifi();

  if (settings.wifiMode == 2 && WiFi.getMode() == WIFI_STA) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!wifiOtaStarted) {
        ArduinoOTA.begin();
        wifiOtaStarted = true;
        Serial.printf("Wi-Fi OTA ready at %s\n", WiFi.localIP().toString().c_str());
      }
      ArduinoOTA.handle();
    } else if (!wifiOtaActive && millis() - wifiRetryAt > 30000) {
      wifiRetryAt = millis();
      WiFi.disconnect();
      WiFi.begin(settings.wifiSsid, settings.wifiPassword);
    }
  } else if (settings.wifiMode == 1 && wifiOtaStarted) {
    ArduinoOTA.handle();
  }
}

void LampNode::Impl::setBuiltin(uint8_t duty) {
  const uint8_t output = board::USER_LED_ACTIVE_LOW ? 255 - duty : duty;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(board::USER_LED_PIN, output);
#else
  ledcWrite(0, output);
#endif
}

void LampNode::Impl::animationTaskEntry(void* argument) {
  static_cast<Impl*>(argument)->animationTask();
}

void LampNode::Impl::animationTask() {
  TickType_t lastWake = xTaskGetTickCount();
  const TickType_t framePeriod = pdMS_TO_TICKS(board::ANIMATION_FRAME_INTERVAL_MS);
  for (;;) {
    if (spiFrameInFlight && strip != nullptr) {
      led_strip_refresh_async_done(strip);
      spiFrameInFlight = false;
    }
    if (!fastOtaActive) {
      updateLeds();
      if (strip != nullptr) {
        spiFrameInFlight = led_strip_refresh_async(strip) == ESP_OK;
      }
    }
    vTaskDelayUntil(&lastWake, framePeriod);
  }
}

void LampNode::Impl::setStatusColor(uint8_t red, uint8_t green, uint8_t blue, uint8_t duty) {
  if (strip != nullptr) {
    const uint8_t scaledRed = red * duty / 255;
    const uint8_t scaledGreen = green * duty / 255;
    const uint8_t scaledBlue = blue * duty / 255;
    for (uint16_t i = 0; i < board::STRIP_LED_COUNT; ++i) {
      led_strip_set_pixel(strip, i, scaledRed, scaledGreen, scaledBlue);
    }
  }
  setBuiltin(duty);
}

void LampNode::Impl::updateLeds() {
  const uint32_t now = millis();
  if (identifyUntil != 0 && static_cast<int32_t>(identifyUntil - now) > 0) {
    const uint8_t phase = (now / 250) % 3;
    setStatusColor(phase == 0 ? 255 : 0, phase == 1 ? 255 : 0, phase == 2 ? 255 : 0, 220);
  } else if (identifyUntil != 0) {
    identifyUntil = 0;
  } else if (bleOtaActive || wifiOtaActive) {
    setStatusColor(180, 0, 255, (now / 150) % 2 ? 180 : 20);
  } else if (settings.id == 0) {
    setStatusColor(0, 40, 255, (now / 500) % 2 ? 140 : 0);
  } else if (settings.enabled) {
    const uint32_t period = max<uint32_t>(100, settings.periodMs);
    const uint64_t periodUs = static_cast<uint64_t>(period) * 1000;
    const uint64_t timeUs = meshMicros();
    uint64_t phase = timeUs % periodUs;
    if (settings.animation == 2) {
      uint16_t nodeCount = 1;
      uint16_t rank = 0;
      for (const Neighbor& neighbor : neighbors) {
        if (!neighbor.used || !neighbor.assigned || neighbor.id == 0 || neighbor.id == settings.id ||
            now - neighbor.lastSeen > board::NEIGHBOR_TIMEOUT_MS) continue;
        ++nodeCount;
        if (neighbor.id < settings.id) ++rank;
      }
      phase = (timeUs + periodUs - periodUs * rank / nodeCount) % periodUs;
    }
    float percentage = 0;
    if (settings.animation == 0) {
      percentage = phase < periodUs * settings.onPercent / 100 ? 100 : 0;
    } else {
      const float wave = 0.5f - 0.5f * cosf(2.0f * PI * phase / static_cast<float>(periodUs));
      percentage = settings.lowPercent + (settings.highPercent - settings.lowPercent) * wave;
    }
    const uint8_t duty = static_cast<uint8_t>(settings.brightness * percentage / 100.0f);
    const uint32_t rgb = strtoul(settings.color + 1, nullptr, 16);
    setStatusColor((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, duty);
    if (!settings.mirrorBuiltin) setBuiltin(0);
  } else {
    setStatusColor(0, 0, 0, 0);
  }
}

void LampNode::Impl::resetBleOtaMode() {
  bleOtaActive = false;
  fastOtaActive = false;
  bleOtaCompressed = false;
  bleOtaInflateDone = false;
  bleOtaDictOffset = 0;
}

void LampNode::Impl::sendOtaStatus(uint16_t destination, uint16_t sequence, bool ok,
                                   const char* error, bool done) {
  JsonDocument document;
  document["ok"] = ok;
  document["offset"] = bleOtaReceived;
  document["size"] = bleOtaSize;
  document["imageOffset"] = bleOtaImageReceived;
  document["imageSize"] = bleOtaImageSize;
  document["code"] = bleOtaErrorCode;
  document["done"] = done;
  if (error != nullptr) document["error"] = error;
  sendJson(mesh::OTA_STATUS, destination, sequence, document);
}

void LampNode::Impl::handleOtaBegin(const mesh::Frame& frame) {
  JsonDocument document;
  if (deserializeJson(document, frame.payload, frame.payloadLength) != DeserializationError::Ok) {
    sendOtaStatus(frame.source, frame.sequence, false, "Invalid OTA header");
    return;
  }
  const uint32_t size = document["size"] | 0;
  const uint32_t imageSize = document["imageSize"] | size;
  const uint32_t expectedCrc = document["crc"] | 0;
  const bool compressed = document["compressed"] | false;
  const bool fast = document["fast"] | false;
  if (wifiOtaActive) {
    sendOtaStatus(frame.source, frame.sequence, false, "Wi-Fi OTA is active");
    return;
  }
  if (bleOtaActive && size == bleOtaSize && imageSize == bleOtaImageSize &&
      expectedCrc == bleOtaExpectedCrc && compressed == bleOtaCompressed) {
    fastOtaActive = fast;
    sendOtaStatus(frame.source, frame.sequence, true);
    return;
  }
  if (bleOtaActive) {
    Update.abort();
    resetBleOtaMode();
  }
  bleOtaReceived = 0;
  bleOtaImageReceived = 0;
  bleOtaCrc = 0;
  bleOtaSize = size;
  bleOtaImageSize = imageSize;
  bleOtaExpectedCrc = expectedCrc;
  bleOtaErrorCode = 0;
  bleOtaCompressed = compressed;
  bleOtaInflateDone = false;
  bleOtaDictOffset = 0;
  if (compressed) {
    memset(bleOtaDict, 0, sizeof(bleOtaDict));
    tinfl_init(&bleOtaInflator);
  }
  if (size == 0 || imageSize == 0 || !Update.begin(imageSize)) {
    resetBleOtaMode();
    sendOtaStatus(frame.source, frame.sequence, false, "Update partition rejected image size");
    return;
  }
  bleOtaActive = true;
  fastOtaActive = fast;
  bleOtaLastProgress = millis();
  sendOtaStatus(frame.source, frame.sequence, true);
}

bool LampNode::Impl::writeOtaImage(const uint8_t* data, size_t length) {
  if (length == 0) return true;
  if (bleOtaImageReceived > bleOtaImageSize || length > bleOtaImageSize - bleOtaImageReceived) {
    bleOtaErrorCode = -100;
    return false;
  }
  if (Update.write(const_cast<uint8_t*>(data), length) != length) {
    bleOtaErrorCode = -101;
    return false;
  }
  bleOtaCrc = mesh::crc32Update(bleOtaCrc, data, length);
  bleOtaImageReceived += length;
  return true;
}

bool LampNode::Impl::writeCompressedOtaData(const uint8_t* data, size_t length) {
  size_t consumed = 0;
  const bool finalInput = bleOtaReceived + length == bleOtaSize;
  while (consumed < length) {
    if (bleOtaDictOffset >= sizeof(bleOtaDict)) {
      bleOtaErrorCode = -103;
      return false;
    }
    size_t inputLength = length - consumed;
    size_t outputLength = sizeof(bleOtaDict) - bleOtaDictOffset;
    const tinfl_status status = tinfl_decompress(
        &bleOtaInflator, data + consumed, &inputLength, bleOtaDict,
        bleOtaDict + bleOtaDictOffset, &outputLength,
        finalInput ? 0 : TINFL_FLAG_HAS_MORE_INPUT);
    if (inputLength > length - consumed || outputLength > sizeof(bleOtaDict) - bleOtaDictOffset) {
      bleOtaErrorCode = -104;
      Serial.printf("Invalid inflate state: offset %u, input %u, output %u\n",
                    bleOtaDictOffset, inputLength, outputLength);
      return false;
    }
    consumed += inputLength;
    if (!writeOtaImage(bleOtaDict + bleOtaDictOffset, outputLength)) return false;
    bleOtaDictOffset = (bleOtaDictOffset + outputLength) & (TINFL_LZ_DICT_SIZE - 1);
    if (status == TINFL_STATUS_DONE) {
      if (consumed != length) {
        bleOtaErrorCode = -102;
        return false;
      }
      bleOtaInflateDone = true;
      return true;
    }
    if (status == TINFL_STATUS_HAS_MORE_OUTPUT) continue;
    if (status == TINFL_STATUS_NEEDS_MORE_INPUT) return !finalInput;
    bleOtaErrorCode = status;
    return false;
  }
  return true;
}

void LampNode::Impl::handleOtaData(const mesh::Frame& frame) {
  if (!bleOtaActive || frame.payloadLength < 4) {
    sendOtaStatus(frame.source, frame.sequence, false, "OTA is not active");
    return;
  }
  const uint32_t offset = mesh::read32(frame.payload);
  if (offset < bleOtaReceived) {
    sendOtaStatus(frame.source, frame.sequence, true);
    return;
  }
  if (offset != bleOtaReceived) {
    sendOtaStatus(frame.source, frame.sequence, false, "Unexpected OTA offset");
    return;
  }
  const size_t length = frame.payloadLength - 4;
  const uint8_t* data = frame.payload + 4;
  const bool compressed = bleOtaCompressed;
  const bool writeOk = compressed ? writeCompressedOtaData(data, length)
                                  : writeOtaImage(data, length);
  if (!writeOk) {
    Update.abort();
    Serial.printf("BLE OTA failure %ld at compressed %lu, image %lu\n",
                  static_cast<long>(bleOtaErrorCode), static_cast<unsigned long>(bleOtaReceived),
                  static_cast<unsigned long>(bleOtaImageReceived));
    resetBleOtaMode();
    sendOtaStatus(frame.source, frame.sequence, false,
                  compressed ? "Decompression or flash write failed" : "Flash write failed");
    return;
  }
  bleOtaReceived += length;
  bleOtaLastProgress = millis();
  sendOtaStatus(frame.source, frame.sequence, true);
}

void LampNode::Impl::handleOtaEnd(const mesh::Frame& frame) {
  if (!bleOtaActive || frame.payloadLength != 4) {
    sendOtaStatus(frame.source, frame.sequence, false, "Invalid OTA finish request");
    return;
  }
  const uint32_t expectedCrc = mesh::read32(frame.payload);
  if (bleOtaReceived != bleOtaSize || bleOtaImageReceived != bleOtaImageSize ||
      (bleOtaCompressed && !bleOtaInflateDone) ||
      expectedCrc != bleOtaExpectedCrc || bleOtaCrc != expectedCrc) {
    Update.abort();
    resetBleOtaMode();
    sendOtaStatus(frame.source, frame.sequence, false, "Firmware size or CRC mismatch");
    return;
  }
  if (!Update.end() || !Update.isFinished()) {
    resetBleOtaMode();
    sendOtaStatus(frame.source, frame.sequence, false, "Could not finalize firmware");
    return;
  }
  resetBleOtaMode();
  sendOtaStatus(frame.source, frame.sequence, true, nullptr, true);
  restartAt = millis() + 1800;
}

LampNode::LampNode() : impl(new Impl) {}

LampNode::~LampNode() {
  delete impl;
}

void LampNode::begin() {
  impl->begin();
}

void LampNode::loop() {
  impl->loop();
}
