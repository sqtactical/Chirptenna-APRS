// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "lang.h"
#include "comms.h"
#include "admin.h"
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
#include "vault.h"
#include "crypto.h"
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
  log(String(via) + (ok ? " -> radio: " : TR(" sin enviar (solo RX, bateria, radio o no es tu indicativo): ", " not sent (RX only, battery, radio or not your callsign): ")) + tnc2);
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
#if defined(CHIRP_ESP32)
  // Para distinguir un corte del Bluetooth de un reinicio del equipo
  static const char* WHY[] = {"?", "power", "pin", "sw", "panic", "wdt", "wdt", "wdt", "sleep", "brownout", "sdio"};
  int r = esp_reset_reason();
  JsonObject y = d["sys"].to<JsonObject>();
  y["reset"] = r >= 0 && r <= 10 ? WHY[r] : "?";
  y["heap"] = ESP.getFreeHeap();
  y["heapMin"] = ESP.getMinFreeHeap();
#endif
}

void emitStatus() {
  JsonDocument d;
  d["evt"] = "status";
  statusJson(d.as<JsonObject>());
  send(d);
}

void emit(JsonDocument& d) { send(d); }

// ---------------------------------------------------------------- emparejar por Bluetooth
// Móviles nuevos, solo un rato tras encender o tocar el botón. Con PIN fijo, además, tres
// intentos: el método de Bluetooth va descubriendo trozos del PIN en cada fallo.
static const uint32_t PAIR_MS = 180000;
static bool pairIsOpen = false;
static uint32_t pairAt = 0;
static uint8_t pairFails = 0;

static bool screenCode() { return Vault::data().codeMode && Display::present(); }

static void pairingSet(bool open) {
  uint32_t r;
  Vault::random((uint8_t*)&r, sizeof(r));
  pairIsOpen = open;
  Ble::window(open, open ? Vault::data().pin : r);
}

void pairingOpen() {
  if (!cfg.ble.enabled) return;
  pairAt = millis();
  pairFails = 0;
  if (!pairIsOpen) pairingSet(true);
}

static void pairingPoll() {
  if (pairIsOpen && (millis() - pairAt >= PAIR_MS || pairFails >= 3)) pairingSet(false);
  Ble::poll();
  uint32_t code = 0;
  switch (Ble::pairEvent(code)) {
    case Ble::PairEvent::Code:
      if (!pairIsOpen) {
        Display::flash("BLUETOOTH", TR("Pulsa el botón y repite", "Press the button, retry"), 5000);
      } else if (screenCode()) {
        char b[8];
        snprintf(b, sizeof(b), "%03lu %03lu", (unsigned long)(code / 1000), (unsigned long)(code % 1000));
        Display::flash(TR("CÓDIGO BLUETOOTH", "BLUETOOTH CODE"), b, 45000);
      }
      break;
    case Ble::PairEvent::Done:
      if (screenCode()) Display::flash("BLUETOOTH", TR("Conectado", "Connected"), 1500);
      break;
    case Ble::PairEvent::Failed:
      if (pairFails < 255) pairFails++;
      log(TR("Bluetooth: emparejamiento fallido", "Bluetooth: pairing failed"));
      break;
    default: break;
  }
}

// ---------------------------------------------------------------- seguridad
static void peersJson(JsonArray a, const VaultData::Peer* l, uint8_t n) {
  for (uint8_t i = 0; i < n; ++i) {
    char fp[15];
    Vault::fingerprint(l[i].pub, fp);
    JsonObject o = a.add<JsonObject>();
    o["call"] = l[i].call;
    o["fp"] = fp;
  }
}

// Recién estrenado, con el PIN de fábrica, cualquiera que esté cerca podría entrar y quedarse con el
// equipo: por Bluetooth, hasta que se cambie, no se deja hacer otra cosa
static bool mustPin() { return Vault::pinDefault() && !screenCode(); }

static void sendSec() {
  JsonDocument d;
  d["evt"] = "sec";
  const VaultData& v = Vault::data();
  d["pinDefault"] = Vault::pinDefault();
  d["mustPin"] = mustPin();
  // La clave de la WiFi, para que la app y la web la apunten solas. Quien está al otro lado de esto
  // tiene el equipo delante, ha puesto el PIN o ya la sabía
  if (Net::SUPPORTED && !(mustPin() && cfg.ble.enabled && Ble::uartReady())) d["wifiKey"] = cfg.net.apiKey;
  d["screen"] = Display::present();
  d["code"] = screenCode();
  d["pairing"] = pairIsOpen ? (PAIR_MS - (millis() - pairAt)) / 1000 : 0;
  d["damaged"] = Vault::damaged();
  d["remote"] = v.remote != 0;
  if (!Vault::damaged()) {
    char b[Crypto::b64Len(32) + 1], fp[15];
    Crypto::b64Encode(Vault::publicKey(), 32, b);
    Vault::fingerprint(Vault::publicKey(), fp);
    d["pub"] = b;
    d["fp"] = fp;
  }
  peersJson(d["admins"].to<JsonArray>(), v.admins, v.adminN);
  peersJson(d["nodes"].to<JsonArray>(), v.nodes, v.nodeN);
  d["maxAdmins"] = VaultData::ADMINS;
  d["maxNodes"] = VaultData::NODES;
  send(d);
}

enum class Via : uint8_t { Usb, Ble, Net };

static bool secCommand(const char* cmd, JsonDocument& in, Via via) {
  auto bad = [](const char* m) { reply("error", m); return true; };
  if (!strcmp(cmd, "sec")) {
    sendSec();
    return true;
  }
  bool pin = !strcmp(cmd, "pin"), code = !strcmp(cmd, "pincode"), un = !strcmp(cmd, "unpair"),
       remote = !strcmp(cmd, "remote"), peer = !strcmp(cmd, "peer"), keys = !strcmp(cmd, "newkeys");
  if (!pin && !code && !un && !remote && !peer && !keys) return false;
  // Quién manda en el equipo se decide teniéndolo delante
  if (via == Via::Net) return bad(TR("solo por USB o Bluetooth", "only over USB or Bluetooth"));
  if (Vault::damaged() && !keys && !un) return bad(TR("claves danadas: crea otras primero", "keys damaged: create new ones first"));
  const char* fail = TR("no se ha podido guardar", "could not save");
  if (pin) {
    const char* p = in["pin"] | "";
    if (strlen(p) != 6 || strspn(p, "0123456789") != 6) return bad(TR("el PIN son 6 cifras", "the PIN is 6 digits"));
    uint32_t v = strtoul(p, nullptr, 10);
    if (v == Vault::PIN_DEFAULT) return bad(TR("ese es el de fabrica", "that is the factory one"));
    if (!Vault::setPin(v)) return bad(fail);
    if (cfg.ble.enabled) pairingSet(pairIsOpen);
    if (via == Via::Usb) pairingOpen();
  } else if (code) {
    if ((in["screen"] | false) && !Display::present()) return bad(TR("sin pantalla", "no display"));
    if (!Vault::setCodeMode(in["screen"] | false)) return bad(fail);
    reply("ok", TR("vale al reiniciar", "applies after restart"));
  } else if (un) {
    if (cfg.ble.enabled) Ble::forget();
  } else if (remote) {
    bool on = in["on"] | false;
    if (on && Vault::pinDefault()) return bad(TR("cambia antes el PIN de fabrica", "change the factory PIN first"));
    if (!Vault::setRemote(on)) return bad(fail);
    if (!on) Admin::closeNode();
  } else if (keys) {
    if (!Vault::newKeys()) return bad(fail);
    Admin::closeNode();
    Admin::close();
  } else {
    bool admin = !strcmp(in["role"] | "", "admin");
    String call = in["call"] | "";
    call.trim();
    call.toUpperCase();
    if (!strcmp(in["op"] | "", "del")) {
      if (!Vault::find(admin, call.c_str())) return bad(TR("no estaba", "not there"));
      if (!Vault::delPeer(admin, call.c_str())) return bad(fail);
      if (admin) Admin::closeNode();
    } else {
      const char* p = in["pub"] | "";
      uint8_t k[32];
      int dash = call.indexOf('-');
      String base = dash < 0 ? call : call.substring(0, dash);
      if (!Aprs::callsignValid(base.c_str()) || call.length() > 9) return bad(TR("indicativo no valido", "invalid callsign"));
      if (!Crypto::b64Decode(p, strlen(p), k, 32)) return bad(TR("clave no valida", "invalid key"));
      if (!memcmp(k, Vault::publicKey(), 32)) return bad(TR("esa es la clave de este equipo", "that is this device's own key"));
      bool known = Vault::find(admin, call.c_str());
      if (!Vault::addPeer(admin, call.c_str(), k)) return bad(TR("lista llena, o no se ha guardado", "list full, or not saved"));
      if (admin && known) Admin::closeNode();  // puede ser otra clave: la sesión de la vieja no sigue
    }
  }
  sendSec();
  return true;
}

static void admCommand(JsonDocument& in, Via via) {
  const char *op = in["op"] | "", *why = nullptr;
  bool ok = true;
  // La clave de la WiFi viaja sin cifrar: no vale para firmar órdenes a otros nodos
  if (via == Via::Net && strcmp(op, "state")) {
    ok = false;
    why = TR("solo por USB o Bluetooth", "only over USB or Bluetooth");
  } else if (!strcmp(op, "open")) ok = Admin::open(in["to"] | "", in["path"] | (const char*)cfg.path, why);
  else if (!strcmp(op, "order")) ok = Admin::order(in["text"] | "", why);
  else if (!strcmp(op, "close")) Admin::close();
  else if (!strcmp(op, "tune")) ok = Admin::tune(in["radio"] | "", why);
  JsonDocument d;
  d["evt"] = "adm";
  d["what"] = ok ? "state" : "error";
  if (!ok && why) d["text"] = why;
  Admin::stateJson(d.as<JsonObject>());
  send(d);
}

static void sendConfig() {
  JsonDocument d;
  d["evt"] = "config";
  ConfigStore::toJson(d["config"].to<JsonObject>(), false);  // sin contraseñas
  send(d);
}

static void handle(const String& line, Via via) {
  JsonDocument in;
  if (deserializeJson(in, line)) {
    reply("error", TR("JSON no valido", "invalid JSON"));
    return;
  }
  const char* cmd = in["cmd"] | "";

  if (via == Via::Ble && mustPin()) {
    static const char* const OK[] = {"hello", "sec", "pin", "get", "status"};
    bool ok = Vault::damaged() && !strcmp(cmd, "newkeys");
    for (const char* c : OK) ok |= !strcmp(cmd, c);
    if (!ok) {
      reply("error", TR("cambia antes el PIN de fabrica", "change the factory PIN first"));
      return;
    }
  }
  if (via == Via::Net && (!strcmp(cmd, "dfu") || !strcmp(cmd, "factory"))) {
    reply("error", TR("solo por USB o Bluetooth", "only over USB or Bluetooth"));
    return;
  }
  if (secCommand(cmd, in, via)) return;
  if (!strcmp(cmd, "adm")) {
    admCommand(in, via);
  } else if (!strcmp(cmd, "hello")) {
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
    d["admin"] = 1;  // PIN, claves y administración por radio (firmware 0.3.0)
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
    Admin::trialCancel();  // cambio a mano: manda sobre lo que esté a prueba por radio
    auto radio = cfg.radio;
    bool changed = ConfigStore::fromJson(in["config"].as<JsonObjectConst>());
    bool radioOk = !ConfigStore::radioRejected();
    Net::ensureKey();
    if (radioOk && Radio::rejected()) changed = true;  // con los de fábrica por no valer los guardados
    if (!App::onConfigChanged(changed)) {  // este chip no puede con ellos: vuelve a los de antes
      radioOk = false;
      cfg.radio = radio;
      App::onConfigChanged(true);
    }
    bool saved = ConfigStore::save();
    sendConfig();
    if (!saved) reply("error", TR("no se ha podido guardar", "could not save"));
    else if (!radioOk) reply("error", TR("ajustes de radio no validos: sigue con los de antes", "invalid radio settings: keeping the previous ones"));
    else reply("saved");
  } else if (!strcmp(cmd, "status")) {
    emitStatus();
  } else if (!strcmp(cmd, "mode")) {
    Admin::trialCancel();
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

void jsonLine(const String& line) { handle(line, Via::Net); }

static void feed(String& buf, int c, Via via) {
  if (c == '\n' || c == '\r') {
    buf.trim();
    if (buf.length()) handle(buf, via);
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
  Ble::begin(name, kissOn(), screenCode());
  // Un reinicio pedido por la red o por radio no abre la puerta: solo quien lo enciende o pulsa
  if (Platform::startedByHand()) pairingOpen();
  else pairingSet(false);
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
  feed(usbLine, c, Via::Usb);
}

void poll() {
  while (Serial.available()) usbByte(Serial.read());
  if (cfg.ble.enabled) {
    pairingPoll();
    for (int c; (c = Ble::uartRead()) >= 0;) feed(bleLine, c, Via::Ble);
  }
  if (kissOn()) kissPoll();
}

}  // namespace Comms
