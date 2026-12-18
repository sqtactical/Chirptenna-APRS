// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Pantallas a color por SPI: Heltec Wireless Tracker (ST7735S 160x80), Heltec Mesh Node T114
// (ST7789 240x135), Heltec Vision Master T190 (ST7789 320x170), LilyGO T-Deck (ST7789 320x240)
// y LilyGO T-LoRa Pager (ST7796 480x222).
//
// Se dibuja con el propio U8g2 (mismas fuentes que el OLED) en una imagen en memoria de 4 bits
// por punto: cada punto es un índice de la paleta (C_BG, C_TXT... de gfx.h), y U8g2 pinta con el
// color elegido con setColor(). Al enviar, solo van al panel las filas que han cambiado.
//
// Controlador propio, pequeño: los tres chips entienden los mismos comandos MIPI (CASET, RASET,
// RAMWR, MADCTL); cambian el tamaño de su memoria y dónde cae el cristal dentro de ella.
#include "gfx_scaled.h"
#if defined(CHIRP_TFT)
#include <SPI.h>
#include "board.h"

// ---------------------------------------------------------------- placas
// RAM_W x RAM_H: memoria del chip; GLASS_W x GLASS_H: cristal (en vertical, el lado corto primero)
#if defined(ST7735_CS)  // Heltec Wireless Tracker
#define T_CS ST7735_CS
#define T_DC ST7735_RS
#define T_MOSI ST7735_SDA
#define T_SCK ST7735_SCK
#define T_RST ST7735_RESET
#define T_BL TFT_BL
#define RAM_W 132
#define RAM_H 162
#define GLASS_W 80
#define GLASS_H 160
#ifndef CHIRP_TFT_BGR
#define CHIRP_TFT_BGR 1
#endif
#elif defined(ST7796_CS)  // T-LoRa Pager: SPI compartido con la radio y la SD
#define T_CS ST7796_CS
#define T_DC ST7796_RS
#define T_RST -1
#define T_BL ST7796_BL
#define T_SHARED_SPI 1
#define T_BL_ONOFF 1  // la luz va por un driver de pulsos: solo encendida o apagada
#define RAM_W 320
#define RAM_H 480
#define GLASS_W 222
#define GLASS_H 480
#ifndef CHIRP_TFT_BGR
#define CHIRP_TFT_BGR 1
#endif
#elif defined(ST7789_CS)  // T-Deck: SPI compartido con la radio y la SD
#define T_CS ST7789_CS
#define T_DC ST7789_RS
#define T_RST ST7789_RESET
#define T_BL ST7789_BL
#define T_SHARED_SPI 1
#define T_BL_ONOFF 1
#define RAM_W 240
#define RAM_H 320
#define GLASS_W 240
#define GLASS_H 320
#ifndef CHIRP_TFT_ROT
#define CHIRP_TFT_ROT 1
#endif
#elif defined(ST7789_NSS)  // Heltec T114 y Vision Master T190
#define T_CS ST7789_NSS
#define T_DC ST7789_RS
#define T_MOSI ST7789_SDA
#define T_SCK ST7789_SCK
#define T_MISO ST7789_MISO
#define T_RST ST7789_RESET
#define T_BL VTFT_LEDA
#define RAM_W 240
#define RAM_H 320
#define GLASS_W (TFT_WIDTH < TFT_HEIGHT ? TFT_WIDTH : TFT_HEIGHT)
#define GLASS_H (TFT_WIDTH < TFT_HEIGHT ? TFT_HEIGHT : TFT_WIDTH)
#else
#error "Placa con pantalla a color sin configurar en gfx_tft.cpp"
#endif
#ifndef TFT_BACKLIGHT_ON
#define TFT_BACKLIGHT_ON HIGH
#endif
#ifndef CHIRP_TFT_ROT
#define CHIRP_TFT_ROT 3  // apaisada (Meshtastic usa la misma)
#endif
#ifndef CHIRP_TFT_BGR
#define CHIRP_TFT_BGR 0
#endif
#ifndef CHIRP_TFT_INVERT
#define CHIRP_TFT_INVERT 1  // paneles IPS
#endif
#ifndef CHIRP_TFT_HZ
#define CHIRP_TFT_HZ 40000000
#endif

// Siempre apaisada: ancho = lado largo del cristal
static const int TW = GLASS_H, TH = GLASS_W;

// ---------------------------------------------------------------- paleta (RGB565)
static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}
static const uint16_t PALETTE[16] = {
    rgb(14, 17, 22),    // C_BG
    rgb(232, 236, 242), // C_TXT
    rgb(138, 148, 162), // C_DIM
    rgb(28, 33, 42),    // C_PANEL
    rgb(52, 60, 72),    // C_LINE
    rgb(64, 200, 112),  // C_GREEN
    rgb(242, 172, 44),  // C_AMBER
    rgb(80, 156, 255),  // C_BLUE
    rgb(236, 72, 72),   // C_RED
    rgb(70, 200, 220),  // C_CYAN
    rgb(20, 24, 31),    // C_ROW
    rgb(34, 74, 52),    // C_MINE
    0, 0, 0, 0,
};

// ---------------------------------------------------------------- U8g2 en memoria, 4 bits
static uint8_t* fb = nullptr;      // TW x TH, dos puntos por byte (el par en los 4 bits bajos)
static uint32_t* rowHash = nullptr;  // de cada fila, lo que hay en el panel
static uint8_t fg = C_TXT, bg = C_BG;
static u8x8_display_info_t info;

static void hvline(u8g2_t* g, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t len, uint8_t dir) {
  uint8_t c = g->draw_color == 0 ? bg : fg;
  while (len--) {
    if (x < TW && y < TH) {
      uint32_t i = (uint32_t)y * TW + x;
      uint8_t& b = fb[i >> 1];
      b = (i & 1) ? (b & 0x0F) | c << 4 : (b & 0xF0) | c;
    }
    if (dir == 0) ++x;
    else ++y;
  }
}

static uint8_t memDisplayCb(u8x8_t* u8x8, uint8_t msg, uint8_t, void*) {
  if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) u8x8_d_helper_display_setup_memory(u8x8, &info);
  return 1;
}

class U8G2Color : public U8G2 {
 public:
  U8G2Color() {
    memset(&info, 0, sizeof(info));
    info.chip_disable_level = 1;
    info.tile_width = (TW + 7) / 8;
    info.tile_height = (TH + 7) / 8;
    info.pixel_width = TW;
    info.pixel_height = TH;
    u8g2_SetupDisplay(&u8g2, memDisplayCb, u8x8_cad_empty, u8x8_byte_empty, u8x8_dummy_cb);
  }
  // El búfer de U8g2 solo se usa en su clearBuffer()/sendBuffer(), que aquí no se llaman: todo
  // el dibujo pasa por hvline(). Una sola «página» de toda la altura, sin recortes de página.
  void attach(uint8_t* buf) { u8g2_SetupBuffer(&u8g2, buf, info.tile_height, hvline, U8G2_R0); }
};

// ---------------------------------------------------------------- panel
static SPIClass* spi = nullptr;
static const SPISettings SPI_SET(CHIRP_TFT_HZ, MSBFIRST, SPI_MODE0);
static uint16_t colStart = 0, rowStart = 0;

static void sendBytes(const uint8_t* d, size_t n) {
#if defined(CHIRP_ESP32)
  spi->writeBytes(d, n);
#else
  spi->transfer(d, nullptr, n);
#endif
}

static void cmd(uint8_t c, const uint8_t* d = nullptr, size_t n = 0) {
  digitalWrite(T_DC, LOW);
  spi->transfer(c);
  digitalWrite(T_DC, HIGH);
  if (n) sendBytes(d, n);
}

static void busOn() { spi->beginTransaction(SPI_SET), digitalWrite(T_CS, LOW); }
static void busOff() { digitalWrite(T_CS, HIGH), spi->endTransaction(); }

static void window(int x0, int y0, int x1, int y1) {
  uint16_t a = x0 + colStart, b = x1 + colStart, c = y0 + rowStart, d = y1 + rowStart;
  uint8_t ca[4] = {(uint8_t)(a >> 8), (uint8_t)a, (uint8_t)(b >> 8), (uint8_t)b};
  uint8_t ra[4] = {(uint8_t)(c >> 8), (uint8_t)c, (uint8_t)(d >> 8), (uint8_t)d};
  cmd(0x2A, ca, 4);  // CASET
  cmd(0x2B, ra, 4);  // RASET
  cmd(0x2C);         // RAMWR
}

// Apaisada: rotación 1 (MX|MV) o 3 (MY|MV). Dónde empieza el cristal dentro de la memoria del
// chip según el giro (como la librería de Adafruit: centrado, con el redondeo a un lado u otro).
static void orient(bool flip) {
  uint8_t rot = (CHIRP_TFT_ROT + (flip ? 2 : 0)) & 3;
  uint8_t mad = rot == 1 ? 0x60 : 0xA0;
  if (CHIRP_TFT_BGR) mad |= 0x08;
  int cs = (RAM_W - GLASS_W) / 2, cs1 = (RAM_W - GLASS_W + 1) / 2;
  int rs = (RAM_H - GLASS_H) / 2, rs1 = (RAM_H - GLASS_H + 1) / 2;
  colStart = rot == 1 ? rs1 : rs;  // en apaisado las columnas recorren el lado largo
  rowStart = rot == 1 ? cs : cs1;
  busOn();
  cmd(0x36, &mad, 1);
  busOff();
}

static void panelInit(bool flip) {
  pinMode(T_CS, OUTPUT);
  digitalWrite(T_CS, HIGH);
  pinMode(T_DC, OUTPUT);
#if defined(T_SHARED_SPI)
  // El bus es el de la radio (y la SD): se arranca con sus pines y la SD se deja sin elegir
#if defined(SDCARD_CS)
  pinMode(SDCARD_CS, OUTPUT);
  digitalWrite(SDCARD_CS, HIGH);
#endif
#if defined(NFC_CS)
  pinMode(NFC_CS, OUTPUT);
  digitalWrite(NFC_CS, HIGH);
#endif
#if defined(LORA_CS)
  pinMode(LORA_CS, OUTPUT);
  digitalWrite(LORA_CS, HIGH);
#endif
  spi = &SPI;
#if defined(CHIRP_ESP32)
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI);
#else
  SPI.begin();
#endif
#elif defined(CHIRP_ESP32)
#ifndef T_MISO
#define T_MISO -1
#endif
  static SPIClass hspi(HSPI);
  hspi.begin(T_SCK, T_MISO, T_MOSI, -1);
  spi = &hspi;
#else
  SPI1.begin();  // nRF52: los pines del SPI1 los da la variante (PIN_SPI1_*)
  spi = &SPI1;
#endif
  if (T_RST >= 0) {
    pinMode(T_RST, OUTPUT);
    digitalWrite(T_RST, LOW);
    delay(10);
    digitalWrite(T_RST, HIGH);
    delay(120);
  }
  busOn();
  cmd(0x01);  // reinicio
  busOff();
  delay(150);
  busOn();
  cmd(0x11);  // fuera del sueño
  busOff();
  delay(120);
#if defined(ST7796_CS)
  // ST7796 (T-LoRa Pager): tensiones y gamma del panel, los valores de la librería de LilyGO
  // (MIT). Cada entrada: comando, nº de datos, datos.
  static const uint8_t ST7796_SETUP[] = {
      0xF0, 1, 0xC3, 0xF0, 1, 0x96, 0xB4, 1, 0x01, 0xB6, 3, 0x80, 0x02, 0x3B,
      0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33, 0xC1, 1, 0x06, 0xC2, 1, 0xA7, 0xC5, 1, 0x18,
      0xE0, 14, 0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B,
      0xE1, 14, 0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B,
      0xF0, 1, 0x3C, 0xF0, 1, 0x69};
  busOn();
  for (size_t i = 0; i < sizeof(ST7796_SETUP);) {
    uint8_t c = ST7796_SETUP[i], n = ST7796_SETUP[i + 1];
    cmd(c, ST7796_SETUP + i + 2, n);
    i += 2 + n;
  }
  busOff();
  delay(120);
#endif
  uint8_t px = 0x55;  // 16 bits por punto
  busOn();
  cmd(0x3A, &px, 1);
  cmd(CHIRP_TFT_INVERT ? 0x21 : 0x20);
  cmd(0x13);  // modo normal
  busOff();
  orient(flip);
  busOn();
  cmd(0x29);  // pantalla encendida
  busOff();
}

// ---------------------------------------------------------------- luz
static uint8_t blLevel = 255;
static void backlight(bool on) {
  if (T_BL < 0) return;
  pinMode(T_BL, OUTPUT);
#if defined(T_BL_ONOFF)
  digitalWrite(T_BL, on ? TFT_BACKLIGHT_ON : !TFT_BACKLIGHT_ON);
#else
  uint8_t v = on ? blLevel : 0;
  analogWrite(T_BL, TFT_BACKLIGHT_ON ? v : 255 - v);
#endif
}

static void tftPower(bool on) {
#if defined(VTFT_CTRL)
  pinMode(VTFT_CTRL, OUTPUT);
  digitalWrite(VTFT_CTRL, on ? LOW : HIGH);  // T114 y T190: alimentación del panel, activa a nivel bajo
#endif
  (void)on;
}

// ---------------------------------------------------------------- Gfx
static U8G2Color mem;

class TftGfx : public ScaledGfx {
 public:
  explicit TftGfx(bool flip) : ScaledGfx(mem, TW, TH), flipped(flip) {
    mem.attach(fb);
    u.setFontPosTop();
    u.setFontMode(1);  // el texto no pinta el fondo de las letras
    clearBuffer();
    layout(0);
  }

  bool color() override { return true; }
  void setColor(uint8_t c) override { fg = c & 15; }
  void setBackground(uint8_t c) override { bg = c & 15; }

  void clearBuffer() override {
    memset(fb, C_BG | C_BG << 4, (size_t)TW * TH / 2);
    fg = C_TXT;
    bg = C_BG;
  }

  // Solo las filas que han cambiado, en tramos seguidos
  void sendBuffer() override {
    if (asleep) return;
    static uint8_t line[TW * 2];
    const int rowBytes = TW / 2;
    int y = 0;
    while (y < TH) {
      uint32_t h = hashRow(y);
      if (h == rowHash[y]) {
        ++y;
        continue;
      }
      int y0 = y;
      while (y < TH && (h = hashRow(y)) != rowHash[y]) rowHash[y++] = h;
      busOn();
      window(0, y0, TW - 1, y - 1);
      for (int r = y0; r < y; ++r) {
        const uint8_t* src = fb + (size_t)r * rowBytes;
        for (int i = 0; i < rowBytes; ++i) {
          uint16_t a = PALETTE[src[i] & 15], b = PALETTE[src[i] >> 4];
          line[i * 4] = a >> 8;
          line[i * 4 + 1] = a;
          line[i * 4 + 2] = b >> 8;
          line[i * 4 + 3] = b;
        }
        sendBytes(line, TW * 2);
      }
      busOff();
    }
  }

  void setPowerSave(bool on) override {
    if (on == asleep) return;
    asleep = on;
    busOn();
    cmd(on ? 0x28 : 0x29);  // pantalla apagada / encendida
    busOff();
    backlight(!on);
  }
  void setContrast(uint8_t c) override {
    blLevel = c < 8 ? 8 : c;
    if (!asleep) backlight(true);
  }
  void setFlip(bool flip) override {
    flipped = flip;
    orient(flip);
    memset(rowHash, 0xFF, TH * sizeof(uint32_t));  // redibujar entera
  }

 private:
  static uint32_t hashRow(int y) {
    const uint8_t* p = fb + (size_t)y * (TW / 2);
    uint32_t h = 2166136261u;
    for (int i = 0; i < TW / 2; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
  }
  bool flipped, asleep = false;
};

Gfx* tftBegin(bool flip) {
  fb = (uint8_t*)malloc((size_t)TW * TH / 2);
  rowHash = (uint32_t*)malloc(TH * sizeof(uint32_t));
  if (!fb || !rowHash) return nullptr;
  memset(rowHash, 0xFF, TH * sizeof(uint32_t));  // todo distinto: la primera vez va entera
  tftPower(true);
  delay(20);
  panelInit(flip);
  auto* g = new TftGfx(flip);
  g->sendBuffer();  // fondo antes de encender la luz (sin destello de basura)
  backlight(true);
  return g;
}

#else
Gfx* tftBegin(bool) { return nullptr; }
#endif
