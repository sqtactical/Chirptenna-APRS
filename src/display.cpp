// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Interfaz OLED I2C 128x64 (SSD1306 / SH1106) con U8g2, e-ink (Wireless Paper, T-Echo: ver
// gfx_eink.cpp) y pantallas a color (Wireless Tracker, T114, T190, T-Deck, Pager: gfx_tft.cpp)
#include "lang.h"
#include "display.h"
#include "admin.h"
#include "gfx.h"
#include "app.h"
#include "airtime.h"
#include "aprs.h"
#include "board.h"
#include "comms.h"
#include "config.h"
#include "net.h"
#include "peripherals.h"
#include "platform.h"
#include "radio.h"
#include "state.h"
#include "keys.h"
#include <U8g2lib.h>
#include <Wire.h>

namespace Display {

// ---------------------------------------------------------------- estilo
// 6x10 es el mínimo legible en 0,96"; los datos clave van en Helvetica negrita.
#define F_BODY u8g2_font_6x10_tf
#define F_BIG u8g2_font_helvB14_tf
#define F_HUGE u8g2_font_helvB18_tf
#define F_TITLE u8g2_font_helvB12_tf
static const int W = 128, BAR = 11, ROW = 13;  // barra de estado y paso de las listas

static Gfx* oled = nullptr;
static uint32_t lastActivity = 0;
static bool asleep = false;
#define F_POPT u8g2_font_helvB10_tf  // título de la barra del aviso
static String flashTitle, flashLine;
static uint32_t flashUntil = 0;
static uint8_t flashDots = 0;  // pulsaciones que dispararon el aviso (puntos en la barra)
static uint8_t pressDots = 0;  // pulsaciones contadas mientras aún se está pulsando
static String rxText;
static uint32_t rxUntil = 0;

// ---------------------------------------------------------------- iconos 8x8
static const uint8_t ICON_GPS[] = {0x3C, 0x7E, 0x66, 0x7E, 0x3C, 0x18, 0x18, 0x00};
static const uint8_t ICON_BT[] = {0x08, 0x18, 0x2A, 0x1C, 0x1C, 0x2A, 0x18, 0x08};
// WiFi (ondas, 7x6). Va en un recuadro como el del modo, junto al de iGate («I»). Solo ESP32.
static const uint8_t ICON_WIFI[] = {0x3E, 0x41, 0x1C, 0x22, 0x08, 0x08};
// carta 9x7 (mensajes sin leer)
static const uint8_t ICON_MSG[] = {0xFF, 0x01, 0x83, 0x01, 0x45, 0x01, 0x29, 0x01, 0x11, 0x01, 0x01, 0x01, 0xFF, 0x01};

static uint8_t unreadMsgs() {
  uint8_t n = 0;
  for (uint8_t i = 0; i < st.msgN; ++i) n += st.msgs[i].unread;
  return n;
}

// ---------------------------------------------------------------- utilidades
static int textW(const char* s) { return oled->getUTF8Width(s); }
static void text(int x, int y, const char* s) { oled->drawUTF8(x, y, s); }
static void textRight(int xr, int y, const char* s) { text(xr - textW(s), y, s); }
static void textCenter(int y, const char* s) { text((W - textW(s)) / 2, y, s); }

// Título centrado; si no cabe con la fuente grande, baja a la de cuerpo
static void titleCenter(int y, const char* s, const uint8_t* font) {
  oled->setFont(font);
  if (textW(s) > W - 2) oled->setFont(F_BODY);
  textCenter(y, s);
}

static void fmtAgo(char* b, size_t n, uint32_t ms) {
  uint32_t s = (millis() - ms) / 1000;
  if (s < 60 && oled && oled->eink()) snprintf(b, n, "<1m");  // e-ink: sin segundos (no refresca cada uno)
  else if (s < 60) snprintf(b, n, "%lus", (unsigned long)s);
  else if (s < 3600) snprintf(b, n, "%lum", (unsigned long)(s / 60));
  else snprintf(b, n, "%luh", (unsigned long)(s / 3600));
}

static void fmtDist(char* b, size_t n, float km) {
  if (km < 0) snprintf(b, n, "--");
  else if (km < 10) snprintf(b, n, "%.1fkm", km);
  else snprintf(b, n, "%.0fkm", km);
}

// Flecha dentro de un círculo apuntando a `deg` (0 = arriba/norte)
static void compass(int cx, int cy, int r, float deg) {
  oled->drawCircle(cx, cy, r);
  float a = deg * DEG_TO_RAD;
  float tipR = r - 2, baseR = r * 0.55f;
  int tx = cx + tipR * sinf(a), ty = cy - tipR * cosf(a);
  int b1x = cx + baseR * sinf(a + 2.5f), b1y = cy - baseR * cosf(a + 2.5f);
  int b2x = cx + baseR * sinf(a - 2.5f), b2y = cy - baseR * cosf(a - 2.5f);
  oled->drawTriangle(tx, ty, b1x, b1y, b2x, b2y);
}

static const char* modeShort() {
  if (!ConfigStore::canTransmit()) return "RX";
  if (st.lowBat) return "BAT";  // batería baja: escucha, pero no transmite
  switch (cfg.mode) {
    case OpMode::Digi: return "DIGI";
    case OpMode::TrackerDigi: return "T+D";
    default: return "TRK";
  }
}

static const char* modeLong() {
  if (!ConfigStore::canTransmit()) return TR("Solo RX", "RX only");
  switch (cfg.mode) {
    case OpMode::Digi: return "Digi";
    case OpMode::TrackerDigi: return "Trk+Digi";
    default: return "Tracker";
  }
}

// ---------------------------------------------------------------- barra de estado
static void statusBar() {
  oled->setFont(F_BODY);
  // modo en una etiqueta invertida
  const char* m = modeShort();
  int mw = textW(m) + 4;
  oled->drawBox(0, 0, mw, BAR - 1);
  oled->setDrawColor(0);
  text(2, 0, m);
  oled->setDrawColor(1);
  int x = mw + 5;
  // GPS: icono + satélites (el icono parpadea si busca)
  if (Gps::powered()) {
    if (Gps::hasFix() || oled->eink() || (millis() / 500) % 2) oled->drawXBM(x, 1, 8, 8, ICON_GPS);
    char b[4];
    snprintf(b, sizeof(b), "%u", Gps::sats());
    text(x + 9, 0, b);
    x += 9 + textW(b) + 4;
  }
  // carta: hay mensajes sin leer (parpadea los primeros 10 s tras llegar uno)
  uint8_t un = unreadMsgs();
  if (un) {
    bool fresh = millis() - st.msgs[0].ms < 10000 && st.msgs[0].unread;
    if (!fresh || oled->eink() || (millis() / 500) % 2) oled->drawXBM(x, 1, 9, 7, ICON_MSG);
    x += 11;
    if (un > 1) {
      char b[4];
      snprintf(b, sizeof(b), "%u", un);
      text(x, 0, b);
      x += textW(b);
    }
    x += 3;
  }
  if (Comms::bleConnected()) {
    oled->drawXBM(x, 1, 8, 8, ICON_BT);
    x += 10;
  }
  // WiFi e iGate: recuadro relleno (como el del modo) si están conectados; solo el
  // contorno mientras conectan
  auto badge = [&](int w, bool up) {
    if (up) oled->drawBox(x, 0, w, BAR - 1);
    else oled->drawFrame(x, 0, w, BAR - 1);
    oled->setDrawColor(up ? 0 : 1);
  };
  if (Net::wifiOn()) {
    badge(11, Net::wifiUp());
    oled->drawXBM(x + 2, 2, 7, 6, ICON_WIFI);
    oled->setDrawColor(1);
    x += 13;
  }
  if (Net::igateOn()) {
    badge(7, Net::igateUp());
    oled->drawVLine(x + 3, 2, BAR - 5);  // «I» con remates
    oled->drawHLine(x + 2, 2, 3);
    oled->drawHLine(x + 2, BAR - 4, 3);
    oled->setDrawColor(1);
    x += 9;
  }
  // batería: icono + porcentaje
  int pct = Battery::percent();
  int bx = W - 15;
  oled->drawFrame(bx, 1, 13, 8);
  oled->drawBox(bx + 13, 3, 2, 4);
  if (pct >= 0) {
    oled->drawBox(bx + 2, 3, (9 * pct + 50) / 100, 4);
    char b[6];
    snprintf(b, sizeof(b), "%d%%", pct);
    textRight(bx - 2, 0, b);
  }
  oled->drawHLine(0, BAR, W);
}

// ---------------------------------------------------------------- páginas
enum Page : uint8_t { P_SOSRX, P_HOME, P_MOVE, P_LAST, P_LIST, P_MSG, P_DIGI, P_WX, P_CHAN, P_SYS };
static const uint8_t MAX_PAGES = 10;
static uint8_t pageIdx = 0;

static uint8_t pages(Page* out) {
  uint8_t n = 0;
  bool digi = cfg.mode != OpMode::Tracker;
  bool trk = cfg.mode != OpMode::Digi;
  if (st.sosRx.valid) out[n++] = P_SOSRX;  // el último SOS oído, la primera
  out[n++] = P_HOME;
  if (trk && Gps::powered()) out[n++] = P_MOVE;
  out[n++] = P_LAST;
  out[n++] = P_LIST;
#if defined(CHIRP_KEYBOARD)
  out[n++] = P_MSG;  // con teclado, siempre: desde ahí se escribe
#else
  if (st.msgN) out[n++] = P_MSG;  // sólo si ha llegado alguno
#endif
  if (digi && ConfigStore::canTransmit()) out[n++] = P_DIGI;
  if (Sensors::hasTemp() || Sensors::hasPress()) out[n++] = P_WX;
  out[n++] = P_CHAN;
  out[n++] = P_SYS;
  return n;
}

static void pageHome() {
  char b[28];
  titleCenter(14, ConfigStore::myCall().c_str(), F_BIG);
  oled->setFont(F_BODY);
  snprintf(b, sizeof(b), "%.3f MHz SF%u", cfg.radio.freq, cfg.radio.sf);
  textCenter(34, b);
  int s = App::secondsToBeacon();
  if (!ConfigStore::canTransmit()) snprintf(b, sizeof(b), TR("Solo escucha", "Listen only"));
  else if (st.lowBat) snprintf(b, sizeof(b), TR("Batería baja: sin TX", "Low batt: no TX"));
  else if (s < 0) snprintf(b, sizeof(b), TR("Esperando GPS", "Waiting for GPS"));
  else if (s == 0) snprintf(b, sizeof(b), TR("Baliza ahora", "Beacon now"));
  else snprintf(b, sizeof(b), TR("Baliza en %d:%02d", "Beacon in %d:%02d"), s / 60, s % 60);
  textCenter(47, b);
}

static void pageMove() {
  char b[24];
  if (!Gps::hasFix()) {
    titleCenter(17, TR("Sin posición", "No position"), F_BIG);
    oled->setFont(F_BODY);
    snprintf(b, sizeof(b), TR("Satélites: %u", "Satellites: %u"), Gps::sats());
    textCenter(40, b);
    return;
  }
  // velocidad grande + brújula; debajo altitud GPS, rumbo y coordenadas
  oled->setFont(F_HUGE);
  snprintf(b, sizeof(b), "%.0f", Gps::speedKmh());
  text(0, 13, b);
  int w = textW(b);
  oled->setFont(F_BODY);
  text(w + 3, 21, "km/h");
  compass(111, 30, 15, Gps::course());
  snprintf(b, sizeof(b), "Alt %.0fm %03.0f°", Gps::altM(), Gps::course());
  text(0, 38, b);
  snprintf(b, sizeof(b), "%.5f %.5f", Gps::lat(), Gps::lon());
  text(0, 51, b);
}

// Etiqueta pequeña de página (para las que no se entienden solas)
static void label(const char* s, const char* right = nullptr) {
  oled->setFont(F_BODY);
  text(0, BAR + 2, s);
  if (right) textRight(W, BAR + 2, right);
}

static void pageLast() {
  if (!st.heardN) {
    label(TR("Último oído", "Last heard"));
    titleCenter(30, TR("Nada aún", "Nothing yet"), F_TITLE);
    return;
  }
  const Heard& h = st.heard[0];
  char b[24], d[10], a[8];
  fmtAgo(a, sizeof(a), h.ms);
  snprintf(b, sizeof(b), TR("hace %s", "%s ago"), a);
  label(TR("Último oído", "Last heard"), b);
  oled->setFont(F_BIG);
  if (textW(h.call) > 96) oled->setFont(F_BODY);
  text(0, 24, h.call);
  if (h.bearing >= 0) compass(114, 42, 12, h.bearing);
  oled->setFont(F_BODY);
  fmtDist(d, sizeof(d), h.distKm);
  snprintf(b, sizeof(b), "%s %.0fdBm", d, h.rssi);
  text(0, 41, b);
  snprintf(b, sizeof(b), "SNR%+.0f %s", h.snr, h.viaDigi ? TR("vía digi", "via digi") : TR("directo", "direct"));
  text(0, 52, b);
}

static void pageList() {
  oled->setFont(F_BODY);
  if (!st.heardN) {
    textCenter(30, TR("Nada oído aún", "Nothing heard yet"));
    return;
  }
  for (uint8_t i = 0; i < st.heardN && i < 4; ++i) {
    const Heard& h = st.heard[i];
    int y = BAR + 2 + i * ROW;
    char d[10], a[8];
    text(0, y, h.call);
    fmtDist(d, sizeof(d), h.distKm);
    textRight(100, y, d);
    fmtAgo(a, sizeof(a), h.ms);
    textRight(W, y, a);
  }
}

// ---------------------------------------------------------------- mensajes
// Quita el último carácter (entero, aunque sea UTF-8 de varios bytes)
static void dropLastChar(char* s, size_t& len) {
  if (!len) return;
  do { len--; } while (len > 0 && ((uint8_t)s[len] & 0xC0) == 0x80);
  s[len] = 0;
}

// Recorta s para que quepa en maxW; si no cabe entero, acaba en "..."
static void fitEllipsis(char* out, size_t n, const char* s, int maxW) {
  strlcpy(out, s, n);
  if (textW(out) <= maxW) return;
  size_t len = strlen(out);
  while (len > 0) {
    dropLastChar(out, len);
    char t[72];
    snprintf(t, sizeof(t), "%s...", out);
    if (textW(t) <= maxW) {
      strlcpy(out, t, n);
      return;
    }
  }
}

// Parte el texto por palabras en hasta maxLines líneas de maxW píxeles (fuente actual);
// si sobra, la última acaba en "...". Una palabra más larga que la línea se corta.
static const uint8_t WRAP_MAX = 40;
static uint8_t wrapText(const char* s, int maxW, char (*out)[WRAP_MAX], uint8_t maxLines) {
  uint8_t n = 0;
  const char* p = s;
  while (*p && n < maxLines) {
    while (*p == ' ') p++;
    if (!*p) break;
    char* line = out[n];
    int len = 0, lastSp = -1;
    const char* q = p;
    while (*q && len < WRAP_MAX - 1) {
      line[len] = *q;
      line[len + 1] = 0;
      if (textW(line) > maxW) break;
      if (*q == ' ') lastSp = len;
      len++;
      q++;
    }
    line[len] = 0;
    if (*q && *q != ' ' && lastSp > 0) {  // partir en el último espacio
      len = lastSp;
      q = p + lastSp;
      line[len] = 0;
    }
    while (len > 0 && ((uint8_t)*q & 0xC0) == 0x80) {  // ni a mitad de un carácter UTF-8
      q--;
      line[--len] = 0;
    }
    if (q == p) break;  // no cabe ni un carácter
    n++;
    p = q;
  }
  while (*p == ' ') p++;
  if (*p && n) {  // sobra texto: la última línea acaba en "..."
    char* last = out[n - 1];
    size_t len = strlen(last);
    char t[WRAP_MAX + 4];
    for (;;) {
      snprintf(t, sizeof(t), "%s...", last);
      if (textW(t) <= maxW || !len) break;
      dropLastChar(last, len);
    }
    strlcpy(last, t, WRAP_MAX);
  }
  return n;
}

// «ahora» los primeros 60 s, si no «hace 2m»
static void fmtMsgAge(char* b, size_t n, uint32_t ms, bool withHace) {
  if (millis() - ms < 60000) {
    snprintf(b, n, TR("ahora", "now"));
    return;
  }
  char a[8];
  fmtAgo(a, sizeof(a), ms);
  if (withHace) snprintf(b, n, TR("hace %s", "%s ago"), a);
  else snprintf(b, n, "%s", a);
}

// Página: los últimos 4 (punto = sin leer), indicativo sin SSID, principio del texto y hace cuánto
static void pageMsgs() {
  oled->setFont(F_BODY);
  for (uint8_t i = 0; i < st.msgN && i < 4; ++i) {
    const InMsg& m = st.msgs[i];
    int y = BAR + 2 + i * 12;
    if (m.unread) oled->drawDisc(2, y + 4, 2);
    char call[10], a[8], snip[40];
    strlcpy(call, m.from, sizeof(call));
    char* dash = strchr(call, '-');
    if (dash) *dash = 0;
    text(7, y, call);
    fmtAgo(a, sizeof(a), m.ms);
    textRight(W, y, a);
    int x = 7 + textW(call) + 5;
    fitEllipsis(snip, sizeof(snip), m.text, W - textW(a) - 3 - x);
    text(x, y, snip);
  }
}

// Aviso al llegar: barra con la carta, quién y cuándo; el mensaje entero en hasta 4 líneas
static void drawMsgPopup() {
  const InMsg& m = st.msgs[0];
  oled->drawRFrame(0, 0, W, 64, 4);
  oled->drawRBox(0, 0, W, 15, 4);
  oled->drawBox(0, 8, W, 7);
  oled->setDrawColor(0);
  oled->drawXBM(4, 4, 9, 7, ICON_MSG);
  oled->setFont(F_BODY);
  text(17, 3, m.from);
  char a[12];
  fmtMsgAge(a, sizeof(a), m.ms, false);
  textRight(W - 4, 3, a);
  oled->setDrawColor(1);
  char lines[4][WRAP_MAX];
  uint8_t n = wrapText(m.text, W - 8, lines, 4);
  for (uint8_t i = 0; i < n; ++i) text(4, 17 + i * 11, lines[i]);
}

// Lector: un mensaje entero; puntos abajo = cuál de ellos
static bool inReader = false;
static uint8_t readIdx = 0;

static void drawReader() {
  if (readIdx >= st.msgN) readIdx = 0;
  const InMsg& m = st.msgs[readIdx];
  oled->setFont(F_BODY);
  oled->drawBox(0, 0, W, BAR);
  oled->setDrawColor(0);
  oled->drawXBM(2, 2, 9, 7, ICON_MSG);
  text(14, 1, m.from);
  char a[14];
  fmtMsgAge(a, sizeof(a), m.ms, true);
  textRight(W - 2, 1, a);
  oled->setDrawColor(1);
  char lines[4][WRAP_MAX];
  uint8_t n = wrapText(m.text, W, lines, 4);
  for (uint8_t i = 0; i < n; ++i) text(0, BAR + 2 + i * 10, lines[i]);
  for (uint8_t i = 0; i < st.msgN; ++i) {
    int x = W - (st.msgN - i) * 4;
    if (i == readIdx) oled->drawBox(x, 62, 3, 2);
    else oled->drawPixel(x + 1, 63);
  }
}

static void pageDigi() {
  char b[24];
  oled->setFont(F_HUGE);
  snprintf(b, sizeof(b), "%lu", (unsigned long)st.digi);
  text(0, 13, b);
  int w = textW(b);
  oled->setFont(F_BODY);
  text(w + 4, 14, TR("repetidos", "repeated"));
  snprintf(b, sizeof(b), TR("%lu dupl.", "%lu dupes"), (unsigned long)st.dupes);
  text(w + 4, 25, b);
  text(0, 39, TR("Último repetido:", "Last repeated:"));
  if (st.lastDigi[0]) {
    char a[8];
    fmtAgo(a, sizeof(a), st.lastDigiMs);
    snprintf(b, sizeof(b), TR("%s hace %s", "%s %s ago"), st.lastDigi, a);
  } else {
    snprintf(b, sizeof(b), TR("ninguno aún", "none yet"));
  }
  text(0, 51, b);
}

// Uso del canal en la última hora (como el ChUtil / AirUtilTX de Meshtastic) y gráfica por tramos
static void fmtPct(char* b, size_t n, const char* fmt1, const char* fmt0, float v) {
  snprintf(b, n, v < 10 ? fmt1 : fmt0, v);
}

static void pageChannel() {
  char b[24], t[24];
  float ch = Airtime::channelPct(), tx = Airtime::txPct();
  fmtPct(b, sizeof(b), "%.1f%%", "%.0f%%", ch);
  fmtPct(t, sizeof(t), TR("tu TX %.1f%%", "your TX %.1f%%"), TR("tu TX %.0f%%", "your TX %.0f%%"), tx);
  const char* lbl = TR("uso canal", "channel use");
  oled->setFont(F_BODY);
  int lw = max(textW(lbl), textW(t));
  oled->setFont(F_HUGE);
  if (textW(b) + 5 + lw > W) oled->setFont(F_BIG);
  text(0, 13, b);
  int x = textW(b) + 5;
  oled->setFont(F_BODY);
  text(x, 14, lbl);
  text(x, 25, t);
  // gráfica: un tramo de 72 s cada 2 px, de 0 a 40 %; línea de puntos al 25 % (canal saturado)
  const int y0 = 59, h = 20;
  for (uint8_t i = 0; i < Airtime::SLOTS; ++i) {
    float v = Airtime::slotPct(i);
    if (v < 0) continue;  // aún sin datos (recién encendido)
    int bh = max(1, (int)lroundf(h * min(v, 40.0f) / 40));
    oled->drawVLine(i * 2, y0 - bh + 1, bh);
  }
  for (int px = 0; px < Airtime::SLOTS * 2; px += 4) oled->drawPixel(px + 1, y0 - (h * 25 / 40) + 1);
  textRight(W, 42, "25%");
  textRight(W, 52, "1h");
}
static void pageWx() {
  char b[24], hb[8];
  // Temperatura y humedad, ambas en grande; si no caben, un tamaño menos
  if (Sensors::hasTemp()) {
    snprintf(b, sizeof(b), "%.1f°C", Sensors::tempC());
    hb[0] = 0;
    if (Sensors::hasHum()) snprintf(hb, sizeof(hb), "%.0f%%", Sensors::hum());
    oled->setFont(F_HUGE);
    if (hb[0] && textW(b) + textW(hb) + 16 > W) oled->setFont(F_BIG);
    text(0, 13, b);
    if (hb[0]) {
      textRight(W - 14, 13, hb);
      oled->setFont(F_BODY);
      text(W - 12, 21, TR("HR", "RH"));
    }
  } else {
    oled->setFont(F_HUGE);
    snprintf(b, sizeof(b), "%.0f hPa", Sensors::hPa());
    text(0, 13, b);
  }
  oled->setFont(F_BODY);
  if (Sensors::hasTemp() && Sensors::hasPress()) snprintf(b, sizeof(b), "%.1f hPa", Sensors::hPa());
  else snprintf(b, sizeof(b), "%s", Sensors::name());
  text(0, 39, b);
  float tr = Sensors::pressureTrend3h();
  if (isnan(tr)) snprintf(b, sizeof(b), TR("Tendencia: midiendo", "Trend: measuring"));
  else snprintf(b, sizeof(b), "3h %+.1f %s", tr, tr > 1 ? TR("sube", "rising") : tr < -1 ? TR("baja", "falling") : TR("estable", "steady"));
  text(0, 51, b);
}

// ---------------------------------------------------------------- SOS recibido
static const char* cardinal(float deg) {
  static const char* const N[] = {"N", "NE", "E", "SE", "S", TR("SO", "SW"), TR("O", "W"), TR("NO", "NW")};
  return N[(int)((deg + 22.5f) / 45.0f) % 8];
}

// Distancia y rumbo hasta el SOS: con GPS, desde donde estamos ahora (sirve para ir hacia
// él); si no, los calculados al recibirlo con la posición fija.
static bool sosGeo(float& km, float& brg) {
  const SosHeard& s = st.sosRx;
  if (!s.hasPos) return false;
  if (Gps::hasFix()) {
    km = Aprs::distanceKm(Gps::lat(), Gps::lon(), s.lat, s.lon);
    brg = Aprs::bearingDeg(Gps::lat(), Gps::lon(), s.lat, s.lon);
    return true;
  }
  km = s.distKm;
  brg = s.bearing;
  return km >= 0;
}

// Aviso a pantalla completa, invirtiéndose cada 500 ms, hasta que se pulse el botón:
// todo lo que hace falta para dar el aviso al 112.
static void drawSosRx(uint32_t now) {
  const SosHeard& s = st.sosRx;
  if (oled->eink() || (now / 500) % 2) {  // la e-ink no parpadea: invertida fija
    oled->drawBox(0, 0, W, 64);
    oled->setDrawColor(0);
  }
  oled->setFont(F_POPT);
  textCenter(0, TR("SOS RECIBIDO", "SOS RECEIVED"));
  titleCenter(13, s.call, F_BIG);
  oled->setFont(F_BODY);
  char b[28], d[10];
  float km, brg;
  if (!s.hasPos) {
    textCenter(36, TR("Sin posición", "No position"));
  } else {
    if (sosGeo(km, brg)) {
      fmtDist(d, sizeof(d), km);
      snprintf(b, sizeof(b), "%s %03.0f° %s", d, brg, cardinal(brg));
    } else {
      snprintf(b, sizeof(b), TR("Tu posición: --", "Your position: --"));
    }
    textCenter(31, b);
    snprintf(b, sizeof(b), "%.5f %.5f", s.lat, s.lon);
    textCenter(42, b);
  }
  textCenter(53, TR("Pulsa: visto", "Press: seen"));
  oled->setDrawColor(1);
}

// Ya visto: una página más, con brújula hacia el SOS
static void pageSosRx() {
  const SosHeard& s = st.sosRx;
  char b[28], d[10], a[8];
  fmtAgo(a, sizeof(a), s.ms);
  snprintf(b, sizeof(b), TR("hace %s", "%s ago"), a);
  label(TR("SOS oído", "SOS heard"), b);
  oled->setFont(F_BIG);
  if (textW(s.call) > 104) oled->setFont(F_BODY);
  text(0, 24, s.call);
  oled->setFont(F_BODY);
  if (!s.hasPos) {
    text(0, 41, TR("Sin posición", "No position"));
    return;
  }
  float km, brg;
  if (sosGeo(km, brg)) {
    compass(117, 40, 10, brg);
    fmtDist(d, sizeof(d), km);
    snprintf(b, sizeof(b), "%s %03.0f° %s", d, brg, cardinal(brg));
  } else {
    snprintf(b, sizeof(b), TR("Tu posición: --", "Your position: --"));
  }
  text(0, 41, b);
  snprintf(b, sizeof(b), "%.5f %.5f", s.lat, s.lon);
  text(0, 52, b);
}

// Potencia que de verdad se usa: la configurada, recortada a los límites del chip en la
// banda en uso (y al tope del PA externo del SX1280)
static int8_t effPower() {
  return (int8_t)constrain((int)cfg.radio.power, (int)Radio::minPower(), (int)Radio::maxPower());
}

static void pageSys() {
  char b[26];
  oled->setFont(F_BODY);
  int pct = Battery::percent();
  if (pct >= 0) snprintf(b, sizeof(b), "Bat %.2fV  %d%%", Battery::volts(), pct);
  else snprintf(b, sizeof(b), "Bat --");
  text(0, 13, b);
  bool g24 = cfg.radio.freq > 1000.0f;
  if (Radio::ready() && !Radio::bandOk())
    snprintf(b, sizeof(b), TR("%s sin %s", "%s no %s"), Radio::chipName(), g24 ? TR("2,4G", "2.4G") : "subGHz");
  else
    snprintf(b, sizeof(b), "%s %ddBm%s", Radio::chipName(), (int)effPower(), g24 ? TR(" 2,4G", " 2.4G") : "");
  text(0, 25, b);
  // Con WiFi, esta línea va alternando cada 3 s: Bluetooth, WiFi (IP) e iGate
  uint8_t nLines = 1 + Net::wifiOn() + Net::igateOn();
  uint8_t which = (millis() / 3000) % nLines;
  if (which == 1)
    snprintf(b, sizeof(b), "WiFi %s", Net::wifiUp() ? Net::ip().c_str() : TR("conectando", "connecting"));
  else if (which == 2)
    snprintf(b, sizeof(b), "iGate %s", Net::igateUp() ? "APRS-IS OK" : TR("conectando", "connecting"));
  else
    snprintf(b, sizeof(b), "BT %s", !cfg.ble.enabled ? TR("apagado", "off") : Comms::bleConnected() ? TR("conectado", "connected") : "visible");
  text(0, 37, b);
  uint32_t up = millis() / 60000;
  snprintf(b, sizeof(b), "%lud%02luh%02lum v%s", (unsigned long)(up / 1440),
           (unsigned long)(up / 60 % 24), (unsigned long)(up % 60), CHIRP_FW_VERSION);
  text(0, 49, b);
}

// ---------------------------------------------------------------- menú
enum Item : uint8_t {
  M_BEACON, M_REPLY, M_MODE, M_POWER, M_RATE, M_PATH, M_GPS, M_TIMEOUT, M_MSGPOP, M_BRIGHT, M_FLIP, M_BLE,
  M_REBOOT, M_EXIT, M_COUNT
};
static bool inMenu = false;
static uint8_t menuSel = 0;
static const uint16_t TIMEOUTS[] = {30, 60, 300, 0};
// Escalones del menú; se recortan al mínimo y máximo del chip en la banda en uso
// (p.ej. SX1280 con PA externo: -9, -5, 0, 1).
static const int8_t POWERS[] = {-9, -5, 0, 1, 5, 10, 14, 17, 20, 22};
static const uint16_t RATES[] = {0, 60, 120, 300, 600, 1800};  // 0 = SmartBeaconing
// Los mismos que el menú de la web (menos «Otro…»)
static const char* const PATHS[] = {"WIDE1-1", "WIDE1-1,WIDE2-1", "WIDE1-1,WIDE2-2", ""};
static const char* const PATH_LBL[] = {TR("1 salto", "1 hop"), TR("2 saltos", "2 hops"), TR("3 saltos", "3 hops"), TR("Directo", "Direct")};
static constexpr uint8_t NPATHS = sizeof(PATHS) / sizeof(PATHS[0]);
static const uint8_t BRIGHT[] = {40, 128, 255};

static const char* itemLabel(uint8_t i) {
  static const char* L[] = {TR("Baliza ahora", "Beacon now"), TR("Responder", "Reply"), TR("Modo", "Mode"),     TR("Potencia", "Power"),       TR("Baliza cada", "Beacon every"),
                            TR("Ruta", "Path"),         "GPS",      TR("Pantalla", "Display"),       TR("Avisos msg", "Msg alerts"),
                            TR("Brillo", "Brightness"),
                            TR("Girar pantalla", "Flip display"), "Bluetooth", TR("Reiniciar", "Restart"),   TR("Salir", "Exit")};
  return L[i];
}

static void itemValue(uint8_t i, char* b, size_t n) {
  b[0] = 0;
  switch (i) {
    case M_MODE: snprintf(b, n, "%s", modeLong()); break;
    case M_REPLY: if (st.msgN) snprintf(b, n, "%s", st.msgs[0].from); break;
    case M_POWER: snprintf(b, n, "%ddBm", effPower()); break;
    case M_RATE:
      if (cfg.tracker.smart) snprintf(b, n, "Smart");
      else if (cfg.tracker.interval < 60) snprintf(b, n, "%us", cfg.tracker.interval);
      else snprintf(b, n, "%umin", cfg.tracker.interval / 60);
      break;
    case M_PATH: {
      uint8_t k = 0;
      while (k < NPATHS && strcmp(PATHS[k], cfg.path)) k++;
      if (k < NPATHS) snprintf(b, n, "%s", PATH_LBL[k]);
      else snprintf(b, n, "%.9s", cfg.path);  // uno a mano desde la web
      break;
    }
    case M_GPS: {
      // «Siempre encendido» sólo se elige desde la web; en el equipo se ve como On
      static const char* const G[] = {"Off", "On", TR("Ahorro", "Saver")};
      uint8_t m = cfg.gps.mode;
      if (m > 2 || (m && !Gps::canSwitch())) m = 1;
      snprintf(b, n, "%s", G[m]);
      break;
    }
    case M_TIMEOUT:
      if (!cfg.display.timeout) snprintf(b, n, TR("Siempre", "Always"));
      else if (cfg.display.timeout < 60) snprintf(b, n, "%us", cfg.display.timeout);
      else snprintf(b, n, "%umin", cfg.display.timeout / 60);
      break;
    case M_BRIGHT:
      snprintf(b, n, "%s", cfg.display.contrast <= 40 ? TR("Bajo", "Low") : cfg.display.contrast <= 128 ? TR("Medio", "Medium") : TR("Alto", "High"));
      break;
    case M_BLE: snprintf(b, n, "%s", cfg.ble.enabled ? "On" : "Off"); break;
    case M_MSGPOP: snprintf(b, n, "%s", cfg.msg.popup ? "On" : "Off"); break;
    default: break;
  }
}

static void drawMenu() {
  oled->setFont(F_BODY);
  oled->drawBox(0, 0, W, BAR);
  oled->setDrawColor(0);
  text(2, 1, "MENU");
  char b[12];
  snprintf(b, sizeof(b), "%u/%u", menuSel + 1, M_COUNT);
  textRight(W - 2, 1, b);
  oled->setDrawColor(1);
  uint8_t top = menuSel > 3 ? menuSel - 3 : 0;
  for (uint8_t r = 0; r < 4 && top + r < M_COUNT; ++r) {
    uint8_t i = top + r;
    int y = BAR + 1 + r * ROW;
    bool sel = i == menuSel;
    if (sel) oled->drawBox(0, y, W, ROW);
    oled->setDrawColor(sel ? 0 : 1);
    text(3, y + 2, itemLabel(i));
    itemValue(i, b, sizeof(b));
    if (b[0]) textRight(W - 3, y + 2, b);
    oled->setDrawColor(1);
  }
}

// ---------------------------------------------------------------- respuestas rápidas
// Lista de las respuestas predefinidas (las no vacías) y «Cancelar» al final.
// Corta = siguiente, larga = enviar a replyTo.
static bool inReply = false;
static uint8_t replySel = 0;
static char replyTo[10] = "";

static uint8_t quickList(const char* q[Config::QUICK_N]) {
  uint8_t n = 0;
  for (auto& s : cfg.msg.quick)
    if (s[0]) q[n++] = s;
  return n;
}

static void openReply(const char* to) {
  inMenu = inReader = false;
  if (!ConfigStore::canTransmit()) {
    flash(TR("RESPONDER", "REPLY"), TR("Solo RX: sin transmitir", "RX only: no TX"));
    return;
  }
  strlcpy(replyTo, to, sizeof(replyTo));
  replySel = 0;
  inReply = true;
}

static void drawReply() {
  const char* q[Config::QUICK_N];
  uint8_t n = quickList(q), total = n + 1;
  if (replySel >= total) replySel = 0;
  oled->setFont(F_BODY);
  oled->drawBox(0, 0, W, BAR);
  oled->setDrawColor(0);
  char b[20];
  snprintf(b, sizeof(b), TR("A %s", "To %s"), replyTo);
  text(2, 1, b);
  snprintf(b, sizeof(b), "%u/%u", replySel + 1, total);
  textRight(W - 2, 1, b);
  oled->setDrawColor(1);
  uint8_t top = replySel > 3 ? replySel - 3 : 0;
  for (uint8_t r = 0; r < 4 && top + r < total; ++r) {
    uint8_t i = top + r;
    int y = BAR + 1 + r * ROW;
    bool sel = i == replySel;
    if (sel) oled->drawBox(0, y, W, ROW);
    oled->setDrawColor(sel ? 0 : 1);
    char line[44];
    fitEllipsis(line, sizeof(line), i < n ? q[i] : TR("Cancelar", "Cancel"), W - 6);
    text(3, y + 2, line);
    oled->setDrawColor(1);
  }
}

static void replySelect() {
  const char* q[Config::QUICK_N];
  uint8_t n = quickList(q);
  inReply = false;
  if (replySel >= n) return;  // Cancelar
  bool ok = App::sendMessage(replyTo, q[replySel]);
  flash(ok ? TR("ENVIADO", "SENT") : TR("SIN ENVIAR", "NOT SENT"), ok ? String(replyTo) : TR("Solo RX, batería o radio", "RX only, battery or radio"));
}

static void flashBeacon() {
  bool ok = App::beaconNow();
  flash(TR("BALIZA", "BEACON"), !ok ? TR("Sin posición o TX", "No position or TX")
                                : App::txWaiting() ? TR("Canal ocupado: espera", "Channel busy: waiting")
                                                   : TR("Enviada", "Sent"));
}

static void menuSelect() {
  switch (menuSel) {
    case M_BEACON:
      inMenu = false;
      flashBeacon();
      break;
    case M_REPLY:
      if (st.msgN) openReply(st.msgs[0].from);
      else flash(TR("RESPONDER", "REPLY"), TR("No hay mensajes", "No messages"));
      break;
    case M_MODE:
      App::cycleMode();  // respeta el bloqueo sin indicativo
      break;
    case M_POWER: {
      Admin::trialCancel();  // lo hecho a mano manda sobre lo que esté a prueba por radio
      // siguiente escalón dentro de lo que admite la radio; si no hay escalón antes del
      // máximo, el máximo; desde el máximo vuelve al más bajo
      int8_t lo = Radio::minPower(), hi = Radio::maxPower(), cur = effPower();
      int8_t next = hi;
      if (cur >= hi) {
        next = POWERS[0] < lo ? lo : POWERS[0];
      } else {
        for (int8_t p : POWERS)
          if (p > cur && p <= hi) { next = p; break; }
      }
      cfg.radio.power = next;
      ConfigStore::save();
      App::onConfigChanged(true);
      break;
    }
    case M_RATE: {
      uint8_t i = 0;
      if (!cfg.tracker.smart)
        while (i < 5 && RATES[i] != cfg.tracker.interval) i++;
      uint16_t r = RATES[(i + 1) % 6];
      cfg.tracker.smart = r == 0;
      if (r) cfg.tracker.interval = r;
      ConfigStore::save();
      App::onConfigChanged(false);
      break;
    }
    case M_PATH: {
      uint8_t i = 0;
      while (i < NPATHS && strcmp(PATHS[i], cfg.path)) i++;
      // uno a mano (i == NPATHS) vuelve al primero
      strlcpy(cfg.path, PATHS[i < NPATHS ? (i + 1) % NPATHS : 0], sizeof(cfg.path));
      ConfigStore::save();
      break;
    }
    case M_GPS:
      // Off -> On -> Ahorro -> Off («Siempre», puesto desde la web, cuenta como On).
      // Si la placa no puede cortar el GPS: Off <-> On (y On ya es siempre encendido).
      Admin::trialCancel();
      if (Gps::canSwitch()) cfg.gps.mode = cfg.gps.mode == 0 ? 1 : (cfg.gps.mode == 2 ? 0 : 2);
      else cfg.gps.mode = cfg.gps.mode == 0 ? 1 : 0;
      ConfigStore::save();
      App::onConfigChanged(false);
      break;
    case M_TIMEOUT: {
      uint8_t i = 0;
      while (i < 3 && TIMEOUTS[i] != cfg.display.timeout) i++;
      cfg.display.timeout = TIMEOUTS[(i + 1) % 4];
      ConfigStore::save();
      break;
    }
    case M_MSGPOP:
      cfg.msg.popup = !cfg.msg.popup;
      ConfigStore::save();
      break;
    case M_BRIGHT: {
      uint8_t i = 0;
      while (i < 2 && BRIGHT[i] < cfg.display.contrast) i++;
      cfg.display.contrast = BRIGHT[(i + 1) % 3];
      oled->setContrast(cfg.display.contrast);
      ConfigStore::save();
      break;
    }
    case M_FLIP:
      cfg.display.flip = !cfg.display.flip;
      oled->setFlip(cfg.display.flip);
      ConfigStore::save();
      break;
    case M_BLE:
      cfg.ble.enabled = !cfg.ble.enabled;
      ConfigStore::save();
      flash("BLUETOOTH", TR("Al reiniciar", "On restart"));
      break;
    case M_REBOOT:
      flash(TR("REINICIANDO", "RESTARTING"), "");
      update();
      delay(500);
      Platform::reboot();
      break;
    default:
      inMenu = false;
      break;
  }
}

// ---------------------------------------------------------------- SOS
// Pantalla completa que parpadea (invierte cada 400 ms) durante la cuenta atrás
static int8_t sosLeft = 0;
static uint32_t sosResultUntil = 0;
static bool sosOk = false;

static void drawSos(uint32_t now) {
  bool inv = oled->eink() || (now / 400) % 2;
  if (inv) {
    oled->drawBox(0, 0, W, 64);
    oled->setDrawColor(0);
  }
  oled->setFont(F_HUGE);
  textCenter(2, "SOS");
  char b[24];
  if (sosLeft > 0) {
    snprintf(b, sizeof(b), TR("en %d s", "in %d s"), sosLeft);
    oled->setFont(F_BIG);
    textCenter(26, b);
    oled->setFont(F_BODY);
    textCenter(51, TR("Pulsa para cancelar", "Press to cancel"));
  } else {
    oled->setFont(F_BIG);
    textCenter(28, sosOk ? TR("ENVIADO", "SENT") : TR("FALLO", "FAILED"));
  }
  oled->setDrawColor(1);
}

// y (con setFontPosTop) para que las mayúsculas de la fuente actual queden centradas en cy
static int capTop(int cy) { return cy - oled->getAscent() / 2 - 1; }

// Aviso con marco: barra negra con el título (y un punto por pulsación a la derecha)
// y el texto centrado debajo; si no cabe en una línea se parte en dos.
static void drawPopup(const char* title, const char* line, uint8_t dots) {
  oled->drawRFrame(0, 0, W, 64, 4);
  oled->drawRBox(0, 0, W, 17, 4);
  oled->drawBox(0, 10, W, 7);  // esquinas de abajo de la barra, rectas
  oled->setDrawColor(0);
  if (dots > 6) dots = 6;
  int dotsW = dots ? dots * 7 + 2 : 0;
  for (uint8_t i = 0; i < dots; ++i) oled->drawDisc(W - 8 - i * 7, 8, 2);
  oled->setFont(F_POPT);
  if (textW(title) > W - 10 - dotsW) oled->setFont(F_BODY);
  int tx = dots ? 6 : (W - textW(title)) / 2;
  text(tx, capTop(8), title);
  oled->setDrawColor(1);

  // cuerpo (zona 18..62): Helvetica 12 si cabe; si no Helvetica 10, en una o dos líneas
  oled->setFont(F_TITLE);
  if (textW(line) <= W - 8) {
    textCenter(capTop(40), line);
    return;
  }
  oled->setFont(F_POPT);
  if (textW(line) <= W - 8) {
    textCenter(capTop(40), line);
    return;
  }
  char a[40];
  strlcpy(a, line, sizeof(a));
  char* cut = nullptr;
  for (char* p = a; *p; ++p) {
    if (*p != ' ') continue;
    *p = 0;
    bool fits = textW(a) <= W - 8;
    *p = ' ';
    if (!fits) break;
    cut = p;
  }
  if (!cut) {
    textCenter(35, line);
    return;
  }
  *cut = 0;
  textCenter(capTop(31), a);
  textCenter(capTop(49), cut + 1);
}

// Lo que hará cada número de pulsaciones (se ve mientras aún pulsas)
static void pressPreview(uint8_t n, const char*& title, const char*& line) {
  switch (n) {
    case 2: title = TR("BALIZA", "BEACON"); line = TR("Enviar baliza", "Send beacon"); break;
    case 3: title = "GPS"; line = "On / Off"; break;
    case 4: title = TR("MODO", "MODE"); line = TR("Cambiar de modo", "Change mode"); break;
    default: title = "SOS"; line = TR("Emergencia", "Emergency"); break;  // luego pasa a la cuenta atrás
  }
}

#if defined(CHIRP_EINK) || defined(CHIRP_TFT)
// ---------------------------------------------------------------- reloj (e-ink y color)
// La hora sale del GPS (UTC). Se guarda con el millis() de entonces, así sigue valiendo aunque
// el GPS se apague (modo ahorro). Hora local: cfg.display.tz y el horario de verano europeo.
static uint32_t clkEpoch = 0, clkMs = 0;

static void syncClock() {
  uint32_t e = Gps::utcEpoch();
  if (e) {
    clkEpoch = e;
    clkMs = millis();
  }
}

static int32_t civilDays(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + (int32_t)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}

// Último domingo de marzo/octubre a la 01:00 UTC
static uint32_t euSwitch(int y, unsigned m) {
  int32_t d = civilDays(y, m, 31);
  d -= (d + 4) % 7;  // 1970-01-01 fue jueves: (días + 4) % 7 = 0 es domingo
  return (uint32_t)d * 86400UL + 3600;
}

static uint32_t localEpoch(uint32_t ms) {
  uint32_t t = clkEpoch + (int32_t)(ms - clkMs) / 1000;
  int y = 1970 + t / 31556952UL;  // año aproximado; se corrige
  while (y > 1970 && (uint32_t)civilDays(y, 1, 1) * 86400UL > t) y--;
  while ((uint32_t)civilDays(y + 1, 1, 1) * 86400UL <= t) y++;
  bool summer = cfg.display.dst && t >= euSwitch(y, 3) && t < euSwitch(y, 10);
  return t + cfg.display.tz * 60L + (summer ? 3600 : 0);
}

// «14:32» si hay hora; si no, «hace 3 min»
static void fmtWhen(char* b, size_t n, uint32_t ms) {
  if (clkEpoch) {
    uint32_t t = localEpoch(ms);
    snprintf(b, n, "%02lu:%02lu", (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60));
    return;
  }
  uint32_t m = (millis() - ms) / 60000;
  if (m < 60) snprintf(b, n, TR("hace %lu min", "%lu min ago"), (unsigned long)max(1UL, (unsigned long)m));
  else snprintf(b, n, TR("hace %lu h", "%lu h ago"), (unsigned long)(m / 60));
}

// Dentro de s segundos: «14:47» si hay hora; si no, «en 12 min»
static void fmtNext(char* b, size_t n, int s) {
  if (clkEpoch) {
    fmtWhen(b, n, millis() + s * 1000UL);
    return;
  }
  snprintf(b, n, TR("en %d min", "in %d min"), max(1, (s + 59) / 60));
}

#endif

#if defined(CHIRP_EINK)
// ---------------------------------------------------------------- e-ink
// Páginas principales a tamaño real (inicio, estaciones, mensajes, sistema); el resto, las del
// OLED ampliadas debajo de la barra. Nada cambia cada segundo: así el panel solo se refresca
// cuando pasa algo (sale una baliza, se oye una estación, llega un mensaje, se pulsa).
#define E_R10 u8g2_font_helvR10_tf
#define E_R12 u8g2_font_helvR12_tf
#define E_B10 u8g2_font_helvB10_tf
#define E_B12 u8g2_font_helvB12_tf
#define E_B18 u8g2_font_helvB18_tf
#define E_B24 u8g2_font_helvB24_tf

static int EW() { return oled->width(); }
static int EH() { return oled->height(); }
static bool tall() { return EH() > 150; }  // T-Echo (200x200)
static void eRight(int y, const char* s) { text(EW() - textW(s), y, s); }
static void eCenter(int y, const char* s) { text((EW() - textW(s)) / 2, y, s); }
static void eHLine(int y) { oled->drawHLine(0, y, EW()); }
static void eDotted(int y) {
  for (int x = 0; x < EW(); x += 2) oled->drawPixel(x, y);
}

// Etiqueta a la izquierda y valor en negrita a la derecha (más pequeño si no cabe)
static void eRow(int y, const char* label, const char* value) {
  oled->setFont(E_R10);
  text(0, y + 1, label);
  int room = EW() - textW(label) - 8;
  oled->setFont(E_B12);
  if (textW(value) > room) oled->setFont(E_B10);
  eRight(y, value);
}

static int eBar() {
  const int H = tall() ? 18 : 16;
  oled->setFont(E_B10);
  const char* m = modeShort();
  int mw = textW(m) + 6;
  oled->drawBox(0, 0, mw, H - 2);
  oled->setDrawColor(0);
  text(3, 1, m);
  oled->setDrawColor(1);
  int x = mw + 6, iy = (H - 2 - 8) / 2;
  char b[6];
  if (Gps::powered()) {
    oled->drawXBM(x, iy, 8, 8, ICON_GPS);
    snprintf(b, sizeof(b), "%u", Gps::sats());
    text(x + 10, 1, b);
    x += 10 + textW(b) + 6;
  }
  uint8_t un = unreadMsgs();
  if (un) {
    oled->drawXBM(x, iy, 9, 7, ICON_MSG);
    x += 11;
    if (un > 1) {
      snprintf(b, sizeof(b), "%u", un);
      text(x, 1, b);
      x += textW(b);
    }
    x += 5;
  }
  if (Comms::bleConnected()) {
    oled->drawXBM(x, iy, 8, 8, ICON_BT);
    x += 12;
  }
  auto badge = [&](int w, bool up) {
    if (up) oled->drawBox(x, 0, w, H - 2);
    else oled->drawFrame(x, 0, w, H - 2);
    oled->setDrawColor(up ? 0 : 1);
  };
  if (Net::wifiOn()) {
    badge(12, Net::wifiUp());
    oled->drawXBM(x + 2, (H - 2 - 6) / 2, 7, 6, ICON_WIFI);
    oled->setDrawColor(1);
    x += 15;
  }
  if (Net::igateOn()) {
    badge(9, Net::igateUp());
    oled->drawVLine(x + 4, 3, H - 8);
    oled->drawHLine(x + 3, 3, 3);
    oled->drawHLine(x + 3, H - 6, 3);
    oled->setDrawColor(1);
    x += 12;
  }
  int pct = Battery::percent();
  int bx = EW() - 22;
  oled->drawFrame(bx, 2, 19, 10);
  oled->drawBox(bx + 19, 5, 2, 4);
  if (pct >= 0) {
    oled->drawBox(bx + 2, 4, (15 * pct + 50) / 100, 6);
    snprintf(b, sizeof(b), "%d%%", pct);
    text(bx - 3 - textW(b), 1, b);
  }
  eHLine(H - 1);
  return H;
}

static void eDots(uint8_t n, uint8_t idx) {
  int y = EH() - 4;
  for (uint8_t i = 0; i < n; ++i) {
    int x = EW() - (n - i) * 7;
    if (i == idx) oled->drawBox(x, y, 5, 4);
    else oled->drawFrame(x + 1, y + 1, 3, 3);
  }
}

// Última y siguiente baliza
static void eBeacons(int y, int step) {
  char b[32], t[12];
  if (st.beaconSentMs) fmtWhen(b, sizeof(b), st.beaconSentMs);
  else snprintf(b, sizeof(b), "--");
  eRow(y, TR("Última baliza", "Last beacon"), b);
  int s = App::secondsToBeacon();
  if (!ConfigStore::canTransmit()) snprintf(b, sizeof(b), TR("Solo escucha", "Listen only"));
  else if (st.lowBat) snprintf(b, sizeof(b), TR("Batería baja", "Low battery"));
  else if (s < 0) snprintf(b, sizeof(b), TR("Esperando GPS", "Waiting for GPS"));
  else if (s == 0) snprintf(b, sizeof(b), TR("(ahora)", "(now)"));
  else {
    fmtNext(t, sizeof(t), s);
    // SmartBeaconing: puede salir antes si giras o cambias de velocidad
    bool smart = cfg.mode != OpMode::Digi && cfg.tracker.smart;
    snprintf(b, sizeof(b), smart ? TR("(%s o al girar)", "(%s or on turn)") : "(%s)", t);
  }
  eRow(y + step, tall() ? TR("Siguiente", "Next") : TR("Siguiente baliza", "Next beacon"), b);
}

static void eLastHeard(int y) {
  oled->setFont(E_R10);
  if (!st.heardN) {
    text(0, y, TR("Nada oído aún", "Nothing heard yet"));
    return;
  }
  const Heard& h = st.heard[0];
  char b[48], d[10], w[16];
  fmtDist(d, sizeof(d), h.distKm);
  fmtWhen(w, sizeof(w), h.ms);
  if (tall()) {
    snprintf(b, sizeof(b), TR("Oído: %s  %s", "Heard: %s  %s"), h.call, d);
    text(0, y, b);
    snprintf(b, sizeof(b), clkEpoch ? TR("a las %s", "at %s") : "%s", w);
    text(0, y + 14, b);
  } else {
    snprintf(b, sizeof(b), TR("Oído: %s  %s  %s", "Heard: %s  %s  %s"), h.call, d, w);
    text(0, y, b);
  }
}

static void eHome() {
  char b[28];
  bool move = cfg.mode != OpMode::Digi && Gps::hasFix();
  String callS = ConfigStore::myCall();
  if (!tall()) {
    oled->setFont(E_B18);
    if (textW(callS.c_str()) > 160) oled->setFont(E_B12);
    text(0, 20, callS.c_str());
    oled->setFont(E_R10);
    snprintf(b, sizeof(b), "%.3f MHz  SF%u", cfg.radio.freq, cfg.radio.sf);
    text(0, 42, b);
    if (move) {
      snprintf(b, sizeof(b), "%03.0f° %s", Gps::course(), cardinal(Gps::course()));
      eRight(42, b);
      oled->setFont(E_B12);
      snprintf(b, sizeof(b), "%.0f km/h", Gps::speedKmh());
      eRight(23, b);
    } else {
      eRight(42, modeLong());
    }
    eHLine(57);
    eBeacons(61, 17);
    eHLine(96);
    eLastHeard(101);
    return;
  }
  oled->setFont(E_B18);
  if (textW(callS.c_str()) > EW() - 4) oled->setFont(E_B12);
  eCenter(24, callS.c_str());
  oled->setFont(E_R10);
  snprintf(b, sizeof(b), "%.3f MHz  SF%u", cfg.radio.freq, cfg.radio.sf);
  eCenter(48, b);
  eHLine(64);
  if (move) {
    oled->setFont(E_B24);
    snprintf(b, sizeof(b), "%.0f", Gps::speedKmh());
    text(0, 72, b);
    int w = textW(b);
    oled->setFont(E_R10);
    text(w + 4, 84, "km/h");
    snprintf(b, sizeof(b), "Alt %.0f m  %03.0f° %s", Gps::altM(), Gps::course(), cardinal(Gps::course()));
    text(0, 104, b);
    oled->drawCircle(172, 92, 24);
    float a = Gps::course() * DEG_TO_RAD;
    oled->drawTriangle(172 + 21 * sinf(a), 92 - 21 * cosf(a), 172 + 13 * sinf(a + 2.5f), 92 - 13 * cosf(a + 2.5f),
                       172 + 13 * sinf(a - 2.5f), 92 - 13 * cosf(a - 2.5f));
  } else {
    oled->setFont(E_B12);
    eCenter(78, modeLong());
    oled->setFont(E_R10);
    if (Gps::powered() && cfg.mode != OpMode::Digi) {
      snprintf(b, sizeof(b), TR("Sin posición · %u satélites", "No position · %u satellites"), Gps::sats());
      eCenter(100, b);
    }
  }
  eHLine(122);
  eBeacons(128, 18);
  eHLine(166);
  eLastHeard(172);
}

static void eList(int barH) {
  char b[12];
  oled->setFont(E_B10);
  text(0, barH + 2, TR("Estaciones oídas", "Stations heard"));
  snprintf(b, sizeof(b), "%u", st.heardN);
  eRight(barH + 2, b);
  int top = barH + 16;
  eHLine(top);
  oled->setFont(E_R10);
  if (!st.heardN) {
    eCenter(top + 20, TR("Nada oído aún", "Nothing heard yet"));
    return;
  }
  int step = tall() ? 18 : 13;
  int rows = (EH() - top - 8) / step;
  for (uint8_t i = 0; i < st.heardN && i < rows; ++i) {
    const Heard& h = st.heard[i];
    int y = top + 3 + i * step;
    char d[10], w[16];
    text(0, y, h.call);
    fmtDist(d, sizeof(d), h.distKm);
    text(EW() - (tall() ? 50 : 90) - textW(d), y, d);
    if (!tall() && h.bearing >= 0) text(EW() - 82, y, cardinal(h.bearing));
    fmtWhen(w, sizeof(w), h.ms);
    if (!clkEpoch) {  // sin hora: «3m» en vez de «hace 3 min», que no cabe
      fmtAgo(w, sizeof(w), h.ms);
    }
    eRight(y, w);
    if (tall() && i + 1 < st.heardN && i + 1 < rows) eDotted(y + 15);
  }
}

static void eMsgs(int barH) {
  const InMsg& m = st.msgs[0];
  char b[40], w[16];
  oled->setFont(E_B10);
  snprintf(b, sizeof(b), TR("De %s", "From %s"), m.from);
  text(0, barH + 2, b);
  fmtWhen(w, sizeof(w), m.ms);
  eRight(barH + 2, w);
  eHLine(barH + 16);
  oled->setFont(E_R12);
  uint8_t maxL = tall() ? 7 : 3;
  char lines[7][WRAP_MAX];
  uint8_t n = wrapText(m.text, EW(), lines, maxL);
  for (uint8_t i = 0; i < n; ++i) text(0, barH + 22 + i * 17, lines[i]);
  int fy = EH() - 23;
  eDotted(fy - 4);
  oled->setFont(E_R10);
  snprintf(b, sizeof(b), TR("1 de %u   Larga: leer", "1 of %u   Long: read"), st.msgN);
  text(0, fy, b);
}

static void eSys(int barH) {
  char b[32];
  int step = tall() ? 22 : 15, y = barH + 3;
  auto row = [&](const char* l, const char* v) {
    oled->setFont(E_R10);
    text(0, y, l);
    oled->setFont(E_B10);
    eRight(y, v);
    y += step;
  };
  int pct = Battery::percent();
  if (pct >= 0) snprintf(b, sizeof(b), "%.2f V  %d%%", Battery::volts(), pct);
  else snprintf(b, sizeof(b), "--");
  row(TR("Batería", "Battery"), b);
  snprintf(b, sizeof(b), "%s  %d dBm", Radio::chipName(), (int)effPower());
  row("Radio", b);
  row("Bluetooth", !cfg.ble.enabled ? TR("apagado", "off") : Comms::bleConnected() ? TR("conectado", "connected") : "visible");
  if (Net::wifiOn()) row("WiFi", Net::wifiUp() ? Net::ip().c_str() : TR("conectando", "connecting"));
  if (Net::igateOn()) row("iGate", Net::igateUp() ? TR("conectado", "connected") : TR("conectando", "connecting"));
  uint32_t up = millis() / 60000;
  snprintf(b, sizeof(b), "%lu d %lu h  v%s", (unsigned long)(up / 1440), (unsigned long)(up / 60 % 24), CHIRP_FW_VERSION);
  row(TR("Encendido", "Uptime"), b);
}

static void einkPage(Page pg, uint8_t n) {
  oled->native(true);
  int barH = eBar();
  switch (pg) {
    case P_HOME: eHome(); break;
    case P_LIST: eList(barH); break;
    case P_MSG: eMsgs(barH); break;
    case P_SYS: eSys(barH); break;
    default:
      oled->pageLayout(barH);  // la página del OLED, ampliada debajo de la barra
      switch (pg) {
        case P_SOSRX: pageSosRx(); break;
        case P_MOVE: pageMove(); break;
        case P_LAST: pageLast(); break;
        case P_DIGI: pageDigi(); break;
        case P_WX: pageWx(); break;
        default: pageChannel(); break;
      }
      oled->native(true);
  }
  eDots(n, pageIdx);
}
#endif  // CHIRP_EINK

#if defined(CHIRP_TFT)
// ---------------------------------------------------------------- pantallas a color
// Fondo oscuro y texto blanco; el color dice el estado: modo (TRK verde, DIGI ámbar, RX azul),
// GPS, WiFi e iGate (verde conectado, gris conectando), batería, señal de cada estación (punto
// verde/ámbar/rojo) y la siguiente baliza (verde). Inicio, estaciones, mensajes y sistema tienen
// diseño propio para cada tamaño; el resto son las del OLED ampliadas (gfx_scaled.h).
#define C_R08 u8g2_font_helvR08_tf
#define C_R10 u8g2_font_helvR10_tf
#define C_B10 u8g2_font_helvB10_tf
#define C_B12 u8g2_font_helvB12_tf
#define C_B18 u8g2_font_helvB18_tf
#define C_B24 u8g2_font_helvB24_tf

static int CW() { return oled->width(); }
static int CH() { return oled->height(); }
static bool cSmall() { return CW() <= 160; }  // Wireless Tracker (160x80)
static bool cWide() { return CW() >= 300; }   // T190, T-Deck, Pager
static void col(uint8_t c) { oled->setColor(c); }
static void fill(int x, int y, int w, int h, uint8_t c) {
  col(c);
  oled->drawBox(x, y, w, h);
}
static void ctext(int x, int y, const char* s, uint8_t c) {
  col(c);
  text(x, y, s);
}
static void cright(int xr, int y, const char* s, uint8_t c) { ctext(xr - textW(s), y, s, c); }
static uint8_t rssiCol(float r) { return r > -100 ? C_GREEN : r > -112 ? C_AMBER : C_RED; }
static uint8_t modeCol() {
  if (!ConfigStore::canTransmit()) return C_BLUE;
  if (st.lowBat) return C_RED;
  switch (cfg.mode) {
    case OpMode::Digi: return C_AMBER;
    case OpMode::TrackerDigi: return C_CYAN;
    default: return C_GREEN;
  }
}

static int cBar() {
  const int H = cSmall() ? 13 : cWide() ? 22 : 18;
  fill(0, 0, CW(), H, C_PANEL);
  oled->setFont(cSmall() ? C_R08 : C_B10);
  int ty = max(0, (H - oled->getAscent()) / 2 - 1);
  const char* m = modeShort();
  int mw = textW(m) + 8;
  col(modeCol());
  oled->drawRBox(2, 2, mw, H - 4, 3);
  ctext(6, ty, m, C_BG);
  int x = mw + 8, iy = (H - 8) / 2;
  char b[6];
  if (Gps::powered()) {
    col(Gps::hasFix() ? C_GREEN : C_AMBER);
    oled->drawXBM(x, iy, 8, 8, ICON_GPS);
    snprintf(b, sizeof(b), "%u", Gps::sats());
    ctext(x + 10, ty, b, C_TXT);
    x += 10 + textW(b) + 6;
  }
  uint8_t un = unreadMsgs();
  if (un) {
    col(C_AMBER);
    oled->drawXBM(x, iy + 1, 9, 7, ICON_MSG);
    x += 11;
    if (un > 1) {
      snprintf(b, sizeof(b), "%u", un);
      ctext(x, ty, b, C_AMBER);
      x += textW(b);
    }
    x += 5;
  }
  if (Comms::bleConnected()) {
    col(C_BLUE);
    oled->drawXBM(x, iy, 8, 8, ICON_BT);
    x += 12;
  }
  if (Net::wifiOn()) {
    col(Net::wifiUp() ? C_GREEN : C_DIM);
    oled->drawXBM(x, iy + 1, 7, 6, ICON_WIFI);
    x += 11;
  }
  if (Net::igateOn()) {
    col(Net::igateUp() ? C_GREEN : C_DIM);
    oled->drawRFrame(x, iy - 2, 11, 12, 2);
    oled->drawVLine(x + 5, iy, 8);  // «I» con remates
    oled->drawHLine(x + 4, iy, 3);
    oled->drawHLine(x + 4, iy + 7, 3);
    x += 15;
  }
  int pct = Battery::percent();
  int bx = CW() - 22;
  col(C_DIM);
  oled->drawFrame(bx, iy - 1, 18, 10);
  oled->drawBox(bx + 18, iy + 2, 2, 4);
  if (pct >= 0) {
    fill(bx + 2, iy + 1, (14 * pct + 50) / 100, 6, pct > 40 ? C_GREEN : pct > 15 ? C_AMBER : C_RED);
    snprintf(b, sizeof(b), "%d%%", pct);
    cright(bx - 4, ty, b, C_TXT);
  }
  return H;
}

static void cDots(uint8_t n, uint8_t idx) {
  int y = CH() - 5;
  for (uint8_t i = 0; i < n; ++i) {
    int x = CW() - (n - i) * 8 - 2;
    if (i == idx) fill(x, y, 6, 3, C_TXT);
    else fill(x, y, 3, 3, C_LINE);
  }
}

static void cCompass(int cx, int cy, int r, float deg) {
  col(C_LINE);
  oled->drawCircle(cx, cy, r);
  oled->drawCircle(cx, cy, r - 1);
  col(C_DIM);
  for (int k = 0; k < 4; ++k) {
    float a = k * HALF_PI;
    oled->drawBox(cx + (r - 3) * sinf(a) - 1, cy - (r - 3) * cosf(a) - 1, 2, 2);
  }
  float a = deg * DEG_TO_RAD, tip = r - 4, base = r * 0.5f;
  col(C_CYAN);
  oled->drawTriangle(cx + tip * sinf(a), cy - tip * cosf(a), cx + base * sinf(a + 2.5f), cy - base * cosf(a + 2.5f),
                     cx + base * sinf(a - 2.5f), cy - base * cosf(a - 2.5f));
}

// Hora de la última baliza y de la siguiente (con su color); smart: «o al girar»
static void cBeaconTimes(char* last, size_t nl, char* next, size_t nn, uint8_t& nextCol, bool& smart) {
  if (st.beaconSentMs) fmtWhen(last, nl, st.beaconSentMs);
  else snprintf(last, nl, "--");
  smart = false;
  nextCol = C_GREEN;
  int s = App::secondsToBeacon();
  if (!ConfigStore::canTransmit()) snprintf(next, nn, TR("Solo RX", "RX only")), nextCol = C_BLUE;
  else if (st.lowBat) snprintf(next, nn, TR("Bat. baja", "Low bat.")), nextCol = C_RED;
  else if (s < 0) snprintf(next, nn, TR("Sin GPS", "No GPS")), nextCol = C_AMBER;
  else if (s == 0) snprintf(next, nn, TR("ahora", "now"));
  else {
    fmtNext(next, nn, s);
    smart = cfg.mode != OpMode::Digi && cfg.tracker.smart;
  }
}

// Dos filas: etiqueta a la izquierda (x), hora a la derecha (xr)
static void cBeaconRows(int x, int y, int step, int xr, const uint8_t* lf, const uint8_t* vf, bool longLabel,
                        bool hint = true) {
  char last[16], next[16];
  uint8_t nc;
  bool smart;
  cBeaconTimes(last, sizeof(last), next, sizeof(next), nc, smart);
  oled->setFont(lf);
  ctext(x, y + 1, TR("Última baliza", "Last beacon"), C_DIM);
  ctext(x, y + step + 1, longLabel ? TR("Siguiente baliza", "Next beacon") : TR("Siguiente", "Next"), C_DIM);
  oled->setFont(vf);
  cright(xr, y, last, C_TXT);
  int w = textW(next);
  cright(xr, y + step, next, nc);
  if (smart && hint) {
    oled->setFont(longLabel ? lf : C_R08);
    cright(xr - w - 5, y + step + (longLabel ? 1 : 4), TR("o al girar", "or on turn"), C_DIM);
  }
}

// Última estación oída en una línea, con su punto de señal
static void cLastHeard(int x, int y, const uint8_t* f) {
  oled->setFont(f);
  if (!st.heardN) {
    ctext(x, y, TR("Nada oído aún", "Nothing heard yet"), C_DIM);
    return;
  }
  const Heard& h = st.heard[0];
  char b[64], d[10], w[16];
  fmtDist(d, sizeof(d), h.distKm);
  fmtWhen(w, sizeof(w), h.ms);
  int r = max(2, oled->getAscent() / 3);
  col(rssiCol(h.rssi));
  oled->drawDisc(x + r, y + oled->getAscent() / 2 + 1, r);
  if (h.bearing >= 0 && !cSmall()) snprintf(b, sizeof(b), "%s   %s %s   %s", h.call, d, cardinal(h.bearing), w);
  else snprintf(b, sizeof(b), "%s  %s  %s", h.call, d, w);
  ctext(x + 2 * r + 5, y, b, C_TXT);
}

// Bloque principal de los anchos (T190, T-Deck, columna izquierda del Pager): indicativo,
// frecuencia, velocidad con brújula y las balizas
static void cMainWide(int y0, int w, bool beaconsBelow) {
  char b[40];
  bool move = cfg.mode != OpMode::Digi && Gps::hasFix();
  String callS = ConfigStore::myCall();
  oled->setFont(C_B18);
  ctext(6, y0 + 6, callS.c_str(), C_TXT);
  oled->setFont(C_R10);
  snprintf(b, sizeof(b), "%.3f MHz  SF%u  ·  %s", cfg.radio.freq, cfg.radio.sf, cfg.path[0] ? cfg.path : TR("directo", "direct"));
  ctext(6, y0 + 30, b, C_DIM);
  fill(0, y0 + 48, w, 1, C_LINE);
  int y = y0 + 56;
  if (move) {
    oled->setFont(C_B24);
    snprintf(b, sizeof(b), "%.0f", Gps::speedKmh());
    ctext(6, y, b, C_CYAN);
    int sw = textW(b);
    oled->setFont(C_R10);
    ctext(sw + 12, y + 14, "km/h", C_DIM);
    snprintf(b, sizeof(b), "Alt %.0f m", Gps::altM());
    ctext(6, y + 30, b, C_DIM);
    cCompass(beaconsBelow ? w - 36 : w - 40, y + 22, 26, Gps::course());
  } else {
    oled->setFont(C_B12);
    ctext(6, y + 2, modeLong(), modeCol());
    oled->setFont(C_R10);
    if (Gps::powered() && cfg.mode != OpMode::Digi) {
      snprintf(b, sizeof(b), TR("Sin posición · %u sat.", "No position · %u sat."), Gps::sats());
      ctext(6, y + 24, b, C_AMBER);
    }
  }
  if (beaconsBelow) {
    fill(0, y0 + 116, w, 1, C_LINE);
    cBeaconRows(6, y0 + 124, 20, w - 8, C_R10, C_B12, false);
  } else {
    cBeaconRows(120, y + 2, 20, move ? w - 74 : w - 8, C_R10, C_B12, false, false);
  }
}

// Lista de oídas: punto de señal, indicativo, distancia (y dirección) y hora; filas alternas
static void cHeardRows(int top, int step, int rows, int x0, int x1, const uint8_t* f) {
  oled->setFont(f);
  int a = oled->getAscent();
  bool dir = x1 - x0 >= 230;
  for (uint8_t i = 0; i < st.heardN && i < rows; ++i) {
    const Heard& h = st.heard[i];
    int y = top + i * step;
    if (i % 2) fill(x0, y - 2, x1 - x0, step, C_ROW);
    col(rssiCol(h.rssi));
    oled->drawDisc(x0 + 5, y + a / 2 + 1, a >= 9 ? 3 : 2);
    ctext(x0 + 12, y, h.call, C_TXT);
    char d[10], w[16];
    fmtDist(d, sizeof(d), h.distKm);
    int xd = x0 + (dir ? (x1 - x0) * 62 / 100 : (x1 - x0) * 70 / 100);
    cright(xd, y, d, C_DIM);
    if (dir && h.bearing >= 0) ctext(xd + 8, y, cardinal(h.bearing), C_DIM);
    if (clkEpoch) fmtWhen(w, sizeof(w), h.ms);
    else fmtAgo(w, sizeof(w), h.ms);
    cright(x1 - 4, y, w, C_TXT);
  }
}

static void cFooter(const char* s) {
  fill(0, CH() - 14, CW(), 14, C_PANEL);
  oled->setFont(C_R08);
  ctext(6, CH() - 12, s, C_DIM);
}

static void cHome(int barH) {
  char b[32];
  bool move = cfg.mode != OpMode::Digi && Gps::hasFix();
  String callS = ConfigStore::myCall();
  if (cSmall()) {  // Wireless Tracker
    oled->setFont(C_B12);
    ctext(3, 16, callS.c_str(), C_TXT);
    oled->setFont(C_B10);
    if (move) {
      snprintf(b, sizeof(b), "%.0f km/h", Gps::speedKmh());
      cright(CW() - 3, 17, b, C_CYAN);
    } else {
      cright(CW() - 3, 17, modeLong(), modeCol());
    }
    oled->setFont(C_R08);
    snprintf(b, sizeof(b), "%.3f MHz SF%u", cfg.radio.freq, cfg.radio.sf);
    ctext(3, 33, b, C_DIM);
    if (move) {
      snprintf(b, sizeof(b), "%03.0f° %s", Gps::course(), cardinal(Gps::course()));
      cright(CW() - 3, 33, b, C_DIM);
    }
    fill(0, 45, CW(), 1, C_LINE);
    char last[16], next[16];
    uint8_t nc;
    bool smart;
    cBeaconTimes(last, sizeof(last), next, sizeof(next), nc, smart);
    if (!clkEpoch && st.beaconSentMs) fmtAgo(last, sizeof(last), st.beaconSentMs);  // «hace 3 min» no cabe
    oled->setFont(C_R08);
    ctext(3, 49, TR("Última", "Last"), C_DIM);
    ctext(84, 49, TR("Sig.", "Next"), C_DIM);
    oled->setFont(C_B10);
    ctext(36, 48, last, C_TXT);
    cright(CW() - 3, 48, next, nc);
    fill(0, 64, CW(), 16, C_PANEL);
    cLastHeard(2, 67, C_R08);
    return;
  }
  if (!cWide()) {  // T114 (240x135)
    oled->setFont(C_B18);
    ctext(4, barH + 5, callS.c_str(), C_TXT);
    oled->setFont(C_B12);
    if (move) {
      snprintf(b, sizeof(b), "%.0f km/h", Gps::speedKmh());
      cright(CW() - 4, barH + 8, b, C_CYAN);
    } else {
      cright(CW() - 4, barH + 8, modeLong(), modeCol());
    }
    oled->setFont(C_R10);
    snprintf(b, sizeof(b), "%.3f MHz  SF%u", cfg.radio.freq, cfg.radio.sf);
    ctext(4, barH + 29, b, C_DIM);
    if (move) {
      snprintf(b, sizeof(b), "%03.0f° %s", Gps::course(), cardinal(Gps::course()));
      cright(CW() - 4, barH + 29, b, C_DIM);
    }
    fill(0, barH + 45, CW(), 1, C_LINE);
    cBeaconRows(4, barH + 50, 18, CW() - 4, C_R10, C_B12, true);
    fill(0, CH() - 27, CW(), 27, C_PANEL);
    cLastHeard(4, CH() - 21, C_R10);
    return;
  }
  if (CW() >= 440) {  // Pager: a dos columnas, oídas a la derecha
    cMainWide(barH, 236, true);
    fill(240, barH, 1, CH() - barH - 14, C_LINE);
    oled->setFont(C_B10);
    ctext(250, barH + 6, TR("Estaciones oídas", "Stations heard"), C_TXT);
    snprintf(b, sizeof(b), "%u", st.heardN);
    cright(CW() - 8, barH + 6, b, C_DIM);
    if (!st.heardN) {
      oled->setFont(C_R10);
      ctext(250, barH + 34, TR("Nada oído aún", "Nothing heard yet"), C_DIM);
    }
    cHeardRows(barH + 28, 21, (CH() - barH - 44) / 21, 242, CW(), C_R10);
    cFooter(TR("Rueda: páginas   Intro: menú   M: mensajes   B: baliza", "Wheel: pages   Enter: menu   M: messages   B: beacon"));
    return;
  }
  cMainWide(barH, CW(), false);
  if (CH() >= 200) {  // T-Deck: debajo, las últimas oídas
    fill(0, barH + 110, CW(), 1, C_LINE);
    oled->setFont(C_B10);
    ctext(8, barH + 116, TR("Oídas", "Heard"), C_TXT);
    snprintf(b, sizeof(b), "%u", st.heardN);
    cright(CW() - 8, barH + 116, b, C_DIM);
    cHeardRows(barH + 134, 15, (CH() - 14 - barH - 134) / 15, 0, CW(), C_R10);
    cFooter(TR("Bola: páginas   Intro: menú   M: mensajes   B: baliza", "Ball: pages   Enter: menu   M: messages   B: beacon"));
    return;
  }
  // T190: abajo, la última oída y el tráfico
  fill(0, CH() - 44, CW(), 44, C_PANEL);
  cLastHeard(6, CH() - 39, C_R10);
  oled->setFont(C_R10);
  snprintf(b, sizeof(b), "RX %lu  ·  TX %lu  ·  Digi %lu", (unsigned long)st.rx, (unsigned long)st.tx, (unsigned long)st.digi);
  ctext(20, CH() - 21, b, C_DIM);
}

static void cList(int barH) {
  char b[8];
  bool big = !cSmall();
  int y = barH + (big ? 4 : 2);
  if (big) {
    oled->setFont(cWide() ? C_B12 : C_B10);
    ctext(6, y, TR("Estaciones oídas", "Stations heard"), C_TXT);
    snprintf(b, sizeof(b), "%u", st.heardN);
    cright(CW() - 6, y, b, C_DIM);
    y += cWide() ? 20 : 16;
    fill(0, y - 1, CW(), 1, C_LINE);
    y += 5;
  }
  if (!st.heardN) {
    oled->setFont(big ? C_R10 : C_R08);
    ctext(6, y + 4, TR("Nada oído aún", "Nothing heard yet"), C_DIM);
    return;
  }
  int step = cSmall() ? 12 : cWide() ? (CH() >= 200 ? 20 : 16) : 15;
  int bottom = CH() - (CW() >= 300 && CH() >= 200 ? 14 : 4);
  cHeardRows(y, step, (bottom - y) / step, 0, CW(), cSmall() ? C_R08 : C_R10);
}

static void cMsgs(int barH) {
  const InMsg& m = st.msgs[0];
  char b[40], w[16];
  bool small = cSmall();
  int y = barH + (small ? 1 : 3);
  oled->setFont(small ? C_R08 : C_B10);
  snprintf(b, sizeof(b), TR("De %s", "From %s"), m.from);
  ctext(4, y, b, C_AMBER);
  fmtWhen(w, sizeof(w), m.ms);
  cright(CW() - 4, y, w, C_DIM);
  y += small ? 12 : 17;
  fill(0, y - 2, CW(), 1, C_LINE);
  const uint8_t* f = small ? C_R08 : cWide() ? C_B12 : C_R10;
  oled->setFont(f);
  int lh = oled->getAscent() + (small ? 3 : 6);
  int maxL = (CH() - y - (small ? 2 : 18)) / lh;
  if (maxL > 6) maxL = 6;
  char lines[6][WRAP_MAX];
  uint8_t n = wrapText(m.text, CW() - 8, lines, maxL);
  col(C_TXT);
  for (uint8_t i = 0; i < n; ++i) text(4, y + 2 + i * lh, lines[i]);
  if (!small) {
    oled->setFont(C_R08);
    snprintf(b, sizeof(b), TR("1 de %u   Larga: leer", "1 of %u   Long: read"), st.msgN);
    ctext(4, CH() - 12, b, C_DIM);
  }
}

static void cSys(int barH) {
  char b[32];
  bool small = cSmall();
  int step = small ? 11 : cWide() ? (CH() >= 200 ? 24 : 20) : 16, y = barH + (small ? 1 : 4);
  auto row = [&](const char* l, const char* v, uint8_t c) {
    if (y + step > CH() + 2) return;
    oled->setFont(small ? C_R08 : C_R10);
    ctext(4, y + 1, l, C_DIM);
    oled->setFont(small ? C_R08 : C_B10);
    cright(CW() - 4, y, v, c);
    y += step;
  };
  int pct = Battery::percent();
  if (pct >= 0) snprintf(b, sizeof(b), "%.2f V  %d%%", Battery::volts(), pct);
  else snprintf(b, sizeof(b), "--");
  row(TR("Batería", "Battery"), b, pct < 0 ? C_DIM : pct > 40 ? C_GREEN : pct > 15 ? C_AMBER : C_RED);
  snprintf(b, sizeof(b), "%s  %d dBm", Radio::chipName(), (int)effPower());
  row("Radio", b, C_TXT);
  if (!cfg.ble.enabled) row("Bluetooth", TR("apagado", "off"), C_DIM);
  else if (Comms::bleConnected()) row("Bluetooth", TR("conectado", "connected"), C_GREEN);
  else row("Bluetooth", "visible", C_BLUE);
  if (Net::wifiOn()) row("WiFi", Net::wifiUp() ? Net::ip().c_str() : TR("conectando", "connecting"), Net::wifiUp() ? C_GREEN : C_AMBER);
  if (Net::igateOn()) row("iGate", Net::igateUp() ? TR("conectado", "connected") : TR("conectando", "connecting"), Net::igateUp() ? C_GREEN : C_AMBER);
  uint32_t up = millis() / 60000;
  snprintf(b, sizeof(b), "%lu d %lu h  v%s", (unsigned long)(up / 1440), (unsigned long)(up / 60 % 24), CHIRP_FW_VERSION);
  row(TR("Encendido", "Uptime"), b, C_TXT);
}

#if defined(CHIRP_KEYBOARD)
// ---------------------------------------------------------------- conversación (con teclado)
// La página de mensajes es una conversación con una estación: recibidos a la izquierda, los
// tuyos a la derecha en verde con su estado, y abajo el cuadro para escribir. Al escribir en
// esta página empieza un mensaje a esa estación; Intro lo envía. Borrar con el cuadro vacío
// pasa a «Para:» para elegir otra (o la bola/rueda recorre las conocidas).
static bool composing = false, askTo = false;
static char draft[68] = "", toBuf[10] = "", chatPeer[10] = "";

// Estaciones con las que hay mensajes, de la más reciente a la más antigua
static uint8_t peers(char out[][10], uint8_t max) {
  uint8_t n = 0;
  uint8_t i = 0, j = 0;
  while (n < max && (i < st.msgN || j < st.sentN)) {
    const char* c;
    if (j >= st.sentN || (i < st.msgN && (int32_t)(st.msgs[i].ms - st.sent[j].ms) >= 0)) c = st.msgs[i++].from;
    else c = st.sent[j++].to;
    bool dup = false;
    for (uint8_t k = 0; k < n; ++k) dup |= !strcasecmp(out[k], c);
    if (!dup) strlcpy(out[n++], c, 10);
  }
  return n;
}

static const char* currentPeer() {
  if (!chatPeer[0]) {
    char p[1][10];
    if (peers(p, 1)) strlcpy(chatPeer, p[0], sizeof(chatPeer));
  }
  return chatPeer;
}

struct ChatItem {
  bool mine;
  const char* text;
  uint32_t ms;
  uint8_t state;
};

// Burbujas de abajo arriba en la zona (x0..x1, top..bottom)
static void cBubbles(int x0, int x1, int top, int bottom, const char* peer) {
  ChatItem it[8];
  uint8_t n = 0;
  for (uint8_t i = 0; i < st.msgN && n < 8; ++i)
    if (!strcasecmp(st.msgs[i].from, peer)) it[n++] = {false, st.msgs[i].text, st.msgs[i].ms, 0};
  for (uint8_t i = 0; i < st.sentN && n < 8; ++i)
    if (!strcasecmp(st.sent[i].to, peer)) it[n++] = {true, st.sent[i].text, st.sent[i].ms, st.sent[i].state};
  for (uint8_t a = 1; a < n; ++a)  // de la más nueva a la más vieja
    for (uint8_t b = a; b > 0 && (int32_t)(it[b].ms - it[b - 1].ms) > 0; --b) {
      ChatItem t = it[b];
      it[b] = it[b - 1];
      it[b - 1] = t;
    }
  const int pad = 5, maxW = (x1 - x0) * 78 / 100;
  int y = bottom;
  for (uint8_t i = 0; i < n; ++i) {
    oled->setFont(C_R10);
    int lh = oled->getAscent() + 5;
    char lines[3][WRAP_MAX];
    uint8_t nl = wrapText(it[i].text, maxW - 2 * pad, lines, 3);
    int w = 0;
    for (uint8_t l = 0; l < nl; ++l) w = max(w, textW(lines[l]));
    w += 2 * pad;
    int h = nl * lh + 2 * pad - 4, meta = 12;
    y -= h + meta + 4;
    if (y < top) break;
    int x = it[i].mine ? x1 - w - 4 : x0 + 4;
    col(it[i].mine ? C_MINE : C_PANEL);
    oled->drawRBox(x, y, w, h, 5);
    col(C_TXT);
    for (uint8_t l = 0; l < nl; ++l) text(x + pad, y + pad - 2 + l * lh, lines[l]);
    char m[24], t[12];
    fmtWhen(t, sizeof(t), it[i].ms);
    oled->setFont(C_R08);
    if (!it[i].mine) {
      ctext(x0 + 6, y + h + 2, t, C_DIM);
      continue;
    }
    static const char* const ST_ES[] = {"enviando", "recibido", "rechazado", "sin acuse"};
    static const char* const ST_EN[] = {"sending", "received", "rejected", "no ack"};
    snprintf(m, sizeof(m), "%s  %s", t, TR(ST_ES, ST_EN)[it[i].state & 3]);
    uint8_t c = it[i].state == OUT_ACKED ? C_GREEN : it[i].state == OUT_SENDING ? C_DIM : C_RED;
    cright(x1 - 6, y + h + 2, m, c);
  }
  if (!n) {
    oled->setFont(C_R10);
    const char* s = peer[0] ? TR("Aún no hay mensajes con esta estación", "No messages with this station yet")
                            : TR("Escribe para mandar un mensaje", "Type to send a message");
    ctext(x0 + ((x1 - x0) - textW(s)) / 2, (top + bottom) / 2 - 6, s, C_DIM);
  }
}

static void cInput(int x0, int x1, int y, const char* peer) {
  col(composing ? C_GREEN : C_LINE);
  oled->drawRFrame(x0 + 4, y, x1 - x0 - 8, 26, 6);
  oled->drawRFrame(x0 + 5, y + 1, x1 - x0 - 10, 24, 5);
  oled->setFont(C_R10);
  char b[90];
  if (composing && askTo) {
    snprintf(b, sizeof(b), TR("Para: %s", "To: %s"), toBuf);
  } else if (composing) {
    strlcpy(b, draft, sizeof(b));
  } else {
    if (peer[0]) snprintf(b, sizeof(b), TR("Escribe a %s…", "Message %s…"), peer);
    else snprintf(b, sizeof(b), TR("Escribe para empezar", "Type to start"));
    ctext(x0 + 12, y + 6, b, C_DIM);
    return;
  }
  // si no cabe, se ve el final
  const char* s = b;
  int room = x1 - x0 - 70;
  while (*s && textW(s) > room) ++s;
  int x = x0 + 12;
  ctext(x, y + 6, s, C_TXT);
  fill(x + textW(s) + 2, y + 5, 2, 15, C_GREEN);  // cursor
  if (!askTo) {
    oled->setFont(C_R08);
    snprintf(b, sizeof(b), "%u/67", (unsigned)strlen(draft));
    cright(x1 - 12, y + 9, b, C_DIM);
  }
}

static void cChat(int barH) {
  const char* peer = currentPeer();
  char b[48];
  for (uint8_t i = 0; i < st.msgN; ++i)  // a la vista: leídos
    if (!strcasecmp(st.msgs[i].from, peer)) st.msgs[i].unread = false;
  if (CW() >= 440) {  // Pager: conversaciones a la izquierda
    char p[4][10];
    uint8_t n = peers(p, 4);
    fill(0, barH, 150, CH() - barH - 14, C_ROW);
    for (uint8_t i = 0; i < n; ++i) {
      int y = barH + 6 + i * 34;
      bool sel = !strcasecmp(p[i], peer);
      if (sel) fill(0, y - 4, 150, 34, C_MINE);
      oled->setFont(C_B10);
      ctext(8, y, p[i], C_TXT);
      const char* last = "";
      for (uint8_t k = 0; k < st.msgN && !last[0]; ++k)
        if (!strcasecmp(st.msgs[k].from, p[i])) last = st.msgs[k].text;
      for (uint8_t k = 0; k < st.sentN && !last[0]; ++k)
        if (!strcasecmp(st.sent[k].to, p[i])) last = st.sent[k].text;
      oled->setFont(C_R08);
      fitEllipsis(b, sizeof(b), last, 138);
      ctext(8, y + 15, b, C_DIM);
    }
    fill(150, barH, 1, CH() - barH - 14, C_LINE);
    cBubbles(151, CW(), barH + 4, CH() - 50, peer);
    cInput(151, CW(), CH() - 46, peer);
    cFooter(composing ? TR("Intro: enviar   Borrar (vacío): cambiar estación   Espacio mantenido: números",
                           "Enter: send   Backspace (empty): change station   Hold space: numbers")
                      : TR("Escribe para responder   Rueda: páginas   Intro: nuevo", "Type to reply   Wheel: pages   Enter: new"));
    return;
  }
  // T-Deck: la estación arriba
  fill(0, barH, CW(), 22, C_PANEL);
  oled->setFont(C_B12);
  ctext(8, barH + 4, peer[0] ? peer : TR("Mensajes", "Messages"), C_TXT);
  for (uint8_t i = 0; i < st.heardN; ++i)
    if (!strcasecmp(st.heard[i].call, peer)) {
      char d[10];
      fmtDist(d, sizeof(d), st.heard[i].distKm);
      snprintf(b, sizeof(b), "%s · %.0f dBm", d, st.heard[i].rssi);
      oled->setFont(C_R08);
      cright(CW() - 8, barH + 7, b, C_DIM);
      break;
    }
  cBubbles(0, CW(), barH + 26, CH() - 48, peer);
  cInput(0, CW(), CH() - 44, peer);
  cFooter(composing ? TR("Intro: enviar   Borrar (vacío): cambiar estación", "Enter: send   Backspace (empty): change station")
                    : TR("Escribe para responder   Bola ←→: conversación", "Type to reply   Ball left/right: conversation"));
}
#endif  // CHIRP_KEYBOARD

static void colorPage(Page pg, uint8_t n) {
  oled->native(true);
  int barH = cBar();
  col(C_TXT);
  switch (pg) {
    case P_HOME: cHome(barH); break;
    case P_LIST: cList(barH); break;
#if defined(CHIRP_KEYBOARD)
    case P_MSG: cChat(barH); break;
#else
    case P_MSG: cMsgs(barH); break;
#endif
    case P_SYS: cSys(barH); break;
    default:
      oled->pageLayout(barH);  // la página del OLED, ampliada debajo de la barra
      switch (pg) {
        case P_SOSRX: col(C_RED); pageSosRx(); break;
        case P_MOVE: pageMove(); break;
        case P_LAST: pageLast(); break;
        case P_DIGI: pageDigi(); break;
        case P_WX: pageWx(); break;
        default: pageChannel(); break;
      }
      oled->native(true);
  }
  // los indicadores de página no se tapan con el pie de las de teclado
  bool footer = cWide() && CH() >= 200 && (pg == P_HOME || pg == P_MSG);
  if (!footer && !(CW() >= 440 && pg == P_HOME)) cDots(n, pageIdx);
}
#endif  // CHIRP_TFT

// ---------------------------------------------------------------- API
static bool dirty = true;  // redibujar ya (tras una pulsación), sin esperar al segundo
static uint32_t lastDraw = 0;

static bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void begin() {
  if (cfg.display.type == 3) return;
#if defined(RESET_OLED)
  // Heltec V3/V4 y otras: el OLED no responde en I2C hasta soltarle el reset
  pinMode(RESET_OLED, OUTPUT);
  digitalWrite(RESET_OLED, LOW);
  delay(20);
  digitalWrite(RESET_OLED, HIGH);
  delay(20);
#endif
  oled = einkBegin(cfg.display.flip);  // placas con e-ink
  if (!oled) oled = tftBegin(cfg.display.flip);  // placas con pantalla a color
  if (oled && oled->color()) oled->setContrast(cfg.display.contrast);
  if (!oled) {
    uint8_t addr = probe(0x3C) ? 0x3C : (probe(0x3D) ? 0x3D : 0);
    if (!addr) return;
    const u8g2_cb_t* rot = cfg.display.flip ? U8G2_R2 : U8G2_R0;
    U8G2* u;
    if (cfg.display.type == 2) u = new U8G2_SH1106_128X64_NONAME_F_HW_I2C(rot);
    else u = new U8G2_SSD1306_128X64_NONAME_F_HW_I2C(rot);
    u->setI2CAddress(addr << 1);
    u->begin();
    u->setContrast(cfg.display.contrast);
    u->setFontPosTop();
    u->enableUTF8Print();
    oled = new OledGfx(u);
  }
  lastActivity = millis();
  flash("Chirptenna", "LoRa APRS  v" CHIRP_FW_VERSION, 2000);  // CHIRP_NAME_LONG en dos líneas
}

bool present() { return oled != nullptr; }
bool eink() { return oled && oled->eink(); }
// en el menú y en el lector la pulsación corta no espera a la multipulsación
bool menuOpen() { return (inMenu || inReader || inReply) && !asleep; }

static bool msgPopup = false;
static uint32_t msgPopupUntil = 0;
static const uint32_t MSG_POPUP_MS = 60000;  // sin pulsar, se quita solo (y sigue sin leer)

void onMessage() {
  if (!oled) return;
  if (cfg.msg.popup) {
    msgPopup = true;
    msgPopupUntil = millis() + MSG_POPUP_MS;
    wake();
  }
  dirty = true;
}

bool msgPopupDismiss() {
  if (!msgPopup) return false;
  msgPopup = false;
  if (st.msgN) st.msgs[0].unread = false;
  wake();
  return true;
}

static Page currentPage() {
  Page p[MAX_PAGES];
  uint8_t n = pages(p);
  if (pageIdx >= n) pageIdx = 0;
  return p[pageIdx];
}

void wake() {
  lastActivity = millis();
  dirty = true;
  if (oled && asleep) {
    oled->setPowerSave(0);
    asleep = false;
  }
}

void flash(const String& title, const String& line, uint16_t ms) {
  flashTitle = title;
  flashLine = line;
  flashUntil = (millis() + ms) | 1;
  flashDots = pressDots;  // si viene de una multipulsación, conserva los puntos
  pressDots = 0;
  wake();
}

void pressCount(uint8_t n) {
  pressDots = n >= 2 ? n : 0;  // una sola pulsación no abre aviso (cambia de página)
  if (pressDots) wake();
  else dirty = true;
}

static int8_t holdLeft = -1;

void powerHold(int8_t s) {
  if (s == holdLeft) return;
  holdLeft = s;
  if (s >= 0) wake();
  else dirty = true;
}

void off(const char* line, const char* title) {
  if (!oled) return;
  wake();
  oled->clearBuffer();
  oled->native(false);
  drawPopup(title ? title : TR("APAGADO", "OFF"), line, 0);
  oled->sendBuffer();
  if (!oled->eink()) delay(1500);  // que se lea; la e-ink se queda con la imagen
  oled->setPowerSave(1);
}

void sosCountdown(int8_t secondsLeft) {
  if (secondsLeft != sosLeft) dirty = true;
  sosLeft = secondsLeft;
  if (secondsLeft > 0) wake();
}

void sosResult(bool ok) {
  sosLeft = 0;
  sosOk = ok;
  sosResultUntil = (millis() + 5000) | 1;
  wake();
}

void sosRxAlert() {
  inMenu = inReply = false;
  wake();
}

void sosRxAck() {
  pageIdx = 0;  // su página es la primera
  wake();
}

void onRx(const String& call, float distKm) {
  char d[10];
  fmtDist(d, sizeof(d), distKm);
  rxText = "RX " + call + (distKm >= 0 ? String(" ") + d : String(""));
  rxUntil = (millis() + 2000) | 1;  // no despierta la pantalla: un digi recibe mucho
  if (!oled || !oled->eink()) dirty = true;  // e-ink: sale en la lista, sin prisa
}

// Si la pantalla estaba apagada, cualquier pulsación sólo la enciende
static bool consumeWake() {
  if (!oled) return false;
  bool was = asleep;
  wake();
  return was;
}

void onShortPress() {
  if (consumeWake()) return;
  if (inMenu) {
    do menuSel = (menuSel + 1) % M_COUNT;
    while (oled->eink() && menuSel == M_BRIGHT);  // la e-ink no tiene brillo
    return;
  }
  if (inReply) {
    const char* q[Config::QUICK_N];
    replySel = (replySel + 1) % (quickList(q) + 1);  // tras «Cancelar», el primero
    return;
  }
  if (inReader) {
    if (st.msgN) {
      readIdx = (readIdx + 1) % st.msgN;
      st.msgs[readIdx].unread = false;
    }
    return;
  }
  Page p[MAX_PAGES];
  pageIdx = (pageIdx + 1) % pages(p);
}

void onDoublePress() {
  if (consumeWake() || inMenu) return;
  flashBeacon();
}

void onLongPress() {
  if (!oled) {  // sin pantalla: la pulsación larga cambia de modo
    App::cycleMode();
    return;
  }
  if (consumeWake()) return;
  if (inReply) {  // larga en las respuestas: enviar la elegida (o cancelar)
    replySelect();
    return;
  }
  if (inReader) {  // larga en el lector: responder a ese mensaje
    if (st.msgN) openReply(st.msgs[readIdx].from);
    return;
  }
  if (!inMenu && st.msgN && currentPage() == P_MSG) {  // larga en Mensajes: el lector
    inReader = true;
    readIdx = 0;
    st.msgs[0].unread = false;
    return;
  }
  if (!inMenu) {
    inMenu = true;
    menuSel = 0;
  } else {
    menuSelect();
  }
}

// ---------------------------------------------------------------- teclado (T-Deck, Pager)
#if defined(CHIRP_KEYBOARD)
static void gotoPage(Page want) {
  Page p[MAX_PAGES];
  uint8_t n = pages(p);
  for (uint8_t i = 0; i < n; ++i)
    if (p[i] == want) pageIdx = i;
}
#endif

void onKey(char c) {
#if defined(CHIRP_KEYBOARD)
  if (!oled) return;
  bool was = asleep;
  wake();
  if (was) return;  // con la pantalla apagada, la primera tecla solo la enciende
  if (msgPopup) {  // aviso de mensaje: a su conversación
    msgPopupDismiss();
    if (st.msgN) strlcpy(chatPeer, st.msgs[0].from, sizeof(chatPeer));
    gotoPage(P_MSG);
    return;
  }
  if (inMenu || inReply || inReader) {
    if (c == '\n') onLongPress();  // Intro = elegir (la pulsación larga del botón)
    else if (c == '\b') inMenu = inReply = inReader = false;
    return;
  }
  bool printable = (uint8_t)c >= 32 && (uint8_t)c < 127;
  if (composing && currentPage() != P_MSG) composing = false;  // se cambió de página con el botón
  if (composing) {
    if (askTo) {
      size_t L = strlen(toBuf);
      if (c == '\b') {
        if (L) toBuf[L - 1] = 0;
        else composing = false;
      } else if (c == '\n') {
        if (L) {
          strlcpy(chatPeer, toBuf, sizeof(chatPeer));
          askTo = false;
        }
      } else if (printable && c != ' ' && L < sizeof(toBuf) - 1) {
        toBuf[L] = toupper(c);
        toBuf[L + 1] = 0;
      }
      return;
    }
    size_t L = strlen(draft);
    if (c == '\b') {
      if (L) draft[L - 1] = 0;
      else {  // borrar con el cuadro vacío: elegir otra estación
        askTo = true;
        strlcpy(toBuf, chatPeer, sizeof(toBuf));
      }
    } else if (c == '\n') {
      if (!L) return;
      if (App::sendMessage(chatPeer, draft)) {
        draft[0] = 0;
        composing = false;
      } else {
        flash(TR("MENSAJE", "MESSAGE"), TR("No enviado: sin TX o batería baja", "Not sent: no TX or low battery"));
      }
    } else if (printable && L < sizeof(draft) - 1) {
      draft[L] = c;
      draft[L + 1] = 0;
    }
    return;
  }
  if (currentPage() == P_MSG) {  // en la conversación, escribir empieza un mensaje
    composing = true;
    draft[0] = toBuf[0] = 0;
    askTo = !currentPeer()[0];
    if (c != '\n' && c != '\b') onKey(c);  // la primera letra ya cuenta
    return;
  }
  switch (c) {
    case 'b':
    case 'B': onDoublePress(); break;  // baliza
    case 'm':
    case 'M': gotoPage(P_MSG); break;
    case '\n':
      inMenu = true;
      menuSel = 0;
      break;
  }
#else
  (void)c;
#endif
}

void onNav(int8_t dx, int8_t dy) {
  if (!oled) return;
  bool was = asleep;
  wake();
  if (was) return;
  int d = dy ? dy : dx;
  if (inMenu) {
    do menuSel = (uint8_t)(((int)menuSel + M_COUNT + d) % M_COUNT);
    while (oled->eink() && menuSel == M_BRIGHT);
    return;
  }
  if (inReply) {
    const char* q[Config::QUICK_N];
    int k = quickList(q) + 1;
    replySel = (uint8_t)(((int)replySel + k + d) % k);
    return;
  }
  if (inReader) {
    if (st.msgN) {
      readIdx = (uint8_t)(((int)readIdx + st.msgN + d) % st.msgN);
      st.msgs[readIdx].unread = false;
    }
    return;
  }
#if defined(CHIRP_KEYBOARD)
  char p[4][10];
  uint8_t np = peers(p, 4);
  bool onChat = currentPage() == P_MSG;
  if (np && ((composing && askTo) || (onChat && dx && !dy))) {  // recorrer las estaciones conocidas
    const char* cur = (composing && askTo) ? toBuf : chatPeer;
    int i = 0;
    while (i < np && strcasecmp(p[i], cur)) ++i;
    i = i >= np ? 0 : (i + np + d) % np;
    strlcpy((composing && askTo) ? toBuf : chatPeer, p[i], 10);
    return;
  }
  composing = false;  // al cambiar de página se deja el borrador (sigue ahí al volver)
#endif
  Page pp[MAX_PAGES];
  int n = pages(pp);
  pageIdx = (uint8_t)(((int)pageIdx + n + d) % n);
}

// ¿Sigue vigente? Al pasar se pone a 0: así no revive cuando millis() da la vuelta (49 días)
static bool still(uint32_t& until, uint32_t now) {
  if (until && (int32_t)(until - now) <= 0) until = 0;
  return until != 0;
}

void update() {
  if (!oled) return;
  uint32_t now = millis();
  const bool sosSaid = still(sosResultUntil, now), flashing = still(flashUntil, now), rxShown = still(rxUntil, now);
  bool sos = sosLeft > 0 || sosSaid || st.sosRx.alert;
  if (!dirty && now - lastDraw < (sos ? 200u : 1000u)) return;
  bool urgent = dirty;  // tras pulsar o un aviso: la e-ink refresca ya
  dirty = false;
  lastDraw = now;

  if ((inMenu || inReader || inReply) && now - lastActivity > 20000) inMenu = inReader = inReply = false;  // se cierran solos
  if (msgPopup && (int32_t)(now - msgPopupUntil) >= 0) msgPopup = false;
  // La e-ink no se apaga: conserva la imagen sin gastar y solo refresca si algo cambia
  if (!oled->eink() && !sos && !msgPopup && cfg.display.timeout && !asleep && now - lastActivity > cfg.display.timeout * 1000UL) {
    oled->setPowerSave(1);
    asleep = true;
    inMenu = inReader = inReply = false;
  }
  if (asleep) return;

#if defined(CHIRP_EINK) || defined(CHIRP_TFT)
  syncClock();
#endif
  oled->clearBuffer();
  oled->native(false);  // e-ink: avisos y menús con la disposición del OLED, ampliada
  if (oled->color() && (sosLeft > 0 || sosSaid || st.sosRx.alert)) oled->setColor(C_RED);
  if (sosLeft > 0 || sosSaid) {
    drawSos(now);
  } else if (st.sosRx.alert) {
    drawSosRx(now);
  } else if (holdLeft >= 0) {
    char l[32];
    if (holdLeft) snprintf(l, sizeof(l), TR("Mantén pulsado %d s", "Keep holding %d s"), holdLeft);
    else strlcpy(l, TR("Suelta para apagar", "Release to power off"), sizeof(l));
    drawPopup(TR("APAGAR", "POWER OFF"), l, 0);
  } else if (pressDots && !inMenu) {
    const char *t, *l;
    pressPreview(pressDots, t, l);
    drawPopup(t, l, pressDots);
  } else if (flashing) {
    drawPopup(flashTitle.c_str(), flashLine.c_str(), flashDots);
  } else if (msgPopup && st.msgN) {
    drawMsgPopup();
  } else if (inReply) {
    drawReply();
  } else if (inMenu) {
    drawMenu();
  } else if (inReader && st.msgN) {
    drawReader();
  } else {
    Page p[MAX_PAGES];
    uint8_t n = pages(p);
    if (pageIdx >= n) pageIdx = 0;
#if defined(CHIRP_EINK)
    if (oled->eink()) {
      einkPage(p[pageIdx], n);
      if (urgent) oled->urgent();
      oled->sendBuffer();
      return;
    }
#endif
#if defined(CHIRP_TFT)
    if (oled->color()) {
      colorPage(p[pageIdx], n);
      oled->sendBuffer();
      return;
    }
#endif
    statusBar();
    switch (p[pageIdx]) {
      case P_SOSRX: pageSosRx(); break;
      case P_HOME: pageHome(); break;
      case P_MOVE: pageMove(); break;
      case P_LAST: pageLast(); break;
      case P_LIST: pageList(); break;
      case P_MSG: pageMsgs(); break;
      case P_DIGI: pageDigi(); break;
      case P_WX: pageWx(); break;
      case P_CHAN: pageChannel(); break;
      default: pageSys(); break;
    }
    // indicador de página: puntos en la esquina inferior derecha
    for (uint8_t i = 0; i < n; ++i) {
      int x = W - (n - i) * 4;
      if (i == pageIdx) oled->drawBox(x, 62, 3, 2);
      else oled->drawPixel(x + 1, 63);
    }
    if (rxShown) {
      oled->setFont(F_BODY);
      // tapa entera la última línea de la página (las hay en y=47..52), no a medias
      oled->drawBox(0, 47, W, 17);
      oled->setDrawColor(0);
      text(2, 51, rxText.c_str());
      oled->setDrawColor(1);
    }
  }
  if (urgent) oled->urgent();
  oled->sendBuffer();
}

}  // namespace Display

