// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "lang.h"
#include "comms.h"
#include "app.h"
#include "aprs.h"
#include "board.h"
#include "config.h"
#include "display.h"
#include "airtime.h"
#include "kiss.h"
#include "peripherals.h"
#include "radio.h"
#include "state.h"
#include <ArduinoJson.h>
#include <bluefruit.h>

namespace Comms {

static BLEUart bleuart;
static String usbLine, bleLine;
static const size_t MAX_LINE = 2048;

// ---------------------------------------------------------------- TNC KISS por BLE
// Spec BLE-KISS (github.com/hessu/aprs-specs, BLE-KISS-API.md): la usan la app de aprs.fi
// (iOS y Android), PocketPacket, RadioMail... UUID en orden de bytes de BLE (al revés).
static const uint8_t KTS_SERVICE[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,
                                        0xc9, 0x46, 0x2a, 0xba, 0x01, 0x00, 0x00, 0x00};
static const uint8_t KTS_TX[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,  // app -> TNC
                                   0xc9, 0x46, 0x2a, 0xba, 0x02, 0x00, 0x00, 0x00};
static const uint8_t KTS_RX[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,  // TNC -> app
                                   0xc9, 0x46, 0x2a, 0xba, 0x03, 0x00, 0x00, 0x00};
static BLEService kissSvc(KTS_SERVICE);
static BLECharacteristic kissTx(KTS_TX), kissRx(KTS_RX);
static Kiss::Decoder kissDec;
// Lo que escribe la app llega en la tarea BLE: se guarda aquí y se procesa en poll()
static uint8_t kissIn[1024];
static volatile uint16_t kissHead = 0, kissTail = 0;

static void onKissWrite(uint16_t, BLECharacteristic*, uint8_t* data, uint16_t len) {
  for (uint16_t i = 0; i < len; ++i) {
    uint16_t next = (kissHead + 1) % sizeof(kissIn);
    if (next == kissTail) break;  // lleno: se pierde el resto (la app reenviará)
    kissIn[kissHead] = data[i];
    kissHead = next;
  }
}

static bool kissOn() { return cfg.ble.enabled && cfg.ble.kiss; }

void kissRxPacket(const Aprs::Packet& p) {
  if (!kissOn() || !Bluefruit.connected() || !kissRx.notifyEnabled()) return;
  uint8_t ax[340], k[2 * 340 + 3];
  size_t n;
  if (!Kiss::toAx25(p, ax, sizeof(ax), n)) return;  // p.ej. origen de más de 6 letras
  size_t kn = Kiss::encode(ax, n, k, sizeof(k));
  // notify() recorta a maxLen (244) antes de trocear según el MTU: los trozos, aquí
  for (size_t i = 0; i < kn; i += 244) kissRx.notify(k + i, min((size_t)244, kn - i));
}

static void kissPoll() {
  while (kissTail != kissHead) {
    uint8_t b = kissIn[kissTail];
    kissTail = (kissTail + 1) % sizeof(kissIn);
    if (!kissDec.feed(b)) continue;
    Aprs::Packet p;
    if (!Kiss::fromAx25(kissDec.frame(), kissDec.length(), p)) {
      log(TR("KISS: trama no APRS, ignorada", "KISS: non-APRS frame, ignored"));
      continue;
    }
    String tnc2 = Aprs::toTnc2(p);
    bool ok = App::sendRaw(tnc2);
    log(String(ok ? "KISS -> radio: " : TR("KISS sin enviar (solo RX, bateria o radio): ", "KISS not sent (RX only, battery or radio): ")) + tnc2);
  }
}

static void send(JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  out += '\n';
  if (Serial) Serial.print(out);
  if (cfg.ble.enabled && Bluefruit.connected() && bleuart.notifyEnabled())
    bleuart.write((const uint8_t*)out.c_str(), out.length());
}

static void reply(const char* evt, const char* msg = nullptr) {
  JsonDocument d;
  d["evt"] = evt;
  if (msg) d["msg"] = msg;
  send(d);
}

void log(const String& msg) {
  JsonDocument d;
  d["evt"] = "log";
  d["msg"] = msg;
  send(d);
}

void emitRx(const String& tnc2, float rssi, float snr) {
  JsonDocument d;
  d["evt"] = "rx";
  d["pkt"] = tnc2;
  d["rssi"] = rssi;
  d["snr"] = snr;
  send(d);
}

void emitTx(const String& tnc2, const char* kind) {
  JsonDocument d;
  d["evt"] = "tx";
  d["kind"] = kind;
  d["pkt"] = tnc2;
  send(d);
}

void emitStatus() {
  JsonDocument d;
  d["evt"] = "status";
  d["mode"] = ConfigStore::modeName(cfg.mode);
  d["tx"] = ConfigStore::canTransmit();
  d["call"] = ConfigStore::myCall();
  d["radio"] = Radio::chipName();
  d["bandOk"] = Radio::bandOk();
  d["uptime"] = millis() / 1000;
  JsonObject g = d["gps"].to<JsonObject>();
  g["on"] = Gps::powered();
  g["present"] = Gps::present();
  g["fix"] = Gps::hasFix();
  g["sats"] = Gps::sats();
  if (Gps::hasFix()) {
    g["lat"] = Gps::lat();
    g["lon"] = Gps::lon();
    g["alt"] = Gps::altM();
    g["speed"] = Gps::speedKmh();
  }
  JsonObject b = d["battery"].to<JsonObject>();
  b["v"] = Battery::volts();
  b["pct"] = Battery::percent();
  b["low"] = st.lowBat;
  JsonObject air = d["air"].to<JsonObject>();  // % de la última hora
  air["ch"] = roundf(Airtime::channelPct() * 10) / 10;
  air["tx"] = roundf(Airtime::txPct() * 10) / 10;
  JsonObject s = d["sensor"].to<JsonObject>();
  s["type"] = Sensors::name();
  if (Sensors::hasTemp()) s["t"] = Sensors::tempC();
  if (Sensors::hasHum()) s["h"] = Sensors::hum();
  if (Sensors::hasPress()) s["p"] = Sensors::hPa();
  d["display"] = Display::present();
  JsonObject c = d["counters"].to<JsonObject>();
  c["rx"] = st.rx;
  c["tx"] = st.tx;
  c["digi"] = st.digi;
  c["gpsSkipped"] = st.gpsSkipped;
  send(d);
}

static void sendConfig() {
  JsonDocument d;
  d["evt"] = "config";
  ConfigStore::toJson(d["config"].to<JsonObject>());
  send(d);
}

static void handle(const String& line) {
  JsonDocument in;
  if (deserializeJson(in, line)) {
    reply("error", TR("JSON no valido", "invalid JSON"));
    return;
  }
  const char* cmd = in["cmd"] | "";

  if (!strcmp(cmd, "hello")) {
    JsonDocument d;
    d["evt"] = "hello";
    d["fw"] = "chirptenna-aprs";
    d["name"] = CHIRP_NAME_LONG;
    d["version"] = CHIRP_FW_VERSION;
    d["lang"] = CHIRP_LANG;  // idioma de la pantalla; la web actualiza al mismo
    d["board"] = CHIRP_BOARD_NAME;
    d["gpsSwitch"] = Gps::canSwitch();  // si no, la web sólo ofrece «siempre encendido» o sin GPS
    d["radio"] = Radio::chipName();
    d["maxPower"] = Radio::maxPower();
    // Por banda, para que la web limite la potencia y avise si el chip no tiene la banda
    JsonObject bands = d["bands"].to<JsonObject>();
    if (Radio::bands() & Radio::BAND_SUB) {
      bands["sub"]["min"] = Radio::minPowerSub();
      bands["sub"]["max"] = Radio::maxPowerSub();
    }
    if (Radio::bands() & Radio::BAND_2G4) {
      bands["g24"]["min"] = Radio::minPower2g4();
      bands["g24"]["max"] = Radio::maxPower2g4();
    }
    if (Radio::sx1280()) d["pa24Max"] = SX128X_PA_MAX_POWER;  // tope con PA externo
    send(d);
  } else if (!strcmp(cmd, "get")) {
    sendConfig();
  } else if (!strcmp(cmd, "set")) {
    bool radioChanged = ConfigStore::fromJson(in["config"].as<JsonObjectConst>());
    ConfigStore::save();
    App::onConfigChanged(radioChanged);
    sendConfig();
  } else if (!strcmp(cmd, "status")) {
    emitStatus();
  } else if (!strcmp(cmd, "mode")) {
    OpMode m = cfg.mode;
    ConfigStore::parseMode(in["mode"] | (const char*)nullptr, m);
    if (!in["tx"].isNull()) {
      bool tx = in["tx"].as<bool>();
      if (tx && !Aprs::callsignValid(cfg.callsign)) {
        reply("error", TR("sin indicativo valido: solo escucha", "no valid callsign: listen only"));
        return;
      }
      cfg.txEnabled = tx;
    }
    App::setMode(m);
  } else if (!strcmp(cmd, "beacon")) {
    reply(App::beaconNow() ? "ok" : "error", TR("baliza", "beacon"));
  } else if (!strcmp(cmd, "msg")) {
    bool ok = App::sendMessage(in["to"] | "", in["text"] | "");
    reply(ok ? "ok" : "error", TR("mensaje", "message"));
  } else if (!strcmp(cmd, "raw")) {
    reply(App::sendRaw(in["tnc2"] | "") ? "ok" : "error", "raw");
  } else if (!strcmp(cmd, "reboot")) {
    reply("ok", TR("reiniciando", "restarting"));
    delay(200);
    NVIC_SystemReset();
  } else if (!strcmp(cmd, "dfu")) {
    // "serial": bootloader por puerto serie (actualización automática desde la web)
    // "uf2" (por defecto): aparece la unidad USB para arrastrar el .uf2
    bool serialDfu = !strcmp(in["mode"] | "uf2", "serial");
    reply("ok", serialDfu ? TR("bootloader serie", "serial bootloader") : TR("modo UF2", "UF2 mode"));
    Serial.flush();
    delay(300);
    if (serialDfu) enterSerialDfu();
    else enterUf2Dfu();
  } else if (!strcmp(cmd, "factory")) {
    ConfigStore::factoryReset();
    reply("ok", TR("valores de fabrica; reiniciando", "factory defaults; restarting"));
    delay(200);
    NVIC_SystemReset();
  } else {
    reply("error", TR("comando desconocido", "unknown command"));
  }
}

static void feed(String& buf, int c) {
  if (c == '\n' || c == '\r') {
    buf.trim();
    if (buf.length()) handle(buf);
    buf = "";
  } else if (buf.length() < MAX_LINE) {
    buf += (char)c;
  }
}

bool bleConnected() { return cfg.ble.enabled && Bluefruit.connected(); }

void begin() {
  if (!cfg.ble.enabled) return;
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);
  Bluefruit.begin();
  Bluefruit.setTxPower(4);
  char name[28];
  snprintf(name, sizeof(name), CHIRP_NAME_SHORT "-%04X",(unsigned)(NRF_FICR->DEVICEADDR[0] & 0xFFFF));
  Bluefruit.setName(name);
  bleuart.begin();
  if (kissOn()) {
    kissSvc.begin();
    kissTx.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
    kissTx.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
    kissTx.setMaxLen(244);
    kissTx.setWriteCallback(onKissWrite);
    kissTx.begin();
    kissRx.setProperties(CHR_PROPS_NOTIFY | CHR_PROPS_READ);
    kissRx.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
    kissRx.setMaxLen(244);
    kissRx.begin();
  }
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  // Solo cabe un UUID de 128 bits en el anuncio: el de KISS, que es por el que buscan las
  // apps. La web encuentra el equipo por el nombre y pide el NUS como servicio opcional.
  if (kissOn()) Bluefruit.Advertising.addService(kissSvc);
  else Bluefruit.Advertising.addService(bleuart);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(160, 800);  // 100 ms .. 500 ms
  Bluefruit.Advertising.setFastTimeout(30);
  Bluefruit.Advertising.start(0);
}

void poll() {
  while (Serial.available()) feed(usbLine, Serial.read());
  if (cfg.ble.enabled)
    while (bleuart.available()) feed(bleLine, bleuart.read());
  if (kissOn()) kissPoll();
}

}  // namespace Comms
