// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Red en ESP32: WiFi, iGate APRS-IS, KISS por TCP y API HTTP (ver net.h)
#include "platform.h"
#if defined(CHIRP_ESP32)
#include "net.h"
#include "app.h"
#include "comms.h"
#include "config.h"
#include "kiss.h"
#include "lang.h"
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>

namespace Net {

static const uint16_t KISS_PORT = 8001;
static const uint32_t IS_RETRY_MS = 30000;     // reintento de conexión a APRS-IS
static const uint32_t IS_SILENCE_MS = 180000;  // el servidor manda keepalive cada 20 s
static const uint32_t HEARD_MS = 30UL * 60 * 1000;  // «oído por radio» para bajar mensajes
static const uint32_t IS_TO_RF_GAP_MS = 5000;  // mínimo entre dos paquetes de Internet a radio

static char host[24];
static bool started = false, servicesUp = false;
static uint32_t cfgHash = 0;

// ---------------------------------------------------------------- utilidades
static uint32_t hashStr(uint32_t h, const char* s) {
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return h * 16777619u;
}

static String myCall() { return ConfigStore::myCall(); }

// ---------------------------------------------------------------- estaciones oídas por radio
struct Heard {
  char call[10];
  uint32_t ms;
};
static Heard heard[32];

static void rememberRf(const String& call) {
  Heard* slot = &heard[0];
  for (auto& h : heard) {
    if (h.call[0] && call.equalsIgnoreCase(h.call)) { slot = &h; break; }
    if (!h.call[0] || h.ms < slot->ms) slot = &h;
  }
  strlcpy(slot->call, call.c_str(), sizeof(slot->call));
  slot->ms = millis();
}

static bool heardOnRf(const String& call) {
  for (auto& h : heard)
    if (h.call[0] && call.equalsIgnoreCase(h.call) && millis() - h.ms < HEARD_MS) return true;
  return false;
}

// ---------------------------------------------------------------- APRS-IS
static WiFiClient is;
static String isLine;
static bool isVerified = false;
static uint32_t isTry = 0, isLastRx = 0, isLastBeacon = 0, isLastToRf = 0;
static uint32_t nRfToIs = 0, nIsToRf = 0;
static struct {
  uint32_t h;
  uint32_t ms;
} gated[16];
static uint8_t gatedIdx = 0;

static bool isReady() { return is.connected() && isVerified; }

static void isSend(const String& line) {
  if (!isReady()) return;
  is.print(line);
  is.print("\r\n");
}

void sendIs(const String& line) { isSend(line); }

static void isConnect() {
  isTry = millis();
  isVerified = false;
  isLine = "";
  if (!is.connect(cfg.igate.server, cfg.igate.port, 5000)) {
    Comms::log(String(TR("iGate: sin conexión con ", "iGate: cannot reach ")) + cfg.igate.server);
    return;
  }
  isLastRx = millis();
  isLastBeacon = millis() - cfg.igate.beaconSec * 1000UL + 30000;  // primera baliza a los 30 s
  String login = "user " + myCall() + " pass " + String(cfg.igate.passcode) + " vers Chirptenna-APRS " CHIRP_FW_VERSION;
  if (cfg.igate.filter[0]) login += String(" filter ") + cfg.igate.filter;
  is.print(login + "\r\n");
  Comms::log(String(TR("iGate: conectado a ", "iGate: connected to ")) + cfg.igate.server);
}

// Internet -> radio: solo mensajes para estaciones oídas por radio hace poco, como un iGate
// normal (APRS-IS ya manda a cada iGate los mensajes de las estaciones que ha subido).
static void fromIs(const String& line) {
  Aprs::Packet p;
  if (!Aprs::parse(line, p)) return;
  Aprs::Msg m;
  if (!Aprs::parseMessage(p, m)) return;
  m.to.trim();
  if (m.to.equalsIgnoreCase(myCall())) {  // para nosotros: como si llegara por radio
    App::onIsPacket(p);
    return;
  }
  if (!cfg.igate.isToRf || !heardOnRf(m.to) || heardOnRf(p.src)) return;
  if (millis() - isLastToRf < IS_TO_RF_GAP_MS) {
    Comms::log(String(TR("iGate: mensaje para ", "iGate: message for ")) + m.to + TR(" descartado (demasiado seguido)", " dropped (too soon)"));
    return;
  }
  // Tercero (APRS101 cap. 17): }ORIGEN>DESTINO,TCPIP,NOSOTROS*:info
  String hdr = myCall() + ">" CHIRP_TOCALL;
  if (cfg.path[0]) hdr += String(",") + cfg.path;
  String pkt = hdr + ":}" + p.src + ">" + p.dest + ",TCPIP," + myCall() + "*:" + p.info;
  if (App::sendRaw(pkt)) {
    isLastToRf = millis();
    nIsToRf++;
  }
}

static void isLineIn(const String& line) {
  isLastRx = millis();
  if (line.startsWith("#")) {
    if (line.indexOf("logresp") >= 0) {
      isVerified = line.indexOf(" verified") >= 0;
      Comms::log(isVerified ? TR("iGate: validado en APRS-IS", "iGate: verified on APRS-IS")
                            : TR("iGate: sin validar (revisa el passcode): solo recibe", "iGate: unverified (check the passcode): receive only"));
    }
    return;
  }
  fromIs(line);
}

static void isBeacon() {
  // Solo si el equipo no baliza ya por radio: lo que sale por radio ya se sube (ownTx)
  if (!cfg.igate.beacon || ConfigStore::canTransmit()) return;
  if (millis() - isLastBeacon < cfg.igate.beaconSec * 1000UL) return;
  isLastBeacon = millis();
  double lat, lon;
  float alt;
  if (!App::position(lat, lon, alt)) return;
  // R& = iGate solo de recepción (el equipo no transmite)
  isSend(myCall() + ">" CHIRP_TOCALL ",TCPIP*:" + Aprs::uncompressedPosition(lat, lon, 'R', '&') + cfg.igate.comment);
}

static void isPoll() {
  bool want = igateOn() && wifiUp() && Aprs::callsignValid(cfg.callsign);
  if (!want) {
    if (is.connected()) is.stop();
    isVerified = false;
    return;
  }
  if (!is.connected()) {
    isVerified = false;
    if (!isTry || millis() - isTry > IS_RETRY_MS) isConnect();
    return;
  }
  while (is.available()) {
    char c = is.read();
    if (c == '\n') {
      isLine.trim();
      if (isLine.length()) isLineIn(isLine);
      isLine = "";
    } else if (isLine.length() < 512) {
      isLine += c;
    }
  }
  if (millis() - isLastRx > IS_SILENCE_MS) {
    Comms::log(TR("iGate: APRS-IS no responde, reconectando", "iGate: APRS-IS silent, reconnecting"));
    is.stop();
    return;
  }
  if (isVerified) isBeacon();
}

// ---------------------------------------------------------------- KISS por TCP
static WiFiServer kissSrv(KISS_PORT);
static WiFiClient kissCli[2];
static Kiss::Decoder kissDec[2];

static void kissPoll() {
  if (!cfg.net.kissTcp) {
    for (auto& c : kissCli) if (c) c.stop();
    return;
  }
  if (kissSrv.hasClient()) {
    WiFiClient nc = kissSrv.available();
    bool placed = false;
    for (uint8_t i = 0; i < 2 && !placed; ++i)
      if (!kissCli[i] || !kissCli[i].connected()) {
        kissCli[i] = nc;
        kissDec[i] = Kiss::Decoder();
        placed = true;
        Comms::log(String(TR("KISS TCP: conectado ", "KISS TCP: connected ")) + nc.remoteIP().toString());
      }
    if (!placed) nc.stop();  // como mucho dos programas a la vez
  }
  for (uint8_t i = 0; i < 2; ++i) {
    WiFiClient& c = kissCli[i];
    if (!c || !c.connected()) continue;
    while (c.available()) {
      int b = c.read();
      if (b >= 0 && kissDec[i].feed((uint8_t)b)) Comms::kissFrameIn(kissDec[i].frame(), kissDec[i].length(), "KISS TCP");
    }
  }
}

void kissOut(const uint8_t* k, size_t n) {
  if (!cfg.net.kissTcp) return;
  for (auto& c : kissCli)
    if (c && c.connected()) c.write(k, n);
}

// ---------------------------------------------------------------- API HTTP
static WebServer http(80);

static void cors() {
  http.sendHeader("Access-Control-Allow-Origin", "*");
  http.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  http.sendHeader("Access-Control-Allow-Headers", "Content-Type, X-API-Key");
  // Chrome: una web pública que llama a una IP de casa necesita este permiso
  http.sendHeader("Access-Control-Allow-Private-Network", "true");
}

static void reply(int code, const JsonDocument& d) {
  String out;
  serializeJson(d, out);
  cors();
  http.send(code, "application/json", out);
}

static void replyErr(int code, const char* msg) {
  JsonDocument d;
  d["ok"] = false;
  d["error"] = msg;
  reply(code, d);
}

static bool allowed() {
  if (!cfg.net.http) {
    replyErr(403, TR("API HTTP desactivada", "HTTP API disabled"));
    return false;
  }
  if (!cfg.net.apiKey[0]) return true;
  String k = http.hasHeader("X-API-Key") ? http.header("X-API-Key") : http.arg("key");
  if (k == cfg.net.apiKey) return true;
  replyErr(401, TR("clave incorrecta", "wrong key"));
  return false;
}

// Parámetros en JSON (cuerpo) o como formulario / query
static String param(JsonDocument& body, const char* name) {
  if (body[name].is<const char*>()) return body[name].as<const char*>();
  return http.arg(name);
}

static void bodyJson(JsonDocument& d) {
  if (http.hasArg("plain")) deserializeJson(d, http.arg("plain"));
}

static void apiStatus() {
  if (!allowed()) return;
  JsonDocument d;
  Comms::statusJson(d.to<JsonObject>());
  reply(200, d);
}

static void apiMsg() {
  if (!allowed()) return;
  JsonDocument b;
  bodyJson(b);
  String to = param(b, "to"), text = param(b, "text");
  bool ok = App::sendMessage(to, text);
  Comms::log(String("HTTP ") + (ok ? TR("mensaje a ", "message to ") : TR("mensaje NO enviado a ", "message NOT sent to ")) + to);
  JsonDocument d;
  d["ok"] = ok;
  if (!ok) d["error"] = TR("no enviado (solo RX, batería, radio o datos vacíos)", "not sent (RX only, battery, radio or empty fields)");
  reply(ok ? 200 : 409, d);
}

static void apiRaw() {
  if (!allowed()) return;
  JsonDocument b;
  bodyJson(b);
  String tnc2 = param(b, "tnc2");
  // Solo con nuestro indicativo (cualquier SSID): la API no deja transmitir en nombre de otro
  int gt = tnc2.indexOf('>');
  String src = gt > 0 ? tnc2.substring(0, gt) : String();
  int dash = src.indexOf('-');
  if (dash >= 0) src = src.substring(0, dash);
  if (!src.equalsIgnoreCase(cfg.callsign)) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = TR("el origen tiene que ser tu indicativo", "the source must be your callsign");
    reply(403, d);
    return;
  }
  bool ok = App::sendRaw(tnc2);
  JsonDocument d;
  d["ok"] = ok;
  if (!ok) d["error"] = TR("no enviado (formato, solo RX, batería o radio)", "not sent (format, RX only, battery or radio)");
  reply(ok ? 200 : 409, d);
}

static void apiRoot() {
  cors();
  http.send(200, "text/plain; charset=utf-8",
            String(CHIRP_NAME_LONG " " CHIRP_FW_VERSION " (") + CHIRP_BOARD_NAME + ")\n" + myCall() +
                "\n\nGET  /api/status\nPOST /api/msg  {\"to\":\"EA1ABC-7\",\"text\":\"...\"}\nPOST /api/raw  {\"tnc2\":\"...\"}\n"
                "KISS TCP: " + String(KISS_PORT) + "\n");
}

static void startServices() {
  if (servicesUp) return;
  servicesUp = true;
  const char* hdrs[] = {"X-API-Key"};
  http.collectHeaders(hdrs, 1);
  http.on("/", HTTP_GET, apiRoot);
  http.on("/api/status", HTTP_GET, apiStatus);
  http.on("/api/msg", HTTP_POST, apiMsg);
  http.on("/api/raw", HTTP_POST, apiRaw);
  http.onNotFound([] {
    cors();
    if (http.method() == HTTP_OPTIONS) http.send(204);
    else http.send(404, "text/plain", "404");
  });
  http.begin();
  kissSrv.begin();
  kissSrv.setNoDelay(true);
  if (MDNS.begin(host)) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("kiss-tnc", "tcp", KISS_PORT);
  }
}

// ---------------------------------------------------------------- WiFi
static uint32_t wifiHash() {
  uint32_t h = hashStr(2166136261u, cfg.wifi.ssid);
  h = hashStr(h, cfg.wifi.pass);
  return h ^ cfg.wifi.enabled;
}

static uint32_t isHash() {
  uint32_t h = hashStr(2166136261u, cfg.igate.server);
  h = hashStr(h, cfg.igate.filter);
  h = hashStr(h, cfg.callsign);
  return h ^ (cfg.igate.port << 8) ^ ((uint32_t)cfg.igate.passcode << 12) ^ cfg.ssid ^ (cfg.igate.enabled << 31);
}
static uint32_t isCfgHash = 0;

static void wifiStart() {
  WiFi.disconnect(true);
  if (!wifiOn()) {
    WiFi.mode(WIFI_OFF);
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(host);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.wifi.ssid, cfg.wifi.pass);
  Comms::log(String(TR("WiFi: conectando a ", "WiFi: connecting to ")) + cfg.wifi.ssid);
}

void begin() {
  snprintf(host, sizeof(host), "chirptenna-%04x", (unsigned)(Platform::chipId() & 0xFFFF));
  WiFi.persistent(false);  // la red se guarda en nuestra configuración, no en la NVS
  cfgHash = wifiHash();
  isCfgHash = isHash();
  started = true;
  wifiStart();
}

void poll() {
  if (!started) return;
  // Cambios desde la web: se aplican sin reiniciar
  uint32_t h = wifiHash();
  if (h != cfgHash) {
    cfgHash = h;
    if (is.connected()) is.stop();
    wifiStart();
  }
  h = isHash();
  if (h != isCfgHash) {
    isCfgHash = h;
    if (is.connected()) is.stop();
    isTry = 0;
  }
  static bool wasUp = false;
  bool up = wifiUp();
  if (up != wasUp) {
    wasUp = up;
    Comms::log(up ? String(TR("WiFi: conectado, IP ", "WiFi: connected, IP ")) + WiFi.localIP().toString() + " (" + host + ".local)"
                  : String(TR("WiFi: desconectado", "WiFi: disconnected")));
  }
  if (!up) return;
  startServices();
  http.handleClient();
  kissPoll();
  isPoll();
}

bool wifiOn() { return cfg.wifi.enabled && cfg.wifi.ssid[0]; }
bool wifiUp() { return started && wifiOn() && WiFi.status() == WL_CONNECTED; }
bool igateOn() { return cfg.igate.enabled && wifiOn(); }
bool igateUp() { return isReady(); }
String ip() { return wifiUp() ? WiFi.localIP().toString() : String(); }

// ---------------------------------------------------------------- radio -> APRS-IS
static bool gateable(const Aprs::Packet& p) {
  String path = p.path;
  path.toUpperCase();
  static const char* NO[] = {"TCPIP", "TCPXX", "NOGATE", "RFONLY"};
  for (const char* n : NO)
    if (path.indexOf(n) >= 0) return false;
  if (!p.info.length()) return false;
  char t = p.info[0];
  return t != '?' && t != '}';  // ni consultas generales ni terceros (ya vienen de Internet)
}

void rfPacket(const Aprs::Packet& p) {
  rememberRf(p.src);
  if (!cfg.igate.rfToIs || !isReady() || p.src.equalsIgnoreCase(myCall()) || !gateable(p)) return;
  uint32_t h = Aprs::dupeHash(p);
  for (auto& g : gated)
    if (g.h == h && millis() - g.ms < 30000) return;  // el mismo paquete repetido por un digi
  gated[gatedIdx] = {h, millis()};
  gatedIdx = (gatedIdx + 1) % 16;
  String line = p.src + ">" + p.dest;
  if (p.path.length()) line += "," + p.path;
  line += ",qAR," + myCall() + ":" + p.info;
  isSend(line);
  nRfToIs++;
}

void ownTx(const String& tnc2) {
  if (!isReady()) return;
  Aprs::Packet p;
  if (!Aprs::parse(tnc2, p)) return;
  // Solo lo nuestro (no lo repetido como digi) y nunca un tercero: volvería a Internet
  bool mine = p.src.equalsIgnoreCase(myCall()) || p.src.startsWith("SOS");
  if (!mine || !p.info.length() || p.info[0] == '}') return;
  isSend(tnc2);
}

void statusJson(JsonObject o) {
  o["host"] = String(host) + ".local";
  JsonObject w = o["wifi"].to<JsonObject>();
  w["on"] = wifiOn();
  w["up"] = wifiUp();
  if (wifiUp()) {
    w["ip"] = WiFi.localIP().toString();
    w["rssi"] = WiFi.RSSI();
  }
  JsonObject g = o["igate"].to<JsonObject>();
  g["on"] = igateOn();
  g["connected"] = is.connected();
  g["verified"] = isVerified;
  g["rfToIs"] = nRfToIs;
  g["isToRf"] = nIsToRf;
  uint8_t k = 0;
  for (auto& c : kissCli) k += c && c.connected();
  o["kissClients"] = k;
}

}  // namespace Net
#endif
