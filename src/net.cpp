// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Red en ESP32: WiFi, iGate APRS-IS, KISS por TCP, API HTTP y JSON por WebSocket (ver net.h).
// Nada de aquí puede parar el bucle, que es el que atiende la radio y los botones: conectar con
// APRS-IS va en su propia tarea, y a quien no lee lo que se le manda se le corta.
#include "platform.h"
#if defined(CHIRP_ESP32)
#include "net.h"
#include "admin_link.h"
#include "airtime.h"
#include "app.h"
#include "comms.h"
#include "vault.h"
#include "config.h"
#include "kiss.h"
#include "lang.h"
#include "state.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#include <lwip/sockets.h>

namespace Net {

static const uint16_t KISS_PORT = 8001;
static const uint16_t IS_RETRY_S[] = {30, 60, 120, 300};  // reintentos a APRS-IS, cada vez más espaciados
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

// Escribe todo o nada: WiFiClient::write() espera hasta 10 s a que el otro lado lea, y mientras el
// equipo ni oye ni atiende el botón. Quien no lee en WRITE_MS (o se ha ido de la WiFi), fuera
static const uint32_t WRITE_MS = 200;
static bool put(WiFiClient& c, const void* data, size_t n) {
  const uint8_t* p = (const uint8_t*)data;
  uint32_t t0 = millis();
  while (n) {
    int r = c.fd() < 0 ? -1 : lwip_send(c.fd(), p, n, MSG_DONTWAIT);
    if (r > 0) {
      p += r;
      n -= r;
      continue;
    }
    bool full = r < 0 && c.fd() >= 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOMEM);
    if (!full || millis() - t0 >= WRITE_MS) {
      c.stop();
      return false;
    }
    delay(2);
  }
  return true;
}
static bool put(WiFiClient& c, const String& s) { return put(c, s.c_str(), s.length()); }

// ---------------------------------------------------------------- clave de la WiFi
// Aparte del PIN del Bluetooth: viaja sin cifrar por la red, y quien la capture no debe poder
// emparejarse. Sin una puesta a mano, se crea al azar (60 bits)
void ensureKey() {
  char* k = cfg.net.apiKey;
  char pin[8];
  snprintf(pin, sizeof(pin), "%06lu", (unsigned long)Vault::data().pin);
  if (k[0] && strcmp(k, pin) && strcmp(k, "123456")) return;
  static const char ABC[] = "abcdefghjkmnpqrstuvwxyz234567892";  // 32, sin las que se confunden
  uint8_t r[12];
  Vault::random(r, sizeof(r));
  for (int i = 0; i < 12; ++i) k[i] = ABC[r[i] & 31];
  k[12] = 0;
  ConfigStore::save();
}

// Cinco fallos seguidos y esa dirección espera un minuto. Por dirección: quien prueba claves no deja
// fuera al dueño
static bool keyGood(const String& k, IPAddress from) {
  static struct { uint32_t ip, at; uint8_t n; } who[8];
  uint32_t ip = (uint32_t)from, now = millis();
  auto* s = &who[0];
  for (auto& w : who) {
    if (w.n && w.ip == ip) { s = &w; break; }
    if (!w.n || (s->n && now - w.at > now - s->at)) s = &w;
  }
  if (s->n && (s->ip != ip || now - s->at >= 60000)) s->n = 0;
  if (s->n >= 5) return false;
  const char* key = cfg.net.apiKey;
  size_t n = strlen(key);
  uint8_t d = n < 6 || k.length() != n;  // sin clave no entra nadie
  for (size_t i = 0; i < n; ++i) d |= key[i] ^ (i < k.length() ? k[i] : 0);
  if (!d) {
    s->n = 0;
    return true;
  }
  if (k.length()) {  // sin clave no es un intento
    s->ip = ip;
    s->at = now;
    s->n++;
  }
  return false;
}

static String urlDecode(const String& s, bool form = false) {
  String o;
  for (size_t i = 0; i < s.length(); ++i) {
    if (s[i] == '%' && i + 2 < s.length() && isxdigit((uint8_t)s[i + 1]) && isxdigit((uint8_t)s[i + 2])) {
      o += (char)strtol(s.substring(i + 1, i + 3).c_str(), nullptr, 16);
      i += 2;
    } else {
      o += form && s[i] == '+' ? ' ' : s[i];
    }
  }
  return o;
}

// Valor de «nombre=...» en una query o un formulario
static String argOf(const String& q, const char* name, bool form = false) {
  size_t i = 0, n = strlen(name);
  while (i < q.length()) {
    int e = q.indexOf('&', i);
    if (e < 0) e = q.length();
    if (q.substring(i, i + n) == name && q[i + n] == '=') return urlDecode(q.substring(i + n + 1, e), form);
    i = e + 1;
  }
  return "";
}

// Valor de una cabecera HTTP (el nombre, en minúsculas)
static String headerOf(const String& head, const char* name) {
  size_t n = strlen(name);
  int i = head.indexOf("\r\n");
  while (i >= 0) {
    i += 2;
    int e = head.indexOf("\r\n", i);
    if (e <= i) break;
    String h = head.substring(i, i + n);
    h.toLowerCase();
    if (h == name && head[i + n] == ':') {
      String v = head.substring(i + n + 1, e);
      v.trim();
      return v;
    }
    i = e;
  }
  return "";
}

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
static uint8_t isFails = 0;  // intentos seguidos sin que el servidor conteste al saludo
static uint32_t isTry = 0, isLastRx = 0, isLastBeacon = 0, isLastToRf = 0, isToRfAir = 0;
static uint32_t nRfToIs = 0, nIsToRf = 0;
static struct {
  uint32_t h;
  uint32_t ms;
} gated[16];
static uint8_t gatedIdx = 0;

static bool isReady() { return is.connected() && isVerified; }

static void isSend(const String& line) {
  // Con un salto de línea dentro, un paquete oído por radio sería varias líneas con nuestra firma
  if (!isReady() || !Aprs::oneLine(line)) return;
  put(is, line + "\r\n");
}

void sendIs(const String& line) { isSend(line); }

// Buscar el servidor (DNS) y conectar puede tardar 20 s sin Internet: lo hace una tarea aparte, de un
// solo uso, que deja aquí la conexión hecha
enum : uint8_t { JOB_NONE, JOB_RUN, JOB_OK, JOB_FAIL };
static volatile uint8_t isJob = JOB_NONE;
static struct { char server[sizeof(cfg.igate.server)]; uint16_t port; WiFiClient* c; } isReq;

static void isTask(void*) {
  bool ok = isReq.c->connect(isReq.server, isReq.port, 5000);
  isJob = ok ? JOB_OK : JOB_FAIL;
  vTaskDelete(nullptr);
}

static void isConnect() {
  isTry = millis() | 1;
  if (isFails < 255) isFails++;
  isVerified = false;
  isLine = "";
  isReq.c = new WiFiClient();
  strlcpy(isReq.server, cfg.igate.server, sizeof(isReq.server));
  isReq.port = cfg.igate.port;
  isJob = JOB_RUN;
  if (xTaskCreate(isTask, "aprsis", 6144, nullptr, 1, nullptr) != pdPASS) isJob = JOB_FAIL;
}

// El final de la tarea. want: sigue haciendo falta
static void isConnected(bool want) {
  bool ok = isJob == JOB_OK;
  isJob = JOB_NONE;
  WiFiClient c = *isReq.c;
  delete isReq.c;
  isReq.c = nullptr;
  bool same = !strcmp(isReq.server, cfg.igate.server) && isReq.port == cfg.igate.port;
  if (!want || !same) {
    c.stop();
    isTry = 0;
    isFails = 0;
    return;
  }
  if (!ok) {
    isTry = millis() | 1;
    Comms::log(String(TR("iGate: sin conexión con ", "iGate: cannot reach ")) + cfg.igate.server);
    return;
  }
  is = c;
  isLastRx = millis();
  isLastBeacon = millis() - cfg.igate.beaconSec * 1000UL + 30000;  // primera baliza a los 30 s
  String login = "user " + myCall() + " pass " + String(cfg.igate.passcode) + " vers Chirptenna-APRS " CHIRP_FW_VERSION;
  if (cfg.igate.filter[0] && Aprs::oneLine(cfg.igate.filter)) login += String(" filter ") + cfg.igate.filter;
  put(is, login + "\r\n");
  Comms::log(String(TR("iGate: conectado a ", "iGate: connected to ")) + cfg.igate.server);
}

static bool marked(const String& path) {
  String p = path;
  p.toUpperCase();
  static const char* NO[] = {"TCPXX", "NOGATE", "RFONLY"};
  for (const char* n : NO)
    if (p.indexOf(n) >= 0) return true;
  return false;
}

// Tope por quien escribe: 12 mensajes de Internet a radio cada hora
static bool isSenderOk(const String& src) {
  static struct { char call[10]; uint32_t at; uint8_t n; } who[16];
  uint32_t now = millis();
  auto* s = &who[0];
  for (auto& w : who) {
    if (w.n && src.equalsIgnoreCase(w.call)) { s = &w; break; }
    if (!w.n || (s->n && now - w.at > now - s->at)) s = &w;
  }
  if (!s->n || !src.equalsIgnoreCase(s->call) || now - s->at >= 3600000UL) {
    strlcpy(s->call, src.c_str(), sizeof(s->call));
    s->at = now;
    s->n = 0;
  }
  if (s->n >= 12) return false;
  s->n++;
  return true;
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
  if (marked(p.path) || Aprs::noCall(p.src) || !Aprs::oneLine(p.info) || m.text.length() > 67 ||
      BlockList::has(cfg.digi.block, p.src.c_str())) return;
  // Como mucho, una décima parte del tiempo en el aire
  if (isLastToRf && millis() - isLastToRf < max(IS_TO_RF_GAP_MS, isToRfAir * 10)) {
    Comms::log(String(TR("iGate: mensaje para ", "iGate: message for ")) + m.to + TR(" descartado (demasiado seguido)", " dropped (too soon)"));
    return;
  }
  // Tercero (APRS101 cap. 17): }ORIGEN>DESTINO,TCPIP,NOSOTROS*:info
  String hdr = myCall() + ">" CHIRP_TOCALL;
  if (cfg.path[0]) hdr += String(",") + cfg.path;
  if (!isSenderOk(p.src)) return;
  String pkt = hdr + ":}" + p.src + ">" + p.dest + ",TCPIP," + myCall() + "*:" + p.info;
  if (App::sendRaw(pkt)) {
    isLastToRf = millis() | 1;
    isToRfAir = Airtime::loraMs(pkt.length() + 3);
    nIsToRf++;
  }
}

static void isLineIn(const String& line) {
  isLastRx = millis();
  if (line.startsWith("#")) {
    if (line.indexOf("logresp") >= 0) {
      isFails = 0;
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
  if (isJob == JOB_RUN) return;
  if (isJob != JOB_NONE) isConnected(want);
  if (!want) {
    if (is.connected()) is.stop();
    isVerified = false;
    return;
  }
  if (!is.connected()) {
    isVerified = false;
    uint32_t wait = IS_RETRY_S[isFails ? min<uint8_t>(isFails - 1, 3) : 0] * 1000UL;
    if (!isTry || millis() - isTry > wait) isConnect();
    return;
  }
  // Dos líneas por vuelta: aunque lleguen cien seguidas, la radio y el botón se siguen atendiendo
  for (int n = 0, lines = 0; n < 1024 && lines < 2 && is.available(); ++n) {
    char c = is.read();
    if (c == '\n') {
      isLine.trim();
      if (isLine.length()) isLineIn(isLine);
      isLine = "";
      lines++;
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
static bool kissNew[2];  // aún no ha mandado nada

// Abre o cierra un puerto según la configuración: lo apagado ni escucha
static bool listening(WiFiServer& s, bool want, bool& on) {
  if (want != on) {
    on = want;
    if (on) {
      s.begin();
      s.setNoDelay(true);
    } else {
      s.end();
    }
  }
  return on;
}

static void kissPoll() {
  static bool on = false;
  if (!listening(kissSrv, cfg.net.kissTcp, on)) {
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
        kissNew[i] = true;
        placed = true;
        Comms::log(String(TR("KISS TCP: conectado ", "KISS TCP: connected ")) + nc.remoteIP().toString());
      }
    if (!placed) nc.stop();  // como mucho dos programas a la vez
  }
  for (uint8_t i = 0; i < 2; ++i) {
    WiFiClient& c = kissCli[i];
    if (!c || !c.connected()) continue;
    for (int n = 0; n < 1024 && c.available(); ++n) {
      int b = c.read();
      // Un programa KISS empieza por FEND. Una página web que pruebe aquí, por «POST /...»: fuera
      if (kissNew[i] && b != 0xC0) {
        c.stop();
        break;
      }
      kissNew[i] = false;
      if (b >= 0 && kissDec[i].feed((uint8_t)b)) Comms::kissFrameIn(kissDec[i].frame(), kissDec[i].length(), "KISS TCP");
    }
  }
}

void kissOut(const uint8_t* k, size_t n) {
  if (!cfg.net.kissTcp) return;
  for (auto& c : kissCli)
    if (c && c.connected()) put(c, k, n);
}

// ---------------------------------------------------------------- JSON por WebSocket
// El mismo protocolo de líneas JSON que por USB y BLE, para la app por WiFi:
// ws://<ip>:81/?key=... Activo con la API HTTP y con su clave.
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
  static uint8_t hdr[4];
  size_t h = 0;
  hdr[h++] = 0x80 | op;
  if (n < 126) hdr[h++] = n;
  else { hdr[h++] = 126; hdr[h++] = n >> 8; hdr[h++] = n & 0xFF; }
  if (put(k.c, hdr, h) && n) put(k.c, p, n);
}

static void wsDrop(WsClient& k, const char* why) {
  if (k.open) Comms::log(String(TR("WiFi app: desconectada ", "WiFi app: disconnected ")) + why);
  k.c.stop();
  k.open = false;
  k.req = k.line = k.ctrl = "";
  k.st = 0;
}

// Las páginas que pueden abrir el WebSocket: la web del proyecto, la app y las de este mismo
// ordenador. Los programas no mandan «Origin»
static bool originOk(const String& o) {
  if (!o.length() || o == "https://sqtactical.github.io") return true;
  int p = o.indexOf("://");
  String h = p < 0 ? "" : o.substring(p + 3);
  return h == "localhost" || h.startsWith("localhost:") || h == "127.0.0.1" || h.startsWith("127.0.0.1:");
}

// Petición HTTP de entrada: comprueba la clave y contesta el saludo
static void wsHandshake(WsClient& k) {
  int eol = k.req.indexOf("\r\n");
  String first = k.req.substring(0, eol);
  String key = headerOf(k.req, "sec-websocket-key");
  bool keyOk = false;
  int q = first.indexOf('?');
  if (q >= 0) {
    int e = first.indexOf(' ', q);
    keyOk = originOk(headerOf(k.req, "origin")) && keyGood(argOf(first.substring(q + 1, e), "key"), k.c.remoteIP());
  }
  if (!first.startsWith("GET ") || !key.length() || !keyOk) {
    put(k.c, keyOk ? "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n" : "HTTP/1.1 401 Unauthorized\r\nConnection: close\r\n\r\n");
    Comms::log(String(TR("WiFi app: rechazada ", "WiFi app: refused ")) + k.c.remoteIP().toString() + (keyOk ? "" : TR(" (clave)", " (key)")));
    wsDrop(k, "");
    return;
  }
  String acc = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t dig[20];
  sha1((const uint8_t*)acc.c_str(), acc.length(), dig);
  put(k.c, String("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ") + base64(dig, 20) + "\r\n\r\n");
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
  static bool on = false;
  if (!listening(wsSrv, cfg.net.http, on)) {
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
      put(nc, "HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n\r\n");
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

// Una trama de texto con algo que no sea UTF-8 hace que el navegador corte la conexión, y por radio
// llega cualquier cosa: esas líneas van como binarias
static bool utf8(const String& s) {
  for (size_t i = 0, n = s.length(); i < n;) {
    uint8_t c = s[i++];
    int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    if (more < 0 || i + more > n) return false;
    uint8_t d = more ? s[i] : 0;
    if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F)) return false;
    while (more--)
      if (((uint8_t)s[i++] & 0xC0) != 0x80) return false;
  }
  return true;
}

void jsonOut(const String& line) {
  int op = 0;
  for (auto& k : ws)
    if (k.open && k.c.connected()) {
      if (!op) op = utf8(line) ? 0x1 : 0x2;
      wsFrame(k, op, (const uint8_t*)line.c_str(), line.length());
    }
}

static uint8_t wsCount() {
  uint8_t n = 0;
  for (auto& k : ws) n += k.open && k.c.connected();
  return n;
}

// ---------------------------------------------------------------- API HTTP
// Servidor mínimo: una petición por conexión, leída a trozos en cada vuelta del bucle. WebServer
// esperaba dentro de handleClient() a que el otro lado acabase de escribir
static WiFiServer httpSrv(80);
struct HttpClient {
  WiFiClient c;
  String head, body;
  bool gotHead = false;
  size_t need = 0;
  uint32_t since = 0;
};
static HttpClient hc[2];
static const size_t HTTP_HEAD = 2048, HTTP_BODY = 1024;
static const uint32_t HTTP_MS = 5000;

static void answer(HttpClient& h, int code, const char* type, const String& body) {
  const char* what = code == 200 ? "OK" : code == 204 ? "No Content" : code == 401 ? "Unauthorized" : code == 403 ? "Forbidden"
                   : code == 404 ? "Not Found" : code == 409 ? "Conflict" : code == 413 ? "Payload Too Large" : "Bad Request";
  String r = "HTTP/1.1 " + String(code) + " " + what +
             "\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS"
             "\r\nAccess-Control-Allow-Headers: Content-Type, X-API-Key"
             // Chrome: una web pública que llama a una IP de casa necesita este permiso
             "\r\nAccess-Control-Allow-Private-Network: true\r\nConnection: close";
  if (body.length()) r += String("\r\nContent-Type: ") + type;
  r += "\r\nContent-Length: " + String(body.length()) + "\r\n\r\n";
  put(h.c, r + body);
}

static void answer(HttpClient& h, int code, const JsonDocument& d) {
  String out;
  serializeJson(d, out);
  answer(h, code, "application/json", out);
}

static void answerErr(HttpClient& h, int code, const char* msg) {
  JsonDocument d;
  d["ok"] = false;
  d["error"] = msg;
  answer(h, code, d);
}

static void httpRequest(HttpClient& h) {
  String first = h.head.substring(0, h.head.indexOf("\r\n"));
  int a = first.indexOf(' '), b = first.indexOf(' ', a + 1);
  if (a < 1 || b < 0) return answerErr(h, 400, "HTTP");
  String method = first.substring(0, a), path = first.substring(a + 1, b), query;
  int q = path.indexOf('?');
  if (q >= 0) {
    query = path.substring(q + 1);
    path = path.substring(0, q);
  }
  if (method == "OPTIONS") return answer(h, 204, "", "");
  // Sin clave, solo qué es: ni el indicativo ni la versión
  if (method == "GET" && path == "/") return answer(h, 200, "text/plain; charset=utf-8", CHIRP_NAME_LONG "\n");
  bool get = method == "GET" && path == "/api/status", post = method == "POST";
  bool msg = post && path == "/api/msg", raw = post && path == "/api/raw";
  if (!get && !msg && !raw) return answerErr(h, 404, "404");

  String key = headerOf(h.head, "x-api-key");
  if (!key.length()) key = argOf(query, "key");
  if (!keyGood(key, h.c.remoteIP())) return answerErr(h, 401, TR("clave incorrecta", "wrong key"));
  JsonDocument d;
  if (get) {
    Comms::statusJson(d.to<JsonObject>());
    return answer(h, 200, d);
  }
  // Parámetros en JSON (cuerpo) o como formulario o query
  JsonDocument in;
  bool json = h.body.startsWith("{") && !deserializeJson(in, h.body);
  auto param = [&](const char* n) {
    if (json && in[n].is<const char*>()) return String(in[n].as<const char*>());
    String v = argOf(h.body, n, true);
    return v.length() ? v : argOf(query, n, true);
  };
  bool ok;
  if (msg) {
    String to = param("to");
    ok = App::sendMessage(to, param("text"));
    Comms::log(String("HTTP ") + (ok ? TR("mensaje a ", "message to ") : TR("mensaje NO enviado a ", "message NOT sent to ")) + to);
    if (!ok) d["error"] = TR("no enviado (solo RX, batería, radio o datos vacíos)", "not sent (RX only, battery, radio or empty fields)");
  } else {
    ok = App::sendRaw(param("tnc2"));
    if (!ok) d["error"] = TR("no enviado (formato, solo RX, batería, radio o no es tu indicativo)", "not sent (format, RX only, battery, radio or not your callsign)");
  }
  d["ok"] = ok;
  answer(h, ok ? 200 : 409, d);
}

static void httpDrop(HttpClient& h) {
  h.c.stop();
  h.head = h.body = "";
  h.gotHead = false;
  h.need = 0;
}

static void httpPoll() {
  static bool on = false;
  if (!listening(httpSrv, cfg.net.http, on)) {
    for (auto& h : hc) if (h.c) httpDrop(h);
    return;
  }
  for (auto& h : hc) {
    if (!h.c) {
      if (!httpSrv.hasClient()) continue;
      httpDrop(h);
      h.c = httpSrv.available();
      h.c.setNoDelay(true);
      h.since = millis();
      if (!h.c) continue;
    }
    // Todo el rato que se le da, no el que pasa entre letra y letra
    if (!h.c.connected() || millis() - h.since > HTTP_MS) {
      httpDrop(h);
      continue;
    }
    for (int n = 0; n < 1024 && h.c.available(); ++n) {
      char c = (char)h.c.read();
      if (h.gotHead) {
        h.body += c;
        if (h.body.length() >= h.need) break;
        continue;
      }
      h.head += c;
      if (h.head.length() > HTTP_HEAD) break;
      if (c == '\n' && h.head.endsWith("\r\n\r\n")) {
        h.gotHead = true;
        h.need = (size_t)max(0L, headerOf(h.head, "content-length").toInt());
        if (!h.need || h.need > HTTP_BODY) break;
      }
    }
    if (h.head.length() > HTTP_HEAD || h.need > HTTP_BODY) {
      answerErr(h, 413, "413");
      httpDrop(h);
    } else if (h.gotHead && h.body.length() >= h.need) {
      httpRequest(h);
      httpDrop(h);
    }
  }
}

static void startServices() {
  if (servicesUp) return;
  servicesUp = true;
  if (MDNS.begin(host)) {
    if (cfg.net.http) {
      MDNS.addService("http", "tcp", 80);
      MDNS.addService("chirptenna", "tcp", WS_PORT);
    }
    if (cfg.net.kissTcp) MDNS.addService("kiss-tnc", "tcp", KISS_PORT);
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
    isFails = 0;
  }
  static bool wasUp = false;
  bool up = wifiUp();
  if (up != wasUp) {
    wasUp = up;
    wifiTry = millis();
    wifiFails = 0;
    isTry = 0;  // red nueva: a APRS-IS sin esperar
    isFails = 0;
    Comms::log(up ? String(TR("WiFi: conectado, IP ", "WiFi: connected, IP ")) + WiFi.localIP().toString() + " (" + host + ".local)"
                  : String(TR("WiFi: desconectado", "WiFi: disconnected")));
  }
  if (!up) {
    if (wifiOn()) wifiRetry();
    return;
  }
  startServices();
  httpPoll();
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
// La administración por radio se queda en la radio: en Internet cualquiera la podría ir guardando
static bool isAdm(const Aprs::Packet& p) {
  Aprs::Msg m;
  return Aprs::parseMessage(p, m) && AdmLink::isAdm(m.text.c_str());
}

static bool gateable(const Aprs::Packet& p) {
  String path = p.path;
  path.toUpperCase();
  if (path.indexOf("TCPIP") >= 0 || marked(path)) return false;
  if (!p.info.length() || Aprs::noCall(p.src) || isAdm(p)) return false;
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
  // qAR: este iGate también lleva mensajes de Internet a la radio. qAO: solo sube
  bool both = cfg.igate.isToRf && ConfigStore::canTransmit() && !st.lowBat;
  line += (both ? ",qAR," : ",qAO,") + myCall() + ":" + p.info;
  isSend(line);
  nRfToIs++;
}

void ownTx(const String& tnc2) {
  if (!isReady()) return;
  Aprs::Packet p;
  if (!Aprs::parse(tnc2, p)) return;
  // Solo lo nuestro (no lo repetido como digi) y nunca un tercero: volvería a Internet
  bool mine = p.src.equalsIgnoreCase(myCall()) || p.src.equalsIgnoreCase(App::sosCall());
  if (!mine || !p.info.length() || p.info[0] == '}' || isAdm(p)) return;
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
