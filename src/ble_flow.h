// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lo común a las tres pilas de Bluetooth (Bluefruit, NimBLE y Bluedroid): el anillo de entrada y
// el envío sin perder trozos. Sin Arduino, para probarlo en el PC (tools/prueba_ble.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace BleFlow {

// Lo que escribe la app llega en la tarea del Bluetooth y se lee en el bucle principal. El de la
// configuración tiene que dar para ella entera: el bucle puede estar segundos sin leer (transmitiendo,
// o conectando con APRS-IS) y el móvil no espera.
template <size_t N>
struct Ring {
  uint8_t buf[N];
  volatile uint16_t head = 0, tail = 0;
  void put(const uint8_t* d, size_t n) {
    for (size_t i = 0; i < n; ++i) {
      uint16_t next = (head + 1) % N;
      if (next == tail) return;  // lleno: se pierde el resto
      buf[head] = d[i];
      head = next;
    }
  }
  int get() {
    if (tail == head) return -1;
    uint8_t b = buf[tail];
    tail = (tail + 1) % N;
    return b;
  }
};

// Las pilas tienen muy pocos huecos para avisos (la de Bluedroid, tres): lo que no cabe lo tiran
// sin decir nada, y una línea JSON a la que le falta un trozo no vale. Hay que esperar al hueco.
enum class Put : uint8_t { Ok, Busy, Gone };

struct Sender {
  static const uint32_t PATIENCE_MS = 1500;  // sin que salga nada: el móvil no está al alcance
  static const uint32_t TOTAL_MS = 5000;     // para una línea entera, aunque vaya saliendo

  explicit Sender(uint8_t endMark) : mark(endMark) {}
  const uint8_t mark;    // lo que separa un mensaje del siguiente ('\n' en JSON, FEND en KISS)
  bool broken = false;   // el último se quedó a medias: hay que cerrarlo antes de mandar otro
  bool stalled = false;  // no salía nada: no se espera más hasta que vuelva a salir algo

  void reset() { broken = stalled = false; }  // conexión nueva

  // put(trozo, largo) -> Put; now() -> ms; rest() cede el paso un momento
  template <class P, class N, class R>
  bool send(const uint8_t* d, size_t n, size_t chunk, P put, N now, R rest) {
    const uint32_t start = now();
    auto one = [&](const uint8_t* p, size_t k) {
      const uint32_t t = now();
      for (;;) {
        Put r = put(p, k);
        if (r == Put::Ok) {
          stalled = false;
          return true;
        }
        if (r == Put::Gone) return false;
        if (stalled || now() - t >= PATIENCE_MS || now() - start >= TOTAL_MS) {
          stalled = true;
          return false;
        }
        rest();
      }
    };
    if (broken) {
      if (!one(&mark, 1)) return false;
      broken = false;
    }
    for (size_t i = 0; i < n; i += chunk) {
      if (one(d + i, n - i < chunk ? n - i : chunk)) continue;
      broken = i > 0;
      return false;
    }
    return true;
  }
};

}  // namespace BleFlow
