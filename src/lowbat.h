// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Decisiones de la protección de batería baja, sin nada de hardware (se prueba en el PC con
// tools/prueba_lowbat.js).
#pragma once
#include <stdint.h>

struct LowBat {
  enum class Event : uint8_t { None, StopTx, Resume, Sleep };
  // Lecturas seguidas (una cada 10 s): al transmitir la tensión cae un momento, y una sola
  // lectura baja no vale
  static const uint8_t N_STOP = 3, N_SLEEP = 6;
  // Por debajo de esto no es una batería: divisor sin conectar o alimentado solo por USB
  static constexpr float V_NONE = 2.5f;

  bool noTx = false;
  uint8_t nStop = 0, nSleep = 0;

  void reset() { noTx = false; nStop = nSleep = 0; }

  Event step(float v, float lowV, float sleepV, float resumeV, bool twoSteps) {
    nSleep = twoSteps && v > V_NONE && v < sleepV ? (nSleep < N_SLEEP ? nSleep + 1 : N_SLEEP) : 0;
    if (!noTx) {
      nStop = v < lowV ? nStop + 1 : 0;
      if (nStop < N_STOP) return Event::None;
      nStop = 0;
      noTx = true;
      return Event::StopTx;
    }
    if (v >= resumeV) {
      reset();
      return Event::Resume;
    }
    return nSleep >= N_SLEEP ? Event::Sleep : Event::None;
  }

  // Al arrancar: ¿hay que volver a dormir? Si ya dormía, hasta pasar del umbral de vuelta
  static bool sleepAtBoot(float v, float sleepV, float resumeV, bool wasAsleep) {
    return v > V_NONE && v < (wasAsleep ? resumeV : sleepV);
  }
};
