// Paquetes hostiles o raros contra el código real que los lee (src/aprs.cpp, src/digi.cpp,
// src/kiss.cpp) y los límites de los ajustes (src/radio_check.h). La lanza tools/prueba_admin.py.
#include <Arduino.h>
#include <initializer_list>
#include "../src/aprs.h"
#include "../src/config.h"
#include "../src/digi.h"
#include "../src/kiss.h"
#include "../src/radio_check.h"

Config cfg;
uint32_t ahora = 1000;
static int fallos = 0, cuenta = 0;
#define OK(c) do { cuenta++; if (!(c)) { fallos++; if (fallos < 20) printf("FALLA linea %d: %s\n", __LINE__, #c); } } while (0)
using namespace Aprs;

static void paquetes() {
  Packet p, q;
  OK(parse("<\xff\x01" "EA1ABC-7>APZCHT,WIDE1-1:!4025.00N/00342.00W>hola", p) && p.src == "EA1ABC-7" && p.dest == "APZCHT" && p.path == "WIDE1-1");
  OK(parse("EA1ABC>APRS:>fin\r\n", p) && p.info == ">fin" && oneLine(p.info));
  // Un salto en medio: el paquete se lee, pero no puede salir como varias líneas
  OK(parse("EA1ABC>APRS:>uno\r\nEA9XXX>APRS:>falso\r\n#filter m/500", p) && !oneLine(p.info));
  OK(!oneLine(String(std::string("a\0b", 3))) && !oneLine("a\nb") && !oneLine("a\rb") && oneLine("a\tb"));
  // Cabecera con lo que no puede llevar
  for (const char* s : {"EA1\nABC>APRS:>x", "EA1ABC>AP\rRS:>x", "EA1 ABC>APRS:>x", "EA1ABC>APRS,WIDE\n1-1:>x", "EA1\xc3\x91>APRS:>x", ">APRS:>x", "EA1ABC:>x", "EA1ABCDEFG>APRS:>x"}) OK(!parse(s, p));
  // Terceros: un nivel, y el de dentro es quien escribe
  OK(parse("EA5IG>APZCHT,WIDE1-1:}EA7XX>APRS,TCPIP,EA5IG*::EA1ABC-7 :hola{12", p) && unwrap(p, q) && q.src == "EA7XX" && q.info == ":EA1ABC-7 :hola{12");
  Msg m; OK(parseMessage(q, m) && m.to == "EA1ABC-7" && m.text == "hola" && m.id == "12"); OK(!parseMessage(p, m));
  OK(parse("EA5IG>APZCHT:}EA7XX>APRS:}EA8YY>APRS:>x", p) && !unwrap(p, q)); OK(parse("EA5IG>APZCHT:}basura", p) && !unwrap(p, q));
  OK(noCall("NOCALL") && noCall("n0call-7") && !noCall("NOCALLS") && !noCall("EA1ABC"));
  // Posiciones imposibles
  double la, lo;
  OK(decodePosition("!4025.00N/00342.00W>", la, lo) && fabs(la - 40.41667) < 1e-4 && fabs(lo + 3.7) < 1e-4);
  for (const char* s : {"!9900.00N/00342.00W>", "!4025.00N/19900.00W>", "=9099.99S/00000.00E>", "!4025.00N/18099.00E>"}) OK(!decodePosition(s, la, lo));
  // Humedad: 100 % es h00, y casi nada, h01
  OK(weather(40, -3, true, 20, true, 100, false, 0).indexOf("h00") > 0);
  OK(weather(40, -3, true, 20, true, 99.6f, false, 0).indexOf("h00") > 0);
  OK(weather(40, -3, true, 20, true, 0, false, 0).indexOf("h01") > 0);
  OK(weather(40, -3, true, 20, true, 55, false, 0).indexOf("h55") > 0);
  // Duplicados: el destino cuenta (una emergencia Mic-E tras una baliza en el mismo sitio)
  Packet a, b; parse("EA1ABC>T0PSUV:`abc", a); parse("EA1ABC>00PSUV:`abc", b); OK(dupeHash(a) != dupeHash(b));
  parse("ea1abc>T0PSUV,WIDE1-1:`abc", b); OK(dupeHash(a) == dupeHash(b));
}

static void digi() {
  Packet p, o;
  parse("EA1ABC>APRS,WIDE1-1:>x", p); OK(Digi::process(p, "EA5DG", o) && o.path == "EA5DG,WIDE1*");
  parse("NOCALL-7>APRS,WIDE1-1:>x", p); OK(!Digi::process(p, "EA5DG", o));
  strcpy(cfg.digi.block, "EA1ABC"); parse("EA1ABC>APRS,WIDE1-1:>x", p); OK(!Digi::process(p, "EA5DG", o));
  OK(Digi::processSos(p, "EA5DG", o)); cfg.digi.block[0] = 0;
  // SOS: 3 cada 10 min por estación, y uno no gasta los de otro
  int n = 0; for (int i = 0; i < 50; ++i) { ahora += 5000; n += Digi::sosFresh("EA1ABC"); } OK(n == 3); OK(Digi::sosFresh("EA2XYZ"));
  ahora += 600000; OK(Digi::sosFresh("ea1abc"));
  // Muchos indicativos distintos: la tabla no se rompe
  for (int i = 0; i < 1000; ++i) { ahora += 100; Digi::sosFresh(String("X") + String(i)); }
}

static void basura() {
  srand(7);
  const char* base[] = {"EA1ABC-7>APZCHT,WIDE1-1:!4025.00N/00342.00W>hola", "EA1ABC>T0PSUV,WIDE1-1:`abc!{>/x", "EA5IG>APZCHT:}EA7XX>APRS,TCPIP*::EA1ABC-7 :hola{12"};
  for (int i = 0; i < 150000; ++i) {
    std::string s = base[i % 3];
    for (int k = rand() % 6; k >= 0; --k) {
      size_t at = rand() % s.size();
      if (rand() % 3 == 0) s.erase(at, 1 + rand() % 4); else if (rand() % 2) s.insert(at, 1, (char)rand()); else s[at] = (char)rand();
      if (s.empty()) s = "x";
    }
    Packet p, q, o; double la, lo; Msg m; uint8_t ax[340]; size_t n;
    if (!parse(String(s), p)) continue;
    if (positionOf(p, la, lo)) OK(la >= -90 && la <= 90 && lo >= -180 && lo <= 180);
    parseMessage(p, m); isEmergency(p); if (unwrap(p, q)) { OK(q.src.length() <= 9); parseMessage(q, m); }
    Digi::process(p, "EA5DG", o); Digi::processSos(p, "EA5DG", o);
    if (Kiss::toAx25(p, ax, sizeof(ax), n)) { OK(n <= sizeof(ax)); OK(Kiss::fromAx25(ax, n, q) && q.info == p.info); }
  }
}

static void ajustes() {
  using namespace RadioCheck;
  auto mal = [](float f, float bw, int sf, int cr) { return settings(f, bw, sf, cr) != Bad::No; };
  OK(!mal(433.775f, 125, 12, 5) && !mal(434.855f, 125, 9, 7) && !mal(868.2f, 125, 12, 5) && !mal(439.9125f, 20.8f, 8, 5));
  OK(!mal(2427, 812.5f, 12, 5) && !mal(2427, 812, 12, 5) && !mal(2445, 1625, 10, 6) && !mal(2445, 203, 7, 5) && !mal(433.775f, 41.67f, 10, 5));
  OK(mal(0, 125, 12, 5) && mal(43.775f, 125, 12, 5) && mal(NAN, 125, 12, 5) && mal(4337.75f, 125, 12, 5) && mal(433775, 125, 12, 5));
  OK(mal(433.775f, 0, 12, 5) && mal(433.775f, 130, 12, 5) && mal(433.775f, NAN, 12, 5) && mal(433.775f, 812.5f, 12, 5));
  OK(mal(433.775f, 125, 0, 5) && mal(433.775f, 125, 13, 5) && mal(433.775f, 125, 268, 5) && mal(433.775f, 125, 12, 0) && mal(433.775f, 125, 12, 9));
  // Por radio, más estrecho
  OK(order(433.775f, 125, 12, 5) == Bad::No && order(868.2f, 125, 12, 5) == Bad::Freq && order(433.775f, 41.7f, 12, 5) == Bad::Slow);
  OK(order(433.775f, 20.8f, 7, 5) == Bad::Bw && order(433.775f, 125, 6, 5) == Bad::SfCr && order(2427, 125, 9, 5) == Bad::Bw);
  OK(hamBand(145) != hamBand(433) && hamBand(433) == hamBand(439) && hamBand(433) != hamBand(915));
  // Intervalos: 0, vacío, enorme, y lo que ya estuviera mal guardado
  OK(seconds(0, 1800, 600) == 1800 && seconds(86400, 1800, 600) == 43200 && seconds(1, 1800, 600) == 600 && seconds(-5, 1800, 600) == 1800);
  OK(seconds(0, 0, 600) == 600 && seconds(1000000, 0, 60) == 43200 && seconds(900, 60, 60) == 900 && seconds(0, 65535, 60) == 43200);
}

int main() {
  paquetes(); digi(); basura(); ajustes();
  printf("%d comprobaciones, %d fallos\n", cuenta, fallos);
  return fallos ? 1 : 0;
}
