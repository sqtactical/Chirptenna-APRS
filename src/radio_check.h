// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Qué ajustes de radio y qué intervalos valen, igual para la web, la app y las órdenes por radio.
// Sin nada de hardware: lo prueba tools/prueba_ajustes.cpp.
#pragma once
#include <math.h>
#include <stdint.h>

namespace RadioCheck {

enum class Bad : uint8_t { No, Freq, Bw, SfCr, Slow };

// Banda de aficionado que alcanzan estos chips, o -1
inline int hamBand(float f) {
  if (f >= 144 && f <= 148) return 0;
  if (f >= 430 && f <= 440) return 1;
  if (f >= 902 && f <= 928) return 2;
  if (f >= 2400 && f <= 2450) return 3;
  return -1;
}

inline bool oneOf(float v, const float* l, int n, float tol) {
  for (int i = 0; i < n; ++i)
    if (fabsf(l[i] - v) < tol) return true;
  return false;
}

// Lo que la radio admite. Es la red de seguridad de la configuración: 0, 43.775 o un SF 13 dejarían
// al equipo sin radio en el arranque siguiente
inline Bad settings(float f, float bw, int sf, int cr) {
  static const float SUB[] = {7.8f, 10.4f, 15.6f, 20.8f, 31.25f, 41.7f, 62.5f, 125, 250, 500};
  static const float HI[] = {203.125f, 406.25f, 812.5f, 1625};
  bool hi = f >= 2400 && f <= 2500;
  if (!hi && !(f >= 137 && f <= 1020)) return Bad::Freq;  // un NaN tampoco pasa
  if (!oneOf(bw, SUB, 10, 0.06f) && !(hi && oneOf(bw, HI, 4, 0.6f))) return Bad::Bw;
  if (sf < 5 || sf > 12 || cr < 5 || cr > 8) return Bad::SfCr;
  return Bad::No;
}

// Lo que se puede pedir por radio: más estrecho, porque no hay nadie delante para arreglarlo
inline Bad order(float f, float bw, int sf, int cr) {
  if (hamBand(f) < 0) return Bad::Freq;
  Bad b = settings(f, bw, sf, cr);
  if (b == Bad::No && (f < 1000 ? bw < 41 : bw < 203)) b = Bad::Bw;
  if (b != Bad::No) return b;
  if (sf < 7) return Bad::SfCr;
  if ((float)(1UL << sf) / bw > 66) return Bad::Slow;  // paquetes de 10 s o más
  return Bad::No;
}

// Segundos entre balizas. v llega como entero grande: 86400 no cabe en 16 bits y 0 es no parar.
// Fuera de sitio se lleva al límite; 0 o sin número (una casilla vacía), se queda el que había
inline uint16_t seconds(int64_t v, uint16_t keep, uint16_t lo, uint16_t hi = 43200) {
  if (v <= 0) v = keep;
  return (uint16_t)(v < lo ? lo : v > hi ? hi : v);
}
static const uint16_t MIN_FAST = 30;     // SmartBeaconing a toda velocidad
static const uint16_t MIN_TRACKER = 60;  // a intervalo fijo, y la lenta de SmartBeaconing
static const uint16_t MIN_DIGI = 600;

}  // namespace RadioCheck
