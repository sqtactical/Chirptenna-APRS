// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// T-Deck: el teclado es un ESP32-C3 en I2C (0x55) que da el carácter ya hecho; la bola manda
// pulsos por cuatro pines (uno por dirección).
// T-LoRa Pager: teclado de 4x10 teclas en un TCA8418 (I2C 0x34) y rueda (codificador A/B y
// pulsación). Mapa de teclas de la librería de LilyGO (MIT): la barra espaciadora mantenida da
// los números y símbolos, y la tecla de mayúsculas pone la siguiente letra en mayúscula.
#include "keys.h"
#include "board.h"
#include "display.h"
#include <Wire.h>

namespace Keys {

#if defined(T_DECK)
static volatile int16_t tbX = 0, tbY = 0;
static void IRAM_ATTR tbUp() { tbY--; }
static void IRAM_ATTR tbDown() { tbY++; }
static void IRAM_ATTR tbLeft() { tbX--; }
static void IRAM_ATTR tbRight() { tbX++; }
static const int TB_STEP = 3;  // pulsos por paso (como Meshtastic)

void begin() {
  const uint8_t pins[] = {TB_UP, TB_DOWN, TB_LEFT, TB_RIGHT};
  void (*isr[])() = {tbUp, tbDown, tbLeft, tbRight};
  for (int i = 0; i < 4; ++i) {
    pinMode(pins[i], INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(pins[i]), isr[i], FALLING);
  }
}

void poll() {
  static uint32_t last = 0, lastMove = 0;
  uint32_t now = millis();
  if (now - last < 20) return;
  last = now;
  if (Wire.requestFrom((uint8_t)0x55, (uint8_t)1) == 1) {
    char c = Wire.read();
    if (c == 0x0D) c = '\n';
    if (c) Display::onKey(c);
  }
  int16_t x = tbX, y = tbY;
  if (abs(y) >= TB_STEP || abs(x) >= TB_STEP) {
    if (abs(y) >= abs(x)) Display::onNav(0, y > 0 ? 1 : -1);
    else Display::onNav(x > 0 ? 1 : -1, 0);
    tbX = tbY = 0;
    lastMove = now;
  } else if ((x || y) && now - lastMove > 400) {
    tbX = tbY = 0;  // pulsos sueltos: se olvidan
  }
}

#elif defined(T_LORA_PAGER)
static const uint8_t TCA = 0x34;
static const char KEYMAP[4][10] = {
    {'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p'},
    {'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', '\n'},
    {0, 'z', 'x', 'c', 'v', 'b', 'n', 'm', 0, 0},
    {' ', 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static const char SYMMAP[4][10] = {
    {'1', '2', '3', '4', '5', '6', '7', '8', '9', '0'},
    {'*', '/', '+', '-', '=', ':', '\'', '"', '@', '\n'},
    {0, '_', '$', ';', '?', '!', ',', '.', 0, 0},
    {' ', 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static const uint8_t K_SPACE = 30, K_CAPS = 28, K_BACK = 29;

static volatile int16_t rot = 0;
static void IRAM_ATTR rotA() { rot += digitalRead(ROTARY_B) ? 1 : -1; }

static void wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(TCA);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}
static uint8_t rd(uint8_t reg) {
  Wire.beginTransmission(TCA);
  Wire.write(reg);
  Wire.endTransmission(false);
  return Wire.requestFrom(TCA, (uint8_t)1) == 1 ? Wire.read() : 0;
}

void begin() {
  wr(0x1D, 0x0F);  // filas R0-R3 del teclado
  wr(0x1E, 0xFF);  // columnas C0-C7
  wr(0x1F, 0x03);  // y C8-C9
  wr(0x01, 0x01);  // eventos de teclas
  wr(0x02, 0x1F);  // borrar avisos pendientes
  pinMode(ROTARY_A, INPUT_PULLUP);
  pinMode(ROTARY_B, INPUT_PULLUP);
  pinMode(ROTARY_PRESS, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ROTARY_A), rotA, FALLING);
}

void poll() {
  static uint32_t last = 0;
  static bool sym = false, symUsed = false, caps = false, pressDown = false;
  uint32_t now = millis();
  if (now - last < 15) return;
  last = now;
  uint8_t n = rd(0x03) & 0x0F;  // eventos en la cola
  while (n--) {
    uint8_t e = rd(0x04);
    bool down = e & 0x80;
    uint8_t k = (e & 0x7F) - 1;
    if (k >= 40) continue;
    if (k == K_SPACE) {  // mantenida: símbolos; suelta sin usarla: espacio
      if (down) sym = true, symUsed = false;
      else {
        if (!symUsed) Display::onKey(' ');
        sym = false;
      }
      continue;
    }
    if (!down) continue;
    if (k == K_CAPS) {
      caps = !caps;
      continue;
    }
    if (k == K_BACK) {
      Display::onKey('\b');
      continue;
    }
    char c = (sym ? SYMMAP : KEYMAP)[k / 10][k % 10];
    if (sym) symUsed = true;
    if (!c) continue;
    if (caps && c >= 'a' && c <= 'z') {
      c -= 32;
      caps = false;
    }
    Display::onKey(c);
  }
  wr(0x02, 0x1F);
  int16_t r = rot;
  if (r) {
    rot = 0;
    Display::onNav(0, r > 0 ? 1 : -1);
  }
  bool p = digitalRead(ROTARY_PRESS) == LOW;  // pulsar la rueda = Intro
  if (p && !pressDown) Display::onKey('\n');
  pressDown = p;
}

#else
void begin() {}
void poll() {}
#endif

}  // namespace Keys
