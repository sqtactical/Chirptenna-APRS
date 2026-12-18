// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Pantallas más grandes que el OLED (e-ink y color): se dibuja con un U8g2 en memoria y, además
// del tamaño real (páginas propias), se pueden dibujar las pantallas del OLED de 128x64
// ampliadas: coordenadas multiplicadas y fuentes más grandes.
#pragma once
#include "gfx.h"

class ScaledGfx : public Gfx {
 public:
  ScaledGfx(U8G2& d, int w, int h) : u(d), W(w), H(h) {}

  int width() override { return W; }
  int height() override { return H; }

  // 0: tamaño real; 1: página del OLED (y >= 12) debajo de una barra de barH px;
  // 2: pantalla completa del OLED (menú, avisos, SOS...)
  void native(bool on) override { layout(on ? 0 : 2); }
  void pageLayout(int barH) override {
    mode = 1;
    // lo que en el OLED va de y=12 a 64 ocupa el espacio bajo la barra
    float sx = W / 128.0f, sy = (H - barH - 1) / 52.0f;
    s = min(sx, sy);
    ox = (W - 128 * s) / 2;
    oy = barH + 1 + ((H - barH - 1) - 52 * s) / 2 - 12 * s;
  }
  void layout(uint8_t m) {
    mode = m;
    if (m == 0) {
      s = 1;
      ox = oy = 0;
    } else if (m == 2) {
      s = min(W / 128.0f, H / 64.0f);
      ox = (W - 128 * s) / 2;
      oy = (H - 64 * s) / 2;
    }
  }

  void setFont(const uint8_t* f) override {
    if (mode && s >= 1.4f) {
      // la fuente U8g2 más parecida a s veces la original
      struct FontMap {
        const uint8_t *from, *big, *mid;  // big: s ~ 2; mid: s ~ 1,5
      };
      static const FontMap FONTS[] = {
          {u8g2_font_6x10_tf, u8g2_font_10x20_tf, u8g2_font_9x15_tf},
          {u8g2_font_helvB10_tf, u8g2_font_helvB18_tf, u8g2_font_helvB14_tf},
          {u8g2_font_helvB12_tf, u8g2_font_helvB24_tf, u8g2_font_helvB18_tf},
          {u8g2_font_helvB14_tf, u8g2_font_helvB24_tf, u8g2_font_helvB18_tf},
          {u8g2_font_helvB18_tf, u8g2_font_fub30_tf, u8g2_font_helvB24_tf},
      };
      for (auto& m : FONTS)
        if (m.from == f) {
          f = s >= 1.75f ? m.big : m.mid;
          break;
        }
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

 protected:
  int X(int x) { return lroundf(ox + x * s); }
  int Y(int y) { return lroundf(oy + y * s); }
  // longitud: diferencia de los dos extremos ya redondeados (sin huecos entre cajas vecinas)
  int L(int a, int len, float o) { return max(1L, lroundf(o + (a + len) * s) - lroundf(o + a * s)); }
  int R(int r) { return max(1L, lroundf(r * s)); }
  int T() { return s >= 1.75f ? 2 : 1; }  // grosor de las líneas ampliadas

  U8G2& u;
  const int W, H;
  uint8_t mode = 0;
  float s = 1, ox = 0, oy = 0;
};
