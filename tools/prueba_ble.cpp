// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Envío por Bluetooth (src/ble_flow.h) contra una pila de mentira con pocos huecos, que como la de
// verdad tira lo que no cabe. Se lanza con tools/prueba_admin.py
#include <cstdio>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include "../src/ble_flow.h"

using BleFlow::Put;
static int n = 0, mal = 0;
static void ok(bool b, const char* que) {
  ++n;
  if (!b) { ++mal; printf("MAL: %s\n", que); }
}

struct Pila {
  uint32_t t = 0;
  size_t huecos = 3;
  uint32_t cada = 30, prox = 0;  // sale un trozo cada tantos ms
  bool fuera = false;            // el móvil no está al alcance
  bool cortada = false;
  std::deque<std::string> cola;
  std::string movil;
  size_t mayor = 0;
  void avanza(uint32_t ms) {
    while (ms--) {
      ++t;
      if (!fuera && t >= prox && !cola.empty()) { movil += cola.front(); cola.pop_front(); prox = t + cada; }
    }
  }
  Put put(const uint8_t* p, size_t k) {
    if (cortada) return Put::Gone;
    if (cola.size() >= huecos) return Put::Busy;
    cola.emplace_back((const char*)p, k);
    if (k > mayor) mayor = k;
    return Put::Ok;
  }
  bool manda(BleFlow::Sender& s, const std::string& l, size_t trozo) {
    return s.send((const uint8_t*)l.data(), l.size(), trozo, [&](const uint8_t* p, size_t k) { return put(p, k); },
                  [&] { return t; }, [&] { avanza(2); });
  }
};

int main() {
  std::mt19937 r(7);
  auto linea = [&](size_t k) { std::string s; for (size_t i = 0; i < k; ++i) s += (char)('a' + r() % 26); return s + "\n"; };
  // Como antes: sin mirar si hay hueco
  { Pila p; std::string l = linea(3000); for (size_t i = 0; i < l.size(); i += 244) p.put((const uint8_t*)l.data() + i, std::min<size_t>(244, l.size() - i)); p.avanza(5000); ok(p.movil != l, "sin esperar se pierde"); }
  // Líneas de todos los tamaños, MTU y número de huecos: llega todo y en orden
  for (size_t trozo : {20, 182, 244})
    for (size_t h : {1, 2, 3, 12})
      for (int i = 0; i < 40; ++i) {
        Pila p; p.huecos = h; p.cada = 1 + r() % 15;
        BleFlow::Sender s('\n');
        std::string todo;
        for (int j = 0; j < 4; ++j) { std::string l = linea(r() % 4000); todo += l; ok(p.manda(s, l, trozo), "sale"); }
        p.avanza(20000);
        ok(p.movil == todo, "llega entero");
        ok(p.mayor <= trozo, "trozos que caben");
      }
  // El móvil se aleja: el bucle no se queda parado, y al volver no se mezclan las líneas
  {
    Pila p; BleFlow::Sender s('\n');
    p.fuera = true;
    std::string a = linea(2000), b = linea(500), c = linea(300);
    uint32_t t0 = p.t;
    ok(!p.manda(s, a, 244), "no cabe");
    ok(p.t - t0 <= 1600, "espera corta");
    t0 = p.t;
    for (int i = 0; i < 50; ++i) p.manda(s, b, 244);
    ok(p.t == t0, "después no se espera más");
    p.fuera = false;
    p.avanza(3000);
    ok(p.manda(s, c, 244), "vuelve");
    p.avanza(3000);
    size_t k = p.movil.size();
    ok(k > c.size() && p.movil.substr(k - c.size()) == c && p.movil[k - c.size() - 1] == '\n', "la siguiente llega limpia");
  }
  // Sale muy despacio: hay un tope por línea
  { Pila p; p.cada = 1000; BleFlow::Sender s('\n'); ok(!p.manda(s, linea(4000), 20), "tope"); ok(p.t <= 5100, "tope de tiempo"); }
  // Se desconecta: ni espera ni deja nada pendiente para la conexión siguiente
  { Pila p; p.cortada = true; BleFlow::Sender s('\n'); ok(!p.manda(s, linea(900), 244) && p.t == 0 && !s.broken, "cortada"); }
  // Anillo de entrada: lo que cabe sale igual; lo que no, no pisa lo anterior
  {
    BleFlow::Ring<4608> g; std::string l = linea(4096), s;
    for (int v = 0; v < 5; ++v) { g.put((const uint8_t*)l.data(), l.size()); s.clear(); for (int b; (b = g.get()) >= 0;) s += (char)b; ok(s == l, "anillo"); }
    g.put((const uint8_t*)l.data(), l.size()); g.put((const uint8_t*)l.data(), l.size());
    s.clear(); for (int b; (b = g.get()) >= 0;) s += (char)b;
    ok(s.size() == 4607 && s.substr(0, l.size()) == l, "anillo lleno");
  }
  printf("%d comprobaciones, %d fallos\n", n, mal);
  return mal != 0;
}
