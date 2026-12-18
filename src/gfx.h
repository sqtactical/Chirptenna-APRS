// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Capa de dibujo de la pantalla: los mismos métodos que U8g2 (los que usa display.cpp), para
// dibujar igual en el OLED (U8g2) y en las e-ink (GxEPD2, gfx_eink.cpp).
#pragma once
#include <Arduino.h>
#include <U8g2lib.h>

class Gfx {
 public:
  virtual ~Gfx() {}
  virtual void setFont(const uint8_t* f) = 0;
  virtual int getUTF8Width(const char* s) = 0;
  virtual void drawUTF8(int x, int y, const char* s) = 0;
  virtual int getAscent() = 0;
  virtual void setDrawColor(uint8_t c) = 0;
  virtual void drawBox(int x, int y, int w, int h) = 0;
  virtual void drawFrame(int x, int y, int w, int h) = 0;
  virtual void drawRBox(int x, int y, int w, int h, int r) = 0;
  virtual void drawRFrame(int x, int y, int w, int h, int r) = 0;
  virtual void drawHLine(int x, int y, int w) = 0;
  virtual void drawVLine(int x, int y, int h) = 0;
  virtual void drawPixel(int x, int y) = 0;
  virtual void drawXBM(int x, int y, int w, int h, const uint8_t* bits) = 0;
  virtual void drawCircle(int x, int y, int r) = 0;
  virtual void drawDisc(int x, int y, int r) = 0;
  virtual void drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2) = 0;
  virtual void clearBuffer() = 0;
  virtual void sendBuffer() = 0;
  virtual void setPowerSave(bool on) = 0;
  virtual void setContrast(uint8_t c) = 0;
  virtual void setFlip(bool flip) = 0;
  // e-ink: true. Su pantalla es más grande; display.cpp dibuja las páginas principales a su
  // tamaño (native) y el resto con la disposición del OLED de 128x64 ampliada.
  virtual bool eink() { return false; }
  virtual void native(bool on) { (void)on; }
  virtual int width() { return 128; }
  virtual int height() { return 64; }
  // e-ink: el siguiente sendBuffer() refresca ya aunque haga poco del anterior (tras pulsar)
  virtual void urgent() {}
};

class OledGfx : public Gfx {
 public:
  explicit OledGfx(U8G2* d) : u(d) {}
  void setFont(const uint8_t* f) override { u->setFont(f); }
  int getUTF8Width(const char* s) override { return u->getUTF8Width(s); }
  void drawUTF8(int x, int y, const char* s) override { u->drawUTF8(x, y, s); }
  int getAscent() override { return u->getAscent(); }
  void setDrawColor(uint8_t c) override { u->setDrawColor(c); }
  void drawBox(int x, int y, int w, int h) override { u->drawBox(x, y, w, h); }
  void drawFrame(int x, int y, int w, int h) override { u->drawFrame(x, y, w, h); }
  void drawRBox(int x, int y, int w, int h, int r) override { u->drawRBox(x, y, w, h, r); }
  void drawRFrame(int x, int y, int w, int h, int r) override { u->drawRFrame(x, y, w, h, r); }
  void drawHLine(int x, int y, int w) override { u->drawHLine(x, y, w); }
  void drawVLine(int x, int y, int h) override { u->drawVLine(x, y, h); }
  void drawPixel(int x, int y) override { u->drawPixel(x, y); }
  void drawXBM(int x, int y, int w, int h, const uint8_t* b) override { u->drawXBM(x, y, w, h, b); }
  void drawCircle(int x, int y, int r) override { u->drawCircle(x, y, r); }
  void drawDisc(int x, int y, int r) override { u->drawDisc(x, y, r); }
  void drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2) override { u->drawTriangle(x0, y0, x1, y1, x2, y2); }
  void clearBuffer() override { u->clearBuffer(); }
  void sendBuffer() override { u->sendBuffer(); }
  void setPowerSave(bool on) override { u->setPowerSave(on); }
  void setContrast(uint8_t c) override { u->setContrast(c); }
  void setFlip(bool flip) override { u->setDisplayRotation(flip ? U8G2_R2 : U8G2_R0); }

 private:
  U8G2* u;
};

// e-ink (solo en las placas con CHIRP_EINK): nullptr si no hay
Gfx* einkBegin(bool flip);
// e-ink: dibujar una página del OLED (de y=12 a 64) debajo de una barra de estado de barH px
void einkPageLayout(Gfx* g, int barH);
