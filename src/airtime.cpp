// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "airtime.h"
#include "config.h"
#include <math.h>

namespace Airtime {

static uint32_t busy[SLOTS], tx[SLOTS];  // ms ocupados / transmitiendo en cada tramo
static uint8_t cur = 0;                  // tramo actual
static uint8_t full = 0;                 // tramos ya completos guardados (hasta SLOTS-1)
static uint32_t curStart = 0;
static bool started = false;

// Avanza los tramos con el tiempo; los que pasan sin actividad quedan a cero
static void roll() {
  uint32_t now = millis();
  if (!started) {
    started = true;
    curStart = now;
    return;
  }
  while (now - curStart >= SLOT_MS) {
    curStart += SLOT_MS;
    cur = (cur + 1) % SLOTS;
    busy[cur] = tx[cur] = 0;
    if (full < SLOTS - 1) ++full;
  }
}

// Fórmula de Semtech (AN1200.13): cabecera explícita, CRC activado
uint32_t loraMs(size_t len) {
  uint8_t sf = cfg.radio.sf;
  float bw = cfg.radio.bw;  // kHz
  if (sf < 5 || sf > 12 || bw <= 0) return 0;
  float tsym = (float)(1UL << sf) / bw;  // ms
  int de = tsym > 16.0f ? 1 : 0;         // optimización para tasa baja
  int cr = cfg.radio.cr >= 5 && cfg.radio.cr <= 8 ? cfg.radio.cr : 5;
  float num = 8.0f * (len) - 4.0f * sf + 28 + 16;
  float n = ceilf(num / (4.0f * (sf - 2 * de)));
  float payload = 8 + (n > 0 ? n * cr : 0);
  float pre = cfg.radio.preamble + 4.25f;
  return (uint32_t)lroundf((pre + payload) * tsym);
}

void addTx(uint32_t ms) {
  roll();
  busy[cur] += ms;
  tx[cur] += ms;
}

void addRx(uint32_t ms) {
  roll();
  busy[cur] += ms;
}

static float pct(const uint32_t* a) {
  roll();
  uint32_t sum = 0;
  for (uint8_t i = 0; i <= full; ++i) sum += a[(cur + SLOTS - i) % SLOTS];
  uint32_t win = full * SLOT_MS + (millis() - curStart);
  if (win < 1000) return 0;
  float p = 100.0f * sum / win;
  return p > 100 ? 100 : p;
}

float channelPct() { return pct(busy); }
float txPct() { return pct(tx); }

float slotPct(uint8_t i) {
  roll();
  uint8_t back = SLOTS - 1 - i;  // tramos hacia atrás desde el actual
  if (back > full) return -1;
  uint8_t k = (cur + SLOTS - back) % SLOTS;
  uint32_t win = back ? SLOT_MS : millis() - curStart;
  if (win < 1000) win = 1000;
  float p = 100.0f * busy[k] / win;
  return p > 100 ? 100 : p;
}

}  // namespace Airtime
