// Quien graba lo que sale por radio y lo repite: ni tiene al nodo transmitiendo ni deja fuera al
// administrador. Programa aportado en la revisión de seguridad de la 0.3.0-beta.1, adaptado a la
// cuenta de aperturas. Lo lanza tools/prueba_admin.py.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../src/admin_link.h"

using namespace AdmLink;
static uint32_t t = 1000000;
static uint8_t K[32];
static int txNode = 0, ran = 0, bad = 0;
static uint32_t counter = 0, stored = 0;  // en la memoria de cada equipo: sobreviven a un apagado
static std::string air;                   // lo último que ha salido de cualquiera de los dos
static const char *A = "EA1AAA-7", *N = "EA1BBB-3";
static void rnd(uint8_t* o, size_t n) { while (n--) *o++ = (uint8_t)rand(); }
static bool sendA(void*, const char*, const char* x) { air = x; return true; }
static bool sendN(void*, const char*, const char* x) { air = x; txNode++; return true; }
static bool key(void*, const char*, uint8_t k[32]) { memcpy(k, K, 32); return true; }
static void run(void*, const char*, const char*, char* r, size_t n) { ran++; snprintf(r, n, "OK"); }
static bool allowed(void*, const char*) { return true; }
static bool fresh(void*, const char*, uint32_t c) { if (c <= stored) return false; stored = c; return true; }
static uint32_t count(void*) { return ++counter; }
static void ev(void*, Client::Event, uint8_t, const char*) {}
static Node node;
static Client cli;
static void boot() { node.begin({nullptr, rnd, sendN, key, run, allowed, fresh}); }
static std::string open() {  // devuelve la apertura grabada
  cli.open(A, N, K, t);
  std::string o = air;
  node.onMessage(A, N, o.c_str(), t);
  cli.onMessage(N, A, air.c_str(), t);
  return o;
}
static void check(bool ok, const char* what, int v) {
  printf("  %s %s (%d)\n", ok ? "bien " : "FALLA", what, v);
  bad += !ok;
}
int main() {
  rnd(K, 32);
  cli.begin({nullptr, rnd, sendA, ev, count});

  // A1: una orden grabada, repetida cada 13 s durante una hora
  boot(); open(); cli.order("status", t);
  std::string last = air;
  node.onMessage(A, N, last.c_str(), t);
  txNode = 0;
  for (int i = 0; i < 277; ++i) { t += 13000; node.onMessage(A, N, last.c_str(), t); }
  check(txNode <= 3, "respuestas a una orden grabada repetida 1 h", txNode);
  check(!node.active(t), "la sesion ha caducado tras esa hora", node.active(t));

  // ... y una apertura grabada, igual
  t += 700000; std::string op = open(); txNode = 0;
  for (int i = 0; i < 277; ++i) { t += 13000; node.onMessage(A, N, op.c_str(), t); }
  check(txNode <= 3, "respuestas a una apertura grabada repetida 1 h", txNode);

  // A3: primera orden 75 s y casi 3 min después de abrir
  for (uint32_t w : {75000u, 175000u}) {
    t += 700000; boot(); open(); t += w; ran = 0;
    cli.order("status", t); node.onMessage(A, N, air.c_str(), t);
    check(ran == 1, "primera orden, segundos tras abrir", (int)(w / 1000));
  }

  // A4: 12 aperturas viejas tras reiniciar el nodo
  std::vector<std::string> rec;
  boot();
  for (int i = 0; i < 12; ++i) { t += 700000; rec.push_back(open()); cli.close(); }
  t += 700000; boot(); txNode = 0;
  for (auto& m : rec) { t += 2000; node.onMessage(A, N, m.c_str(), t); }
  check(!txNode, "respuestas a 12 aperturas viejas", txNode);
  open();
  check(cli.state() == Client::State::Open, "el administrador abre despues de eso", (int)cli.state());

  // ... y 29 en rueda durante 200 minutos, sin reiniciar: entra siempre
  while (rec.size() < 29) { t += 700000; rec.push_back(open()); cli.close(); }
  int dentro = 0;
  for (int v = 0, j = 0; v < 20; ++v) {
    for (int i = 0; i < 100; ++i) { t += 6000; node.onMessage(A, N, rec[j++ % rec.size()].c_str(), t); }
    open();
    for (int i = 0; i < 3; ++i) node.onMessage(A, N, rec[j++ % rec.size()].c_str(), t);  // no lo echan de la espera
    ran = 0; cli.order("status", t); node.onMessage(A, N, air.c_str(), t); dentro += ran; cli.close();
  }
  check(dentro == 20, "de 20 veces, entra con 29 grabaciones en rueda", dentro);
  return bad ? 1 : 0;
}
