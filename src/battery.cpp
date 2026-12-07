// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lógica de lectura y curva OCV LiPo tomadas de Meshtastic (GPL-3.0): ver CREDITOS.md
// Lectura de batería con las mismas macros y lógica que Meshtastic
// (BATTERY_PIN, ADC_MULTIPLIER, AREF_VOLTAGE, VBAT_AR_INTERNAL, ADC_CTRL).
#include "board.h"
#include "config.h"
#include "peripherals.h"

namespace Battery {

static float v = 0;
// Curva OCV LiPo (mV) 100%..0% en pasos de 10 %, la por defecto de Meshtastic
static const uint16_t OCV[] = {4190, 4050, 3990, 3890, 3800, 3720,
                               3630, 3530, 3420, 3300, 3100};

void begin() {
#if defined(ADC_CTRL)
  pinMode(ADC_CTRL, OUTPUT);
#endif
  update();
}

void update() {
#if defined(BATTERY_PIN)
#if defined(ADC_CTRL)
#ifndef ADC_CTRL_ENABLED
#define ADC_CTRL_ENABLED HIGH
#endif
  digitalWrite(ADC_CTRL, ADC_CTRL_ENABLED);
  delay(2);
#endif
  analogReference(VBAT_AR_INTERNAL);
  analogReadResolution(BATTERY_SENSE_RESOLUTION_BITS);
  uint32_t acc = 0;
  const int N = 8;
  for (int i = 0; i < N; ++i) acc += analogRead(BATTERY_PIN);
#if defined(ADC_CTRL)
  digitalWrite(ADC_CTRL, !ADC_CTRL_ENABLED);
#endif
  analogReference(AR_DEFAULT);
  float mult = cfg.battery.multiplier > 0 ? cfg.battery.multiplier : (float)ADC_MULTIPLIER;
  float raw = (float)acc / N;
  float nv = raw * (float)AREF_VOLTAGE / ((1 << BATTERY_SENSE_RESOLUTION_BITS) - 1) * mult;
  v = (v == 0) ? nv : v * 0.7f + nv * 0.3f;  // suavizado
#endif
}

float volts() { return v; }

int percent() {
  if (v < 1.0f) return -1;
  int mv = (int)(v * 1000);
  if (mv >= OCV[0]) return 100;
  for (int i = 1; i < 11; ++i) {
    if (mv >= OCV[i]) {
      float frac = float(mv - OCV[i]) / float(OCV[i - 1] - OCV[i]);
      return (int)((10 - i) * 10 + frac * 10);
    }
  }
  return 0;
}

}  // namespace Battery
