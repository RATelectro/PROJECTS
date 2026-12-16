// ble_proto.cpp — BLE (Nordic UART Service) transport, command protocol,
// settings persistence in NVS.
//
// Webapp -> lamp : newline-terminated JSON objects, written in <=18-byte chunks:
//   {"t":"mode","v":0..10}
//   {"t":"speed","v":0..255}
//   {"t":"bri","v":1..255}
//   {"t":"color","v":"#RRGGBB"}
//   {"t":"pal","a":1..10,"v":0..23}     palette for animation a
//   {"t":"shift","a":1..10,"v":0..255}  hue shift for animation a
//   {"t":"timer","i":0..3,"en":0/1,"hh":0..23,"mm":0..59,"mode":0..10,"bri":1..255}
//   {"t":"time","hh":..,"mm":..,"ss":..}  sync the lamp clock
//   {"t":"get"}                          request full state
//
// Lamp -> webapp : {"t":"state", ...} JSON, pushed as <=18-byte notify chunks.
#include "lamp.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <Preferences.h>

#define LAMP_SERVICE_UUID "6e400001-b5a3-f393-e0e9-e50e24dcca9e"
#define LAMP_RX_UUID      "6e400002-b5a3-f393-e0e9-e50e24dcca9e" // webapp writes here
#define LAMP_TX_UUID      "6e400003-b5a3-f393-e0e9-e50e24dcca9e" // lamp notifies here
#define DEVICE_NAME       "RGB-Lamp-28"

static BLEServer *gServer = nullptr;
static BLECharacteristic *gTxChar = nullptr;
static bool gConnected = false;
static String gRxBuf;

// ------------------------------------------------------------- helpers
// Minimal flat-JSON readers (objects produced by the webapp only).
static bool jfind(const String &s, const char *key, String &out) {
  String pat = "\""; pat += key; pat += "\"";
  int p = s.indexOf(pat);
  if (p < 0) return false;
  p = s.indexOf(':', p + pat.length());
  if (p < 0) return false;
  p++;
  while (p < (int)s.length() && s[p] == ' ') p++;
  if (p >= (int)s.length()) return false;
  if (s[p] == '"') {
    int e = s.indexOf('"', p + 1);
    if (e < 0) return false;
    out = s.substring(p + 1, e);
    return true;
  }
  int e = p;
  while (e < (int)s.length() && (isDigit((int)s[e]) || s[e] == '-' || s[e] == '+')) e++;
  out = s.substring(p, e);
  return out.length() > 0;
}

static long jnum(const String &s, const char *key, long def) {
  String v;
  if (!jfind(s, key, v)) return def;
  return v.toInt();
}

// ------------------------------------------------------------ BLE glue
class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { gConnected = true; }
  void onDisconnect(BLEServer *srv) override {
    gConnected = false;
    srv->getAdvertising()->start();
  }
};

class RxCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *ch) override {
    gRxBuf += ch->getValue().c_str(); // std::string (core 2.x) or String (core 3.x)
    if (gRxBuf.length() > 512) gRxBuf.remove(512);
  }
};

// --------------------------------------------------------- persistence
void saveSettings() {
  Preferences p;
  if (!p.begin("lamp", false)) return;
  p.putUChar("mode", gMode);
  p.putUChar("speed", gSpeed);
  p.putUChar("bri", gBrightness);
  uint8_t r, g, b;
  lampGetColor(r, g, b);
  uint32_t rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  p.putUInt("color", rgb);
  p.putBytes("pal", gPalette, sizeof(gPalette));
  p.putBytes("shift", gHueShift, sizeof(gHueShift));
  p.putBytes("timers", gTimers, sizeof(gTimers));
  p.end();
}

static void loadSettings() {
  Preferences p;
  if (!p.begin("lamp", true)) return;
  gMode       = p.getUChar("mode", gMode);
  gSpeed      = p.getUChar("speed", gSpeed);
  gBrightness = p.getUChar("bri", gBrightness);
  uint32_t rgb = p.getUInt("color", 0xFF5A00);
  lampSetColor((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
  // getBytes keeps the compiled-in defaults when the key does not exist yet
  p.getBytes("pal", gPalette, sizeof(gPalette));
  p.getBytes("shift", gHueShift, sizeof(gHueShift));
  p.getBytes("timers", gTimers, sizeof(gTimers));
  p.end();
  applySettings();
}

// ------------------------------------------------------------- notify
void notifyState() {
  if (!gConnected || !gTxChar) return;
  uint8_t h, m, s;
  timeGet(h, m, s);
  char buf[8];
  lampColorHex(buf);

  String st;
  st.reserve(430);
  st = "{\"t\":\"state\",\"mode\":";
  st += gMode;
  st += ",\"speed\":";
  st += gSpeed;
  st += ",\"bri\":";
  st += gBrightness;
  st += ",\"color\":\"#";
  st += buf;
  st += "\",\"pal\":[";
  for (uint8_t i = 0; i < NUM_MODES; i++) { if (i) st += ','; st += gPalette[i]; }
  st += "],\"shift\":[";
  for (uint8_t i = 0; i < NUM_MODES; i++) { if (i) st += ','; st += gHueShift[i]; }
  st += "],\"timers\":[";
  for (uint8_t i = 0; i < NUM_TIMERS; i++) {
    const TimerEntry &e = gTimers[i];
    st += "{\"en\":";
    st += e.enabled;
    st += ",\"hh\":";
    st += e.hour;
    st += ",\"mm\":";
    st += e.minute;
    st += ",\"mode\":";
    st += e.mode;
    st += ",\"bri\":";
    st += e.bri;
    st += '}';
    if (i + 1 < NUM_TIMERS) st += ',';
  }
  st += "],\"time\":\"";
  if (gTimeValid) {
    snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
    st += buf;
  }
  st += "\",\"timeok\":";
  st += gTimeValid ? 1 : 0;
  st += '}';

  // notify in 18-byte chunks (safe within the default 23-byte BLE MTU)
  for (size_t i = 0; i < st.length(); i += 18) {
    size_t n = min((size_t)18, st.length() - i);
    gTxChar->setValue((uint8_t *)(st.c_str() + i), n);
    gTxChar->notify();
    delay(6);
  }
}

// ----------------------------------------------------------- commands
static void handleLine(String line) {
  line.trim();
  if (!line.startsWith("{")) return;
  String t;
  if (!jfind(line, "t", t)) return;
  bool changed = true;

  if (t == "mode") {
    gMode = (uint8_t)jnum(line, "v", gMode);
  } else if (t == "speed") {
    gSpeed = (uint8_t)jnum(line, "v", gSpeed);
  } else if (t == "bri") {
    gBrightness = (uint8_t)jnum(line, "v", gBrightness);
  } else if (t == "color") {
    String hx;
    if (jfind(line, "v", hx)) {
      hx.trim();
      if (hx.startsWith("#")) hx.remove(0, 1);
      if (hx.length() >= 6) {
        long v = strtol(hx.c_str(), nullptr, 16);
        lampSetColor((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
      }
    }
  } else if (t == "pal") {
    uint8_t a = (uint8_t)jnum(line, "a", gMode);
    if (a >= 1 && a <= NUM_ANIMS)
      gPalette[a] = (uint8_t)jnum(line, "v", gPalette[a]) % NUM_PALETTES;
  } else if (t == "shift") {
    uint8_t a = (uint8_t)jnum(line, "a", gMode);
    if (a >= 1 && a <= NUM_ANIMS)
      gHueShift[a] = (uint8_t)jnum(line, "v", gHueShift[a]);
  } else if (t == "timer") {
    uint8_t i = (uint8_t)jnum(line, "i", 255);
    if (i < NUM_TIMERS) {
      TimerEntry &e = gTimers[i];
      e.enabled = jnum(line, "en", e.enabled) ? 1 : 0;
      e.hour   = constrain((int)jnum(line, "hh", e.hour), 0, 23);
      e.minute = constrain((int)jnum(line, "mm", e.minute), 0, 59);
      e.mode   = constrain((int)jnum(line, "mode", e.mode), 0, (int)NUM_MODES - 1);
      e.bri    = constrain((int)jnum(line, "bri", e.bri), 1, 255);
      timersResetApplied();
    }
  } else if (t == "time") {
    timeSet((uint8_t)jnum(line, "hh", 0), (uint8_t)jnum(line, "mm", 0),
            (uint8_t)jnum(line, "ss", 0));
    changed = false;
  } else if (t == "get") {
    changed = false;
  } else {
    changed = false;
  }

  applySettings();
  if (changed) saveSettings();
  notifyState();
}

// -------------------------------------------------------------- setup
void bleInit() {
  loadSettings();
  BLEDevice::init(DEVICE_NAME);
  gServer = BLEDevice::createServer();
  gServer->setCallbacks(new ServerCB());

  BLEService *svc = gServer->createService(LAMP_SERVICE_UUID);
  gTxChar = svc->createCharacteristic(LAMP_TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  gTxChar->addDescriptor(new BLE2902());
  BLECharacteristic *rx =
      svc->createCharacteristic(LAMP_RX_UUID, BLECharacteristic::PROPERTY_WRITE);
  rx->setCallbacks(new RxCB());
  svc->start();

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(LAMP_SERVICE_UUID);
  adv->setScanResponse(true);
  adv->start();
}

void bleTick() {
  int nl = gRxBuf.indexOf('\n');
  while (nl >= 0) {
    String line = gRxBuf.substring(0, nl);
    gRxBuf.remove(0, nl + 1);
    handleLine(line);
    nl = gRxBuf.indexOf('\n');
  }
}

bool bleConnected() { return gConnected; }
