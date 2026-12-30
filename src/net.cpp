// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Red en ESP32: WiFi, iGate APRS-IS, KISS por TCP, API HTTP y JSON por WebSocket (ver net.h)
#include "platform.h"
#if defined(CHIRP_ESP32)
#include "net.h"
#include "vault.h"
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

// ---------------------------------------------------------------- JSON por WebSocket
// El mismo protocolo de líneas JSON que por USB y BLE, para la app por WiFi:
// ws://<ip>:81/ (con clave: ws://<ip>:81/?key=...). Activo con la API HTTP y con su clave.
// Servidor mínimo: dos clientes, tramas de texto o binarias sin fragmentar, ping y cierre.
static const uint16_t WS_PORT = 81;
static const size_t WS_MAX_PAYLOAD = 4096;

// SHA-1 (solo para el saludo del WebSocket: RFC 6455 pide SHA-1 + base64 de la clave)
static void sha1(const uint8_t* msg, size_t len, uint8_t out[20]) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
  uint64_t bits = (uint64_t)len * 8;
  size_t total = ((len + 8) / 64 + 1) * 64;
  uint8_t blk[64];
  for (size_t off = 0; off < total; off += 64) {
    for (size_t i = 0; i < 64; ++i) {
      size_t j = off + i;
      if (j < len) blk[i] = msg[j];
      else if (j == len) blk[i] = 0x80;
      else if (j >= total - 8) blk[i] = (uint8_t)(bits >> (8 * (total - 1 - j)));
      else blk[i] = 0;
    }
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = (uint32_t)blk[4 * i] << 24 | (uint32_t)blk[4 * i + 1] << 16 | (uint32_t)blk[4 * i + 2] << 8 | blk[4 * i + 3];
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  for (int i = 0; i < 5; ++i)
    for (int j = 0; j < 4; ++j) out[4 * i + j] = (uint8_t)(h[i] >> (24 - 8 * j));
}

static String base64(const uint8_t* d, size_t n) {
  static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String s;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    s += T[(v >> 18) & 63];
    s += T[(v >> 12) & 63];
    s += i + 1 < n ? T[(v >> 6) & 63] : '=';
    s += i + 2 < n ? T[v & 63] : '=';
  }
  return s;
}

struct WsClient {
  WiFiClient c;
  bool open = false;   // saludo hecho
  uint32_t since = 0;  // para cortar los que no saludan
  String req, line;
  // Trama entrante
  uint8_t st = 0, op = 0, mask[4] = {0}, ext = 0;
  uint64_t len = 0, got = 0;
  String ctrl;  // carga de ping o cierre
};
static WiFiServer wsSrv(WS_PORT);
static WsClient ws[2];

static void wsFrame(WsClient& k, uint8_t op, const uint8_t* p, size_t n) {
  uint8_t hdr[4];
  size_t h = 0;
  hdr[h++] = 0x80 | op;
  if (n < 126) hdr[h++] = n;
  else { hdr[h++] = 126; hdr[h++] = n >> 8; hdr[h++] = n & 0xFF; }
  k.c.write(hdr, h);
  if (n) k.c.write(p, n);
}

static void wsDrop(WsClient& k, const char* why) {
  if (k.open) Comms::log(String(TR("WiFi app: desconectada ", "WiFi app: disconnected ")) + why);
  k.c.stop();
  k.open = false;
  k.req = k.line = k.ctrl = "";
  k.st = 0;
}

// Petición HTTP de entrada: comprueba la clave y contesta el saludo
static bool keyGood(const String& k) {
  static uint8_t fails = 0;
  static uint32_t lockedAt = 0;
  if (fails >= 5) {
    if (millis() - lockedAt < 60000) return false;
    fails = 0;
  }
  char pin[8];
  snprintf(pin, sizeof(pin), "%06lu", (unsigned long)Vault::data().pin);
  if (k == (cfg.net.apiKey[0] ? cfg.net.apiKey : pin)) {
    fails = 0;
    return true;
  }
  if (k.length() && ++fails >= 5) lockedAt = millis();  // sin clave no es un intento
  return false;
}

static void wsHandshake(WsClient& k) {
  int eol = k.req.indexOf("\r\n");
  String first = k.req.substring(0, eol);
  String key;
  int p = k.req.indexOf("Sec-WebSocket-Key:");
  if (p < 0) p = k.req.indexOf("sec-websocket-key:");
  if (p >= 0) {
    int e = k.req.indexOf("\r\n", p);
    key = k.req.substring(p + 18, e);
    key.trim();
  }
  bool keyOk = false;
  int q = first.indexOf("key=");
  if (q >= 0) {
    int e = first.indexOf(' ', q);
    int a = first.indexOf('&', q);
    if (a >= 0 && a < e) e = a;
    keyOk = keyGood(first.substring(q + 4, e));
  }
  if (!first.startsWith("GET ") || !key.length() || !keyOk) {
    k.c.print(keyOk ? "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n" : "HTTP/1.1 401 Unauthorized\r\nConnection: close\r\n\r\n");
    Comms::log(String(TR("WiFi app: rechazada ", "WiFi app: refused ")) + k.c.remoteIP().toString() + (keyOk ? "" : TR(" (clave)", " (key)")));
    wsDrop(k, "");
    return;
  }
  String acc = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t dig[20];
  sha1((const uint8_t*)acc.c_str(), acc.length(), dig);
  k.c.print(String("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ") + base64(dig, 20) + "\r\n\r\n");
  k.open = true;
  k.req = "";
  Comms::log(String(TR("WiFi app: conectada ", "WiFi app: connected ")) + k.c.remoteIP().toString());
}

static void wsPayloadByte(WsClient& k, uint8_t b) {
  if (k.op == 1 || k.op == 2 || k.op == 0) {
    if (b == '\n' || b == '\r') {
      k.line.trim();
      if (k.line.length()) Comms::jsonLine(k.line);
      k.line = "";
    } else if (k.line.length() < WS_MAX_PAYLOAD) {
      k.line += (char)b;
    }
  } else if (k.ctrl.length() < 125) {
    k.ctrl += (char)b;
  }
}

static void wsFrameDone(WsClient& k) {
  if (k.op == 1 || k.op == 2 || k.op == 0) {
    // Una trama de texto sin salto de línea al final cuenta como una línea entera
    if (k.line.length()) { String l = k.line; k.line = ""; l.trim(); if (l.length()) Comms::jsonLine(l); }
  } else if (k.op == 9) {
    wsFrame(k, 0xA, (const uint8_t*)k.ctrl.c_str(), k.ctrl.length());  // pong
  } else if (k.op == 8) {
    wsFrame(k, 0x8, nullptr, 0);
    wsDrop(k, "");
    return;
  }
  k.ctrl = "";
  k.st = 0;
}

// Lector de tramas byte a byte (estados: 0 cabecera, 1 longitud, 2 longitud extendida, 3
// máscara, 4 carga)
static void wsByte(WsClient& k, uint8_t b) {
  switch (k.st) {
    case 0: k.op = b & 0x0F; k.st = 1; break;
    case 1:
      if (!(b & 0x80)) { wsDrop(k, TR("(trama sin máscara)", "(unmasked frame)")); return; }
      k.len = b & 0x7F;
      k.ext = k.len == 126 ? 2 : k.len == 127 ? 8 : 0;
      if (k.ext) k.len = 0;
      k.got = 0;
      k.st = k.ext ? 2 : 3;
      break;
    case 2:
      k.len = (k.len << 8) | b;
      if (++k.got == k.ext) {
        if (k.len > WS_MAX_PAYLOAD) { wsDrop(k, TR("(trama demasiado larga)", "(frame too long)")); return; }
        k.got = 0;
        k.st = 3;
      }
      break;
    case 3:
      k.mask[k.got++] = b;
      if (k.got == 4) {
        k.got = 0;
        k.st = 4;
        if (!k.len) wsFrameDone(k);
      }
      break;
    case 4:
      wsPayloadByte(k, b ^ k.mask[k.got % 4]);
      if (++k.got == k.len) wsFrameDone(k);
      break;
  }
}

static void wsPoll() {
  if (!cfg.net.http) {
    for (auto& k : ws) if (k.c) wsDrop(k, "");
    return;
  }
  if (wsSrv.hasClient()) {
    WiFiClient nc = wsSrv.available();
    bool placed = false;
    for (auto& k : ws)
      if (!placed && (!k.c || !k.c.connected())) {
        wsDrop(k, "");
        k.c = nc;
        k.c.setNoDelay(true);
        k.since = millis();
        placed = true;
      }
    if (!placed) {
      nc.print("HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n\r\n");
      nc.stop();  // como mucho dos apps a la vez
    }
  }
  for (auto& k : ws) {
    if (!k.c) continue;
    if (!k.c.connected()) {
      if (k.open) wsDrop(k, "");
      else k.c.stop();
      continue;
    }
    if (!k.open) {
      while (k.c.available() && k.req.length() < 1500) {
        k.req += (char)k.c.read();
        if (k.req.endsWith("\r\n\r\n")) { wsHandshake(k); break; }
      }
      if (!k.open && k.c && (k.req.length() >= 1500 || millis() - k.since > 5000)) wsDrop(k, "");
      continue;
    }
    for (int n = 0; k.open && n < 2048 && k.c.available(); ++n) wsByte(k, (uint8_t)k.c.read());
  }
}

void jsonOut(const String& line) {
  for (auto& k : ws)
    if (k.open && k.c.connected()) wsFrame(k, 0x1, (const uint8_t*)line.c_str(), line.length());
}

static uint8_t wsCount() {
  uint8_t n = 0;
  for (auto& k : ws) n += k.open && k.c.connected();
  return n;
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
  String k = http.hasHeader("X-API-Key") ? http.header("X-API-Key") : http.arg("key");
  if (keyGood(k)) return true;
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
                "KISS TCP: " + String(KISS_PORT) + "\nJSON (WebSocket, app): ws://" + WiFi.localIP().toString() + ":" + String(WS_PORT) + "/\n");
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
  wsSrv.begin();
  wsSrv.setNoDelay(true);
  if (MDNS.begin(host)) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("kiss-tnc", "tcp", KISS_PORT);
    MDNS.addService("chirptenna", "tcp", WS_PORT);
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

// La WiFi y el Bluetooth comparten la antena. Con la reconexión automática de Arduino, un equipo lejos
// de su red la busca sin parar y el Bluetooth va a trompicones o se corta: se busca de vez en cuando,
// y menos si hay un móvil conectado.
static uint32_t wifiTry = 0;
static uint8_t wifiFails = 0;

static void wifiRetry() {
  static const uint8_t WAIT_S[] = {15, 30, 60};
  uint32_t wait = Comms::bleConnected() ? 180 : WAIT_S[min<uint8_t>(wifiFails, 2)];
  if (millis() - wifiTry < wait * 1000UL) return;
  wifiTry = millis();
  if (wifiFails < 255) wifiFails++;
  WiFi.disconnect();
  WiFi.begin(cfg.wifi.ssid, cfg.wifi.pass);
}

static void wifiStart() {
  wifiTry = millis();
  wifiFails = 0;
  WiFi.disconnect(true);
  if (!wifiOn()) {
    WiFi.mode(WIFI_OFF);
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(host);
  WiFi.setAutoReconnect(false);  // lo hace wifiRetry()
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
    wifiTry = millis();
    wifiFails = 0;
    Comms::log(up ? String(TR("WiFi: conectado, IP ", "WiFi: connected, IP ")) + WiFi.localIP().toString() + " (" + host + ".local)"
                  : String(TR("WiFi: desconectado", "WiFi: disconnected")));
  }
  if (!up) {
    if (wifiOn()) wifiRetry();
    return;
  }
  startServices();
  http.handleClient();
  kissPoll();
  wsPoll();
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
  o["appClients"] = wsCount();
}

}  // namespace Net
#endif
