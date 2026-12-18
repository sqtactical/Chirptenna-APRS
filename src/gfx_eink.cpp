// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Pantallas e-ink: Heltec Wireless Paper (2,13", 250x122) y LilyGO T-Echo (1,54", 200x200).
//
// Se dibuja con el propio U8g2 en memoria (mismas fuentes y figuras que el OLED) y al enviar se
// vuelca al panel con GxEPD2. Una e-ink no se refresca por tiempo: sendBuffer() solo refresca
// si la imagen ha cambiado, y como mucho cada pocos segundos salvo tras pulsar (urgent()).
// Refresco parcial (rápido, sin parpadeo) y uno completo cada EINK_FULL_EVERY, que limpia los
// restos de imágenes anteriores.
//
// display.cpp dibuja a tamaño real las páginas principales (native) y, para el resto, la
// disposición del OLED de 128x64 ampliada: coordenadas multiplicadas y fuentes más grandes.
#include "gfx.h"
#if defined(CHIRP_EINK)
#include <GxEPD2_BW.h>
#include <SPI.h>
#include "board.h"

#if defined(HELTEC_WIRELESS_PAPER)
#include <epd/GxEPD2_213_E0213A367.h>
#include <epd/GxEPD2_213_FC1.h>
#define EINK_W 250
#define EINK_H 122
#define EINK_FULL_EVERY 10
#elif defined(TTGO_T_ECHO)
#include <epd/GxEPD2_154_D67.h>
#define EINK_W 200
#define EINK_H 200
#define EINK_FULL_EVERY 20
#else
#error "Placa e-ink sin configurar en gfx_eink.cpp"
#endif

static const uint32_t MIN_GAP_MS = 5000;  // entre refrescos que no vienen de pulsar

// ---------------------------------------------------------------- U8g2 en memoria
static const uint8_t TW = (EINK_W + 7) / 8, TH = (EINK_H + 7) / 8;
static uint8_t fb[TW * 8 * TH];    // imagen que dibuja U8g2 (bytes verticales, como el SSD1306)
static uint8_t shown[sizeof(fb)];  // la que hay en el panel
static u8x8_display_info_t info;

static uint8_t memDisplayCb(u8x8_t* u8x8, uint8_t msg, uint8_t, void*) {
  if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) u8x8_d_helper_display_setup_memory(u8x8, &info);
  return 1;
}

class U8G2Mem : public U8G2 {
 public:
  U8G2Mem() {
    memset(&info, 0, sizeof(info));
    info.chip_disable_level = 1;
    info.tile_width = TW;
    info.tile_height = TH;
    info.pixel_width = EINK_W;
    info.pixel_height = EINK_H;
    u8g2_SetupDisplay(&u8g2, memDisplayCb, u8x8_cad_empty, u8x8_byte_empty, u8x8_dummy_cb);
    u8g2_SetupBuffer(&u8g2, fb, TH, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
  }
};

static inline bool px(int x, int y) { return fb[(y >> 3) * (TW * 8) + x] >> (y & 7) & 1; }

// ---------------------------------------------------------------- panel
// Los paneles son de tipos distintos (plantillas de GxEPD2): una clase pequeña por encima
class Panel {
 public:
  virtual ~Panel() {}
  virtual void show(bool full, bool flip) = 0;
  virtual void sleep() = 0;
};

template <class D>
class PanelT : public Panel {
 public:
  explicit PanelT(D* d) : epd(d) {}
  void show(bool full, bool flip) override {
    epd->setRotation(flip ? 1 : 3);  // apaisada (Wireless Paper) / botones abajo (T-Echo)
    epd->setFullWindow();
    epd->fillScreen(GxEPD_WHITE);
    for (int y = 0; y < EINK_H; ++y)
      for (int x = 0; x < EINK_W; ++x)
        if (px(x, y)) epd->drawPixel(x, y, GxEPD_BLACK);
    epd->display(!full);
    epd->powerOff();  // conserva la imagen y lo que hace falta para el siguiente parcial
  }
  void sleep() override { epd->hibernate(); }

 private:
  D* epd;
};

#if defined(HELTEC_WIRELESS_PAPER)
// Hay dos paneles según la revisión de la placa (como Meshtastic): el controlador Fitipower
// (V1.1) tiene BUSY activo a nivel bajo y el Solomon (V1.1.1, V1.2) a nivel alto
static bool fitipowerPanel() {
  pinMode(PIN_EINK_RES, OUTPUT);
  digitalWrite(PIN_EINK_RES, LOW);  // en reset el panel está «ocupado»
  delay(10);
  pinMode(PIN_EINK_BUSY, INPUT);
  bool busy = digitalRead(PIN_EINK_BUSY);
  pinMode(PIN_EINK_RES, INPUT);
  return busy == LOW;
}

static Panel* makePanel() {
  static SPIClass hspi(HSPI);
  hspi.begin(PIN_EINK_SCLK, -1, PIN_EINK_MOSI, PIN_EINK_CS);
  if (fitipowerPanel()) {
    using D = GxEPD2_BW<GxEPD2_213_FC1, GxEPD2_213_FC1::HEIGHT>;
    D* d = new D(GxEPD2_213_FC1(PIN_EINK_CS, PIN_EINK_DC, PIN_EINK_RES, PIN_EINK_BUSY, hspi));
    d->init();
    return new PanelT<D>(d);
  }
  using D = GxEPD2_BW<GxEPD2_213_E0213A367, GxEPD2_213_E0213A367::HEIGHT>;
  D* d = new D(GxEPD2_213_E0213A367(PIN_EINK_CS, PIN_EINK_DC, PIN_EINK_RES, PIN_EINK_BUSY, hspi));
  d->init();
  return new PanelT<D>(d);
}
#else
static Panel* makePanel() {
  SPI1.begin();
  using D = GxEPD2_BW<GxEPD2_154_D67, GxEPD2_154_D67::HEIGHT>;
  D* d = new D(GxEPD2_154_D67(PIN_EINK_CS, PIN_EINK_DC, PIN_EINK_RES, PIN_EINK_BUSY, SPI1));
  d->init();
  return new PanelT<D>(d);
}
#endif

// ---------------------------------------------------------------- fuentes ampliadas
// Para dibujar las pantallas del OLED a escala s: la fuente U8g2 más parecida a s veces la original
struct FontMap {
  const uint8_t* from;
  const uint8_t* big;  // s ~ 2 (Wireless Paper)
  const uint8_t* mid;  // s ~ 1,5 (T-Echo)
};
static const FontMap FONTS[] = {
    {u8g2_font_6x10_tf, u8g2_font_10x20_tf, u8g2_font_9x15_tf},
    {u8g2_font_helvB10_tf, u8g2_font_helvB18_tf, u8g2_font_helvB14_tf},
    {u8g2_font_helvB12_tf, u8g2_font_helvB24_tf, u8g2_font_helvB18_tf},
    {u8g2_font_helvB14_tf, u8g2_font_helvB24_tf, u8g2_font_helvB18_tf},
    {u8g2_font_helvB18_tf, u8g2_font_fub30_tf, u8g2_font_helvB24_tf},
};

// ---------------------------------------------------------------- Gfx
class EinkGfx : public Gfx {
 public:
  EinkGfx(Panel* p, bool flip) : panel(p), flipped(flip) {
    u.setFontPosTop();
    u.setFontMode(1);
    u.clearBuffer();
    memset(shown, 0, sizeof(shown));
    layout(0);
  }

  bool eink() override { return true; }
  int width() override { return EINK_W; }
  int height() override { return EINK_H; }
  void urgent() override { hurry = true; }

  // 0: tamaño real; 1: página del OLED (y >= 12) debajo de la barra de estado de la e-ink;
  // 2: pantalla completa del OLED (menú, avisos, SOS...)
  void native(bool on) override { layout(on ? 0 : 2); }
  void pageLayout(int barH) {
    // lo que en el OLED va de y=12 a 64 ocupa el espacio bajo la barra
    float sx = EINK_W / 128.0f, sy = (EINK_H - barH - 1) / 52.0f;
    s = min(sx, sy);
    ox = (EINK_W - 128 * s) / 2;
    oy = barH + 1 + ((EINK_H - barH - 1) - 52 * s) / 2 - 12 * s;
  }
  void layout(uint8_t m) {
    mode = m;
    if (m == 0) {
      s = 1;
      ox = oy = 0;
    } else if (m == 2) {
      s = min(EINK_W / 128.0f, EINK_H / 64.0f);
      ox = (EINK_W - 128 * s) / 2;
      oy = (EINK_H - 64 * s) / 2;
    }
  }

  void setFont(const uint8_t* f) override {
    if (mode)
      for (auto& m : FONTS)
        if (m.from == f) {
          f = s >= 1.75f ? m.big : m.mid;
          break;
        }
    u.setFont(f);
  }
  int getUTF8Width(const char* t) override { return lroundf(u.getUTF8Width(t) / s); }
  int getAscent() override { return lroundf(u.getAscent() / s); }
  void drawUTF8(int x, int y, const char* t) override { u.drawUTF8(X(x), Y(y), t); }
  void setDrawColor(uint8_t c) override { u.setDrawColor(c); }

  void drawBox(int x, int y, int w, int h) override { u.drawBox(X(x), Y(y), L(x, w, ox), L(y, h, oy)); }
  void drawFrame(int x, int y, int w, int h) override {
    int X0 = X(x), Y0 = Y(y), W0 = L(x, w, ox), H0 = L(y, h, oy);
    u.drawFrame(X0, Y0, W0, H0);
    if (s >= 1.75f && W0 > 4 && H0 > 4) u.drawFrame(X0 + 1, Y0 + 1, W0 - 2, H0 - 2);  // trazo de 2 px
  }
  void drawRBox(int x, int y, int w, int h, int r) override { u.drawRBox(X(x), Y(y), L(x, w, ox), L(y, h, oy), R(r)); }
  void drawRFrame(int x, int y, int w, int h, int r) override {
    int X0 = X(x), Y0 = Y(y), W0 = L(x, w, ox), H0 = L(y, h, oy), r0 = R(r);
    u.drawRFrame(X0, Y0, W0, H0, r0);
    if (s >= 1.75f) u.drawRFrame(X0 + 1, Y0 + 1, W0 - 2, H0 - 2, max(1, r0 - 1));
  }
  void drawHLine(int x, int y, int w) override { u.drawBox(X(x), Y(y), L(x, w, ox), T()); }
  void drawVLine(int x, int y, int h) override { u.drawBox(X(x), Y(y), T(), L(y, h, oy)); }
  void drawPixel(int x, int y) override { u.drawBox(X(x), Y(y), L(x, 1, ox), L(y, 1, oy)); }
  void drawXBM(int x, int y, int w, int h, const uint8_t* b) override {
    if (!mode) {
      u.drawXBM(x, y, w, h, b);
      return;
    }
    int bpr = (w + 7) / 8;
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < w; ++i)
        if (b[j * bpr + i / 8] >> (i & 7) & 1) drawPixel(x + i, y + j);
  }
  void drawCircle(int x, int y, int r) override {
    u.drawCircle(X(x), Y(y), R(r));
    if (s >= 1.75f && R(r) > 2) u.drawCircle(X(x), Y(y), R(r) - 1);
  }
  void drawDisc(int x, int y, int r) override { u.drawDisc(X(x), Y(y), R(r)); }
  void drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2) override {
    u.drawTriangle(X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2));
  }

  void clearBuffer() override { u.clearBuffer(); }
  void sendBuffer() override {
    if (asleep) return;
    if (!memcmp(fb, shown, sizeof(fb))) {  // nada nuevo: no se toca el panel
      hurry = false;
      return;
    }
    uint32_t now = millis();
    if (!hurry && refreshes && now - lastRefresh < MIN_GAP_MS) return;  // ya se refrescará
    bool full = !refreshes || partials >= EINK_FULL_EVERY || wasAsleep;
    panel->show(full, flipped);
    partials = full ? 0 : partials + 1;
    refreshes++;
    wasAsleep = hurry = false;
    lastRefresh = millis();
    memcpy(shown, fb, sizeof(fb));
  }
  // «Apagar» una e-ink es dejar la imagen y dormir el panel: no gasta nada
  void setPowerSave(bool on) override {
    if (on && !asleep) {
      panel->sleep();
      wasAsleep = true;
    }
    asleep = on;
  }
  void setContrast(uint8_t) override {}
  void setFlip(bool flip) override {
    flipped = flip;
    memset(shown, 0, sizeof(shown));  // redibujar entera
    hurry = true;
  }

 private:
  int X(int x) { return lroundf(ox + x * s); }
  int Y(int y) { return lroundf(oy + y * s); }
  // longitud: diferencia de los dos extremos ya redondeados (sin huecos entre cajas vecinas)
  int L(int a, int len, float o) { return max(1L, lroundf(o + (a + len) * s) - lroundf(o + a * s)); }
  int R(int r) { return max(1L, lroundf(r * s)); }
  int T() { return s >= 1.75f ? 2 : 1; }  // grosor de las líneas ampliadas

  U8G2Mem u;
  Panel* panel;
  bool flipped, hurry = true, asleep = false, wasAsleep = false;
  uint8_t mode = 0, partials = 0;
  uint32_t refreshes = 0, lastRefresh = 0;
  float s = 1, ox = 0, oy = 0;

  friend void einkPageLayout(Gfx*, int);
};

void einkPageLayout(Gfx* g, int barH) {
  auto* e = static_cast<EinkGfx*>(g);
  e->mode = 1;
  e->pageLayout(barH);
}

Gfx* einkBegin(bool flip) {
#if defined(PIN_EINK_EN)
  pinMode(PIN_EINK_EN, OUTPUT);  // T-Echo: luz del panel, apagada
  digitalWrite(PIN_EINK_EN, LOW);
#endif
  return new EinkGfx(makePanel(), flip);
}

#else
Gfx* einkBegin(bool) { return nullptr; }
void einkPageLayout(Gfx*, int) {}
#endif
