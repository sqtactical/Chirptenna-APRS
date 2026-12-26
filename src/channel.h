// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Acceso al canal: cuándo se está recibiendo y cuánto espera cada envío. Sin nada de hardware
// (se prueba en el PC con tools/prueba_canal.js).
#pragma once
#include <stdint.h>

// ¿Está entrando un paquete? El chip avisa del preámbulo y de la cabecera, pero un preámbulo
// falso (ruido) se queda marcado: cada fase caduca si no llega la siguiente a tiempo.
struct RxWatch {
  static const uint8_t IDLE = 0, PREAMBLE = 1, HEADER = 2;
  uint8_t stage = 0;
  bool stale = false;
  uint32_t since = 0;

  void reset() { stage = 0; stale = false; }

  bool step(uint8_t s, uint32_t now, uint32_t preambleMs, uint32_t packetMs) {
    if (s != stage) {
      stage = s;
      since = now;
      stale = false;
    }
    if (stage == IDLE || stale) return false;
    if (now - since > (stage == HEADER ? packetMs : preambleMs)) stale = true;
    return !stale;
  }
};

// Qué hacer con un envío que espera a que el canal quede libre
struct TxWait {
  enum class Kind : uint8_t { Own, Digi, Last, Sos };  // Last: aviso de batería baja
  // Listen: escucha previa completa. NoCad: solo respeta lo que esté entrando (por si algo
  // hace saltar siempre la escucha: el equipo no puede quedarse mudo). Now: sale ya.
  enum class Act : uint8_t { Listen, NoCad, Now, Drop };

  static Act act(Kind k, uint32_t waited, uint32_t digiMaxMs) {
    if (k == Kind::Digi) return waited > digiMaxMs ? Act::Drop : Act::Listen;  // ya no aporta
    if (k == Kind::Sos) return waited > 12000 ? Act::Now : waited > 5000 ? Act::NoCad : Act::Listen;
    return waited > 60000 ? Act::NoCad : Act::Listen;
  }
};
