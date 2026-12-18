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
// disposición del OLED de 128x64 ampliada (gfx_scaled.h).
#include "gfx_scaled.h"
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

// ---------------------------------------------------------------- Gfx
static U8G2Mem mem;

class EinkGfx : public ScaledGfx {
 public:
  EinkGfx(Panel* p, bool flip) : ScaledGfx(mem, EINK_W, EINK_H), panel(p), flipped(flip) {
    u.setFontPosTop();
    u.setFontMode(1);
    u.clearBuffer();
    memset(shown, 0, sizeof(shown));
    layout(0);
  }

  bool eink() override { return true; }
  void urgent() override { hurry = true; }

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
  Panel* panel;
  bool flipped, hurry = true, asleep = false, wasAsleep = false;
  uint8_t partials = 0;
  uint32_t refreshes = 0, lastRefresh = 0;
};

Gfx* einkBegin(bool flip) {
#if defined(PIN_EINK_EN)
  pinMode(PIN_EINK_EN, OUTPUT);  // T-Echo: luz del panel, apagada
  digitalWrite(PIN_EINK_EN, LOW);
#endif
  return new EinkGfx(makePanel(), flip);
}

#else
Gfx* einkBegin(bool) { return nullptr; }
#endif
