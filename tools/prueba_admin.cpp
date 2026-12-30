// Prueba en el PC de la administración por radio con el código real del firmware (src/crypto.cpp y
// src/admin_link.cpp). La compila y la lanza tools/prueba_admin.py.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "../src/admin_link.h"
#include "../src/crypto.h"

using namespace AdmLink;
static int fallos = 0, cuenta = 0;
#define OK(c) do { cuenta++; if (!(c)) { fallos++; printf("FALLA linea %d: %s\n", __LINE__, #c); } } while (0)

static std::string hex(const uint8_t* p, size_t n) {
  std::string s; char b[3];
  for (size_t i = 0; i < n; ++i) { snprintf(b, 3, "%02x", p[i]); s += b; }
  return s;
}
static std::vector<uint8_t> un(const char* h) {
  std::vector<uint8_t> v;
  for (; *h; h += 2) { char b[3] = {h[0], h[1], 0}; v.push_back((uint8_t)strtol(b, 0, 16)); }
  return v;
}

static void criptografia() {
  uint8_t o[32];
  { Crypto::Sha256 s; s.add("abc", 3); s.end(o); }
  OK(hex(o, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  { Crypto::Sha256 s; s.end(o); }
  OK(hex(o, 32) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  { const char* m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"; Crypto::Sha256 s; s.add(m, 56); s.end(o); }
  OK(hex(o, 32) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  { Crypto::Sha256 s; for (int i = 0; i < 1000000; ++i) s.add("a", 1); s.end(o); }
  OK(hex(o, 32) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  // RFC 4231, casos 1, 2 y 6 (clave más larga que el bloque)
  { auto k = un("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"); Crypto::Hmac m(k.data(), 20); m.add("Hi There", 8); m.end(o); }
  OK(hex(o, 32) == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
  { Crypto::Hmac m((const uint8_t*)"Jefe", 4); m.add("what do ya want for nothing?", 28); m.end(o); }
  OK(hex(o, 32) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  { std::vector<uint8_t> k(131, 0xaa); Crypto::Hmac m(k.data(), 131); const char* t = "Test Using Larger Than Block-Size Key - Hash Key First"; m.add(t, strlen(t)); m.end(o); }
  OK(hex(o, 32) == "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
  // RFC 7748, 5.2 (con las 1000 vueltas); las claves públicas de abajo, contrastadas con OpenSSL
  { auto n = un("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4"), p = un("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c"); OK(Crypto::x25519(o, n.data(), p.data())); }
  OK(hex(o, 32) == "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552");
  { auto n = un("4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d"), p = un("e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493"); OK(Crypto::x25519(o, n.data(), p.data())); }
  OK(hex(o, 32) == "95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957");
  { uint8_t k[32] = {9}, u[32] = {9}, r[32];
    for (int i = 0; i < 1000; ++i) { Crypto::x25519(r, k, u); memcpy(u, k, 32); memcpy(k, r, 32); if (!i) OK(hex(k, 32) == "422c8e7a6227d7bca1350b3e2bb7279f7897b87bb6854b783c60e80311ae3079"); }
    OK(hex(k, 32) == "684cf59ba83309552800ef566f2f4d3c1c3887c49360e3875f2eb94d99532c51"); }
  auto a = un("77076d0a7318a57d3c16c17251b26645df4c2f92ebc0992ac177fba51db92c2a"), b = un("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
  uint8_t A[32], B[32], s1[32], s2[32];
  Crypto::x25519Public(A, a.data()); Crypto::x25519Public(B, b.data());
  OK(hex(A, 32) == "f8a9535a2d2ff605e8e144d54f4ef5c62313a2055dbb21fddd3fd9c299eb015d");
  OK(hex(B, 32) == "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
  Crypto::x25519(s1, a.data(), B); Crypto::x25519(s2, b.data(), A);
  OK(!memcmp(s1, s2, 32));
  uint8_t cero[32] = {0}, uno[32] = {1};
  OK(!Crypto::x25519(o, a.data(), cero));
  OK(!Crypto::x25519(o, a.data(), uno));
  // base64: ida y vuelta, y una sola escritura válida
  for (size_t n : {8, 16, 32}) {
    uint8_t x[32], y[32]; char t[48];
    for (int v = 0; v < 200; ++v) { for (size_t i = 0; i < n; ++i) x[i] = (uint8_t)rand(); Crypto::b64Encode(x, n, t);
      OK(strlen(t) == Crypto::b64Len(n) && Crypto::b64Decode(t, strlen(t), y, n) && !memcmp(x, y, n)); }
    t[strlen(t) - 1] = '_'; OK(!Crypto::b64Decode(t, strlen(t), y, n));
  }
}

// ---------------------------------------------------------------- dos equipos y un atacante
struct Msg { std::string from, to, text; };
static std::vector<Msg> aire;
static uint32_t ahora = 1000;
static uint64_t semilla = 88172645463325252ull;
static void azar(uint8_t* o, size_t n) { while (n--) { semilla ^= semilla << 13; semilla ^= semilla >> 7; semilla ^= semilla << 17; *o++ = (uint8_t)(semilla >> 24); } }

struct Equipo {
  std::string call; uint8_t priv[32], pub[32]; Node nodo; Client cli;
  struct Peer { std::string call; uint8_t pub[32]; uint32_t cuenta = 0; }; std::vector<Peer> admins;
  std::vector<std::string> hechas, eventos; bool permite = true, mudo = false; uint32_t aperturas = 0;
  explicit Equipo(const char* c) : call(c) {
    azar(priv, 32); Crypto::x25519Public(pub, priv);
    enciende();
    Client::Hooks k = {this, azar, manda, evento, cuenta_}; cli.begin(k);
  }
  void enciende() { Node::Hooks h = {this, azar, manda, clave, corre, vale, nueva}; nodo.begin(h); }
  Peer* busca(const char* de) { for (auto& p : admins) if (p.call == de) return &p; return nullptr; }
  static bool vale(void* c, const char* de) { Equipo* e = (Equipo*)c; return e->permite && e->busca(de); }
  static bool nueva(void* c, const char* de, uint32_t n) { Peer* p = ((Equipo*)c)->busca(de); if (!p || n <= p->cuenta) return false; p->cuenta = n; return true; }
  static uint32_t cuenta_(void* c) { return ++((Equipo*)c)->aperturas; }
  static bool manda(void* c, const char* to, const char* t) {
    Equipo* e = (Equipo*)c; if (e->mudo) return false;
    OK(strlen(t) <= 67); aire.push_back({e->call, to, t}); return true;
  }
  static bool clave(void* c, const char* de, uint8_t k[32]) {
    Equipo* e = (Equipo*)c; if (!e->permite) return false;
    for (auto& p : e->admins) if (p.call == de) return deriveKey(k, e->priv, p.pub, p.pub, e->pub);
    return false;
  }
  static void corre(void* c, const char* de, const char* o, char* r, size_t n) { Equipo* e = (Equipo*)c; e->hechas.push_back(o); snprintf(r, n, "hecho %s", o); (void)de; }
  static void evento(void* c, Client::Event ev, uint8_t n, const char* t) { ((Equipo*)c)->eventos.push_back(std::to_string((int)ev) + ":" + std::to_string(n) + ":" + t); }
  bool abre(Equipo& n) { uint8_t k[32]; deriveKey(k, priv, n.pub, pub, n.pub); return cli.open(call.c_str(), n.call.c_str(), k, ahora); }
  void recibe(const Msg& m) { if (m.to != call) return; nodo.onMessage(m.from.c_str(), call.c_str(), m.text.c_str(), ahora); cli.onMessage(m.from.c_str(), call.c_str(), m.text.c_str(), ahora); }
};
static Msg saca() { if (aire.empty()) { OK(!"no hay nada en el aire"); return {}; } Msg m = aire.front(); aire.erase(aire.begin()); return m; }
static void entrega(Equipo& a, Equipo& b) { while (!aire.empty()) { Msg m = saca(); a.recibe(m); b.recibe(m); } }

static void normal() {
  Equipo a("EA5JSQ-7"), n("EA5JSQ-10"); n.admins.push_back({a.call, {}}); memcpy(n.admins[0].pub, a.pub, 32);
  OK(a.abre(n)); Msg m = saca(); printf("  %s\n", m.text.c_str()); OK(m.text.size() == 55); n.recibe(m);
  m = saca(); printf("  %s\n", m.text.c_str()); OK(m.text.size() == 57); a.recibe(m);
  OK(a.cli.state() == Client::State::Open && a.eventos.back() == "0:0:");
  OK(!n.nodo.active(ahora));  // hasta la primera orden no hay sesión
  OK(a.cli.order("set power 10", ahora)); OK(!a.cli.order("otra", ahora));
  m = saca(); printf("  %s\n", m.text.c_str()); n.recibe(m); m = saca(); printf("  %s\n", m.text.c_str()); a.recibe(m);
  OK(a.eventos.back() == "2:1:hecho set power 10"); OK(n.hechas.size() == 1 && n.nodo.active(ahora));
  std::string larga(43, 'x'); OK(a.cli.order(larga.c_str(), ahora)); entrega(a, n); OK(n.hechas.back() == larga);
  OK(!a.cli.order((larga + "y").c_str(), ahora)); OK(!a.cli.order("con {llave", ahora)); OK(!a.cli.order("con \xc3\xb1", ahora));
  OK(a.cli.order("lleva SIG dentro SIG x", ahora)); entrega(a, n); OK(n.hechas.back() == "lleva SIG dentro SIG x");
  for (int i = 4; i <= 99; ++i) { OK(a.cli.order("beacon", ahora)); entrega(a, n); ahora += 5000; }
  OK(n.hechas.size() == 99); OK(!a.cli.order("beacon", ahora));
  OK(a.abre(n)); entrega(a, n); OK(a.cli.order("beacon", ahora)); entrega(a, n); OK(n.hechas.size() == 100);
  ahora += IDLE_MS; a.cli.tick(ahora); OK(a.eventos.back() == "4:0:"); OK(!n.nodo.active(ahora));
  // sin permiso, o sin ser administrador: silencio
  n.permite = false; a.abre(n); entrega(a, n); OK(a.cli.state() == Client::State::Opening && n.hechas.size() == 100); a.cli.close(); n.permite = true;
  Equipo x("EA1XXX-7"); x.abre(n); entrega(x, n); OK(x.cli.state() == Client::State::Opening);
  // el nodo no puede mandar al administrador con la misma clave
  n.cli.close(); OK(n.abre(a)); entrega(a, n); OK(n.cli.state() == Client::State::Opening && a.hechas.empty());
}

static void perdidas() {
  Equipo a("EA5JSQ-7"), n("EA5JSQ-10"); n.admins.push_back({a.call, {}}); memcpy(n.admins[0].pub, a.pub, 32);
  a.abre(n); Msg ap = saca(); n.recibe(ap); saca();      // se pierde «sesion abierta»
  ahora += 3000; n.recibe(ap); OK(aire.empty());         // eco de un digi: no se contesta
  ahora += RETRY_MS; a.cli.tick(ahora); entrega(a, n); OK(a.cli.state() == Client::State::Open);
  a.cli.order("reboot", ahora); Msg o = saca(); n.recibe(o); saca();  // se pierde la respuesta
  ahora += 4000; n.recibe(o); OK(aire.empty());
  ahora += RETRY_MS; a.cli.tick(ahora); entrega(a, n);
  OK(n.hechas.size() == 1 && a.eventos.back() == "2:1:hecho reboot");
  a.cli.order("x", ahora); aire.clear();                  // no llega nunca
  for (int i = 0; i < 4; ++i) { ahora += RETRY_MS; a.cli.tick(ahora); } OK(aire.size() == 3); aire.clear();
  OK(a.eventos.back() == "3:2:" && a.cli.state() == Client::State::Closed);
  a.abre(n); aire.clear(); for (int i = 0; i < 4; ++i) { ahora += RETRY_MS; a.cli.tick(ahora); }
  OK(a.eventos.back() == "1:0:"); aire.clear();
}

static void atacante() {
  Equipo a("EA5JSQ-7"), n("EA5JSQ-10"), n2("EA5JSQ-12");
  for (Equipo* e : {&n, &n2}) { e->admins.push_back({a.call, {}}); memcpy(e->admins[0].pub, a.pub, 32); }
  std::vector<Msg> grabado;
  auto graba = [&]() { while (!aire.empty()) { Msg m = saca(); grabado.push_back(m); a.recibe(m); n.recibe(m); } };
  a.abre(n); graba(); a.cli.order("set power 10", ahora); graba(); a.cli.order("ok", ahora); graba();
  size_t h = n.hechas.size(); OK(h == 2);
  // 1. repetir todo lo grabado, ahora mismo y a otro nodo
  ahora += 20000; for (auto& m : grabado) n.recibe(m); aire.clear(); OK(n.hechas.size() == h);
  for (auto m : grabado) { if (m.to == n.call) m.to = n2.call; n2.recibe(m); } OK(n2.hechas.empty() && aire.empty());
  // ... la sesión sigue viva para su dueño
  a.cli.order("beacon", ahora); graba(); OK(n.hechas.size() == ++h);
  // 2. en otra sesión, y cuando ya ha caducado
  a.abre(n); graba(); a.cli.order("status", ahora); graba(); OK(n.hechas.size() == ++h);
  for (auto& m : grabado) n.recibe(m); aire.clear(); OK(n.hechas.size() == h);
  ahora += IDLE_MS + 1; for (auto& m : grabado) n.recibe(m); OK(n.hechas.size() == h); OK(aire.empty());
  // 3. tras reiniciar el nodo se acuerda de la cuenta: a una apertura grabada ni contesta
  n.enciende();
  for (auto& m : grabado) n.recibe(m); OK(n.hechas.size() == h); OK(aire.empty());
  // 4. tocar cualquier letra de una orden buena
  a.cli.close(); ahora += 700000; a.abre(n); graba(); a.cli.order("set power 10", ahora); Msg o = saca();
  for (size_t i = 0; i < o.text.size(); ++i) for (int b = 0; b < 7; ++b) { Msg m = o; m.text[i] ^= 1 << b; if (m.text[i]) n.recibe(m); }
  OK(n.hechas.size() == h && aire.empty());
  { Msg m = o; m.from = "EA1XXX-7"; n.recibe(m); m = o; m.text += "A"; n.recibe(m); m.text = o.text.substr(0, o.text.size() - 1); n.recibe(m); m.text = "ADM 1 set power 10 SIG "; n.recibe(m); m.text = "ADM 01" + o.text.substr(5); n.recibe(m); }
  OK(n.hechas.size() == h); n.recibe(o); OK(n.hechas.size() == ++h); graba();
  // 5. un montón de firmas malas no echa al dueño
  for (int i = 0; i < 20000; ++i) { uint8_t r[8]; char t[16]; azar(r, 8); Crypto::b64Encode(r, 8, t); n.recibe({a.call, n.call, std::string("ADM 2 reboot SIG ") + t}); }
  OK(n.hechas.size() == h && aire.empty()); a.cli.order("beacon", ahora); graba(); OK(n.hechas.size() == ++h);
  // 6. aperturas grabadas a mitad de sesión, o entre la apertura y la primera orden: no estorban
  for (auto& m : grabado) n.recibe(m); aire.clear(); a.cli.order("beacon", ahora); graba(); OK(n.hechas.size() == ++h);
  a.abre(n); graba(); for (auto& m : grabado) n.recibe(m); aire.clear(); a.cli.order("beacon", ahora); graba(); OK(n.hechas.size() == ++h);
  // 7. guardarse una orden, tapando que llegue, y soltarla después de otra más nueva o en otra sesión
  a.cli.order("digi off", ahora); Msg tapada = saca(); ahora += RETRY_MS; a.cli.tick(ahora); graba(); OK(n.hechas.back() == "digi off"); h = n.hechas.size();
  a.cli.order("digi on", ahora); graba(); h++; ahora += 20000; n.recibe(tapada); OK(n.hechas.size() == h && n.hechas.back() == "digi on");
  // 8. respuestas falsas o viejas al administrador
  a.cli.order("status", ahora); Msg q = saca(); size_t ev = a.eventos.size();
  for (auto& m : grabado) a.recibe(m); a.recibe({n.call, a.call, "ADM R9 todo bien SIG AAAAAAAAAAA"}); OK(a.eventos.size() == ev);
  n.recibe(q); graba(); OK(a.eventos.size() == ev + 1);
  // 9. la firma no vale en la otra dirección ni como otro tipo de mensaje
  { Msg r = grabado.back(); OK(r.from == n.call); h = n.hechas.size(); std::swap(r.from, r.to); n.recibe(r); r.text.erase(4, 1); n.recibe(r); OK(n.hechas.size() == h); }
  // 10. aperturas buenas sin parar (clave robada no, pero sí un equipo estropeado): tope de respuestas
  aire.clear(); int resp = 0; for (int i = 0; i < 100; ++i) { ahora += 1000; a.abre(n); Msg m = saca(); n.recibe(m); resp += (int)aire.size(); aire.clear(); } OK(resp <= OPENS_MAX);
  // 11. basura
  for (int i = 0; i < 50000; ++i) { std::string s = "ADM "; int l = rand() % 70; for (int j = 0; j < l; ++j) s += (char)(1 + rand() % 255); if (i % 3 == 0) s += " SIG "; if (i % 5 == 0) s += "AAAAAAAAAAA"; h = n.hechas.size(); n.recibe({a.call, n.call, s}); a.recibe({n.call, a.call, s}); OK(n.hechas.size() == h); }
}

// Quitar a un administrador (o apagar la administración) corta lo que tuviera abierto
static void revocacion() {
  Equipo a("EA5JSQ-7"), b("EA5KGJ-7"), n("EA5JSQ-10");
  for (Equipo* e : {&a, &b}) { n.admins.push_back({e->call, {}}); memcpy(n.admins.back().pub, e->pub, 32); }
  a.abre(n); entrega(a, n); a.cli.order("status", ahora); entrega(a, n); OK(n.hechas.size() == 1);
  auto quita = [&](const std::string& c) { for (size_t i = 0; i < n.admins.size(); ++i) if (n.admins[i].call == c) n.admins.erase(n.admins.begin() + i); };
  quita(a.call);
  a.cli.order("reboot", ahora); Msg o = saca(); n.recibe(o); OK(n.hechas.size() == 1 && aire.empty() && !n.nodo.active(ahora));
  // sesión abierta y aún sin estrenar
  b.abre(n); entrega(b, n); OK(b.cli.state() == Client::State::Open); quita(b.call);
  b.cli.order("reboot", ahora); entrega(b, n); OK(n.hechas.size() == 1 && aire.empty());
  // vuelve con otra clave: la sesión de la vieja se cierra a mano (Admin::closeNode) y no resucita
  n.admins.push_back({a.call, {}}); memcpy(n.admins.back().pub, a.pub, 32); n.nodo.close();
  a.cli.close(); a.abre(n); entrega(a, n); a.cli.order("status", ahora); entrega(a, n); OK(n.hechas.size() == 2);
  n.nodo.close(); a.cli.order("reboot", ahora); entrega(a, n); OK(n.hechas.size() == 2);
  // apagada a mitad de sesión
  a.cli.close(); a.abre(n); entrega(a, n); a.cli.order("status", ahora); entrega(a, n); OK(n.hechas.size() == 3);
  n.permite = false; a.cli.order("reboot", ahora); entrega(a, n); OK(n.hechas.size() == 3); n.permite = true;
}

// Ejemplo fijo para quien quiera hacer un equipo compatible (doc/admin-radio.md)
static void ejemplo() {
  uint8_t a[32], n[32], A[32], N[32], k[32], k2[32];
  for (int i = 0; i < 32; ++i) { a[i] = (uint8_t)i; n[i] = (uint8_t)(0x40 + i); }
  Crypto::x25519Public(A, a); Crypto::x25519Public(N, n);
  OK(deriveKey(k, a, N, A, N) && deriveKey(k2, n, A, A, N) && !memcmp(k, k2, 32));
  char t[48]; Crypto::b64Encode(A, 32, t); OK(!strcmp(t, "j0DFrbaPJWJK5bIU6nZ6bslNgp09e14a0bpvPiE4KF8")); OK(hex(k, 32) == "e8be17ce0fbd9e1386570debe7d01078daa5098d3ccbe357a2e635ac7aa3640d"); printf("  publica administrador %s\n", t); Crypto::b64Encode(N, 32, t); printf("  publica nodo          %s\n  secreto comun         %s\n", t, hex(k, 32).c_str());
}

int main() {
  criptografia(); normal(); perdidas(); atacante(); revocacion(); ejemplo();
  printf("%d comprobaciones, %d fallos\n", cuenta, fallos);
  return fallos ? 1 : 0;
}
