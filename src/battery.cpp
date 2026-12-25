// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lógica de lectura y curva OCV LiPo tomadas de Meshtastic (GPL-3.0): ver CREDITOS.md
// Lectura de batería con las mismas macros y lógica que Meshtastic
// (BATTERY_PIN, ADC_MULTIPLIER, AREF_VOLTAGE, VBAT_AR_INTERNAL, ADC_CTRL).
#include "board.h"
#include "config.h"
#include "peripherals.h"
#include "pmu.h"
#include <Wire.h>
#if defined(CHIRP_ESP32)
#include <hal/adc_types.h>  // ADC_ATTEN_DB_* de las variantes de Meshtastic
#endif

namespace Battery {

static float v = 0;
// Curva OCV LiPo (mV) 100%..0% en pasos de 10 %, la por defecto de Meshtastic
static const uint16_t OCV[] = {4190, 4050, 3990, 3890, 3800, 3720,
                               3630, 3530, 3420, 3300, 3100};

void begin() {
#if defined(ADC_CTRL)
  pinMode(ADC_CTRL, OUTPUT);
#endif
#if defined(CHIRP_ESP32) && defined(BATTERY_PIN) && defined(ADC_ATTENUATION)
  analogSetPinAttenuation(BATTERY_PIN, (adc_attenuation_t)ADC_ATTENUATION);
#endif
  update();
}

void update() {
  if (Pmu::present()) {  // T-Beam: la mide el AXP
    v = Pmu::battVolts();
    return;
  }
#if defined(T_LORA_PAGER)
  // T-LoRa Pager: medidor de batería BQ27220 por I2C (0x55); registro 0x08 = tensión en mV
  Wire.beginTransmission(0x55);
  Wire.write(0x08);
  if (Wire.endTransmission(false) == 0 && Wire.requestFrom(0x55, 2) == 2) {
    uint16_t mv = Wire.read();
    mv |= Wire.read() << 8;
    if (mv > 2500 && mv < 5000) v = mv / 1000.0f;
  }
  return;
#endif
#if defined(BATTERY_PIN)
#if defined(ADC_CTRL)
#ifndef ADC_CTRL_ENABLED
#define ADC_CTRL_ENABLED HIGH
#endif
  digitalWrite(ADC_CTRL, ADC_CTRL_ENABLED);
  delay(2);
#endif
  float mult = cfg.battery.multiplier > 0 ? cfg.battery.multiplier : (float)ADC_MULTIPLIER;
  uint32_t acc = 0;
  const int N = 8;
#if defined(CHIRP_ESP32)
  // El ESP32 trae la calibración del ADC de fábrica: lectura directa en mV
  for (int i = 0; i < N; ++i) acc += analogReadMilliVolts(BATTERY_PIN);
#if defined(ADC_CTRL)
  digitalWrite(ADC_CTRL, !ADC_CTRL_ENABLED);
#endif
  float nv = (float)acc / N / 1000.0f * mult;
#else
  analogReference(VBAT_AR_INTERNAL);
  analogReadResolution(BATTERY_SENSE_RESOLUTION_BITS);
  for (int i = 0; i < N; ++i) acc += analogRead(BATTERY_PIN);
#if defined(ADC_CTRL)
  digitalWrite(ADC_CTRL, !ADC_CTRL_ENABLED);
#endif
  analogReference(AR_DEFAULT);
  float raw = (float)acc / N;
  float nv = raw * (float)AREF_VOLTAGE / ((1 << BATTERY_SENSE_RESOLUTION_BITS) - 1) * mult;
#endif
  v = (v == 0) ? nv : v * 0.7f + nv * 0.3f;  // suavizado
#endif
}

float fresh() {
  v = 0;
  update();
  return v;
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
