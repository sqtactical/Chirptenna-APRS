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
#include "ble_link.h"
#include "net.h"
#include "platform.h"
#include <ArduinoJson.h>
#if defined(CHIRP_ESP32) && ARDUINO_USB_CDC_ON_BOOT && !ARDUINO_USB_MODE
#include "esp32-hal-tinyusb.h"
#define CHIRP_USB_OTG
#endif

namespace Comms {

static String usbLine, bleLine;
static const size_t MAX_LINE = 4096;  // la configuración entera, con todos los textos llenos

// ---------------------------------------------------------------- TNC KISS por BLE
// Spec BLE-KISS (github.com/hessu/aprs-specs, BLE-KISS-API.md): la usan la app de aprs.fi
// (iOS y Android), PocketPacket, RadioMail... El servicio está en ble_nrf52.cpp / ble_esp32.cpp.
static Kiss::Decoder kissDec;

// ¿Hay un programa con el puerto USB abierto? En las S3 con USB nativo (TinyUSB) no vale «Serial»:
// si el PC activa RTS antes que DTR, Arduino lo toma por el principio de un reinicio al bootloader
// y no lo da nunca por conectado, así que el equipo oía a la web pero no contestaba. Basta con DTR.
static bool usbOpen() {
#if defined(CHIRP_USB_OTG)
  return tud_cdc_connected();
#else
  return (bool)Serial;
#endif
}

static bool kissOn() { return cfg.ble.enabled && cfg.ble.kiss; }

// ---------------------------------------------------------------- TNC KISS por USB
// Para APRSdroid por cable OTG (y cualquier programa KISS por puerto serie). El mismo puerto
// sirve a la web: arranca en KISS si usb.kiss; una línea JSON lo pasa a JSON y un FEND a KISS.
// En KISS no sale ningún JSON por USB (el programa lo tomaría por tramas rotas).
static bool usbKiss = false;
static Kiss::Decoder usbDec;
static uint16_t usbKissBytes = 0;  // bytes de la trama KISS en curso (0 = fuera de trama)
static bool usbInKiss = false;

void kissFrameIn(const uint8_t* f, size_t len, const char* via) {
  Aprs::Packet p;
  if (!Kiss::fromAx25(f, len, p)) {
    log(String(via) + TR(": trama no APRS, ignorada", ": non-APRS frame, ignored"));
    return;
  }
  String tnc2 = Aprs::toTnc2(p);
  bool ok = App::sendRaw(tnc2);
  log(String(via) + (ok ? " -> radio: " : TR(" sin enviar (solo RX, bateria o radio): ", " not sent (RX only, battery or radio): ")) + tnc2);
}

void kissRxPacket(const Aprs::Packet& p) {
  bool ble = kissOn() && Ble::kissReady();
  bool usb = usbKiss && usbOpen();
  if (!ble && !usb && !Net::wifiUp()) return;
  uint8_t ax[340], k[2 * 340 + 3];
  size_t n;
  if (!Kiss::toAx25(p, ax, sizeof(ax), n)) return;  // p.ej. origen de más de 6 letras
  size_t kn = Kiss::encode(ax, n, k, sizeof(k));
  if (!kn) return;
  if (usb) Serial.write(k, kn);
  if (ble) Ble::kissWrite(k, kn);
  Net::kissOut(k, kn);  // clientes KISS por TCP (ESP32 con WiFi)
}

static void kissPoll() {
  for (int b; (b = Ble::kissRead()) >= 0;)
    if (kissDec.feed((uint8_t)b)) kissFrameIn(kissDec.frame(), kissDec.length(), "KISS BLE");
}

static void send(JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  out += '\n';
  if (!usbKiss && usbOpen()) Serial.print(out);
  if (cfg.ble.enabled && Ble::uartReady()) Ble::uartWrite((const uint8_t*)out.c_str(), out.length());
  Net::jsonOut(out);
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

void statusJson(JsonObject d) {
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
  if (Net::SUPPORTED) Net::statusJson(d["net"].to<JsonObject>());
}

void emitStatus() {
  JsonDocument d;
  d["evt"] = "status";
  statusJson(d.as<JsonObject>());
  send(d);
}

static void sendConfig() {
  JsonDocument d;
  d["evt"] = "config";
  ConfigStore::toJson(d["config"].to<JsonObject>(), false);  // sin contraseñas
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
    d["arch"] = CHIRP_ARCH;
    d["wifi"] = Net::SUPPORTED;  // la web enseña WiFi e iGate
#if defined(CHIRP_BT_CLASSIC)
  d["btClassic"] = true;  // ESP32 original: KISS también por Bluetooth clásico (SPP)
#endif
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
    Platform::reboot();
  } else if (!strcmp(cmd, "dfu")) {
    // "serial": bootloader por puerto serie (actualización automática desde la web)
    // "uf2" (por defecto): aparece la unidad USB para arrastrar el .uf2
    // "erase": true borra antes la memoria interna (actualización limpia: la web guarda los
    // ajustes, borra, graba el firmware y luego los vuelve a cargar)
    bool serialDfu = !strcmp(in["mode"] | "uf2", "serial");
    bool erase = in["erase"] | false;
    if (erase) ConfigStore::eraseAll();
    reply("ok", erase ? (serialDfu ? TR("memoria borrada; bootloader serie", "memory erased; serial bootloader")
                                   : TR("memoria borrada; modo UF2", "memory erased; UF2 mode"))
                      : (serialDfu ? TR("bootloader serie", "serial bootloader") : TR("modo UF2", "UF2 mode")));
    Serial.flush();
    delay(300);
    Platform::enterBootloader(serialDfu);
  } else if (!strcmp(cmd, "factory")) {
    ConfigStore::factoryReset();
    reply("ok", TR("valores de fabrica; reiniciando", "factory defaults; restarting"));
    delay(200);
    Platform::reboot();
  } else {
    reply("error", TR("comando desconocido", "unknown command"));
  }
}

void jsonLine(const String& line) { handle(line); }

static void feed(String& buf, int c) {
  if (c == '\n' || c == '\r') {
    buf.trim();
    if (buf.length()) handle(buf);
    buf = "";
  } else if (buf.length() < MAX_LINE) {
    buf += (char)c;
  }
}

bool bleConnected() { return cfg.ble.enabled && Ble::connected(); }

void begin() {
  usbKiss = cfg.usb.kiss;
  if (!cfg.ble.enabled) return;
  // Nombre Bluetooth: el indicativo, para distinguir los equipos en la lista («EA1ABC-7
  // Chirptenna»); sin indicativo, el número del chip. Caben 29 letras en el anuncio.
  char name[30];
  if (Aprs::callsignValid(cfg.callsign)) snprintf(name, sizeof(name), "%s Chirptenna", ConfigStore::myCall().c_str());
  else snprintf(name, sizeof(name), CHIRP_NAME_SHORT "-%04X", (unsigned)(Platform::chipId() & 0xFFFF));
  Ble::begin(name, kissOn());
}

// Byte del USB: a la trama KISS si estamos dentro de una (empieza con FEND); si no, a la
// línea JSON. Un FEND que cierra trama (con bytes dentro) la entrega; uno suelto la abre.
static void usbByte(uint8_t c) {
  const uint8_t FEND = 0xC0;
  if (c == FEND) {
    if (!usbKiss) {
      usbKiss = true;
      usbLine = "";
    }
    bool closing = usbInKiss && usbKissBytes;
    bool done = usbDec.feed(c);
    if (closing) {
      if (done) kissFrameIn(usbDec.frame(), usbDec.length(), "KISS USB");
      usbInKiss = false;
      usbKissBytes = 0;
    } else {
      usbInKiss = true;
    }
    return;
  }
  if (usbInKiss) {
    usbDec.feed(c);
    usbKissBytes++;
    return;
  }
  // Fuera de trama: JSON. La primera línea que empiece por '{' devuelve el puerto a JSON.
  if (usbKiss && !usbLine.length() && c != '{') return;  // basura entre tramas
  if ((c == '\n' || c == '\r') && usbKiss && usbLine.startsWith("{")) usbKiss = false;
  feed(usbLine, c);
}

void poll() {
  while (Serial.available()) usbByte(Serial.read());
  if (cfg.ble.enabled)
    for (int c; (c = Ble::uartRead()) >= 0;) feed(bleLine, c);
  if (kissOn()) kissPoll();
}

}  // namespace Comms
