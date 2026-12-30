// Claves en dos copias (src/vault_core.h): se corta la corriente en cada byte de cada escritura, y
// también durante el arreglo del arranque siguiente. La lanza tools/prueba_admin.py.
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include "../src/vault_core.h"

static int fallos = 0, cuenta = 0;
#define OK(c) do { cuenta++; if (!(c)) { fallos++; if (fallos < 20) printf("FALLA linea %d: %s\n", __LINE__, #c); } } while (0)
typedef VaultCore::Record Rec;

// Memoria flash: antes de escribir se borra la página entera a 0xFF
struct Flash {
  unsigned char m[2][sizeof(Rec)];
  bool hay[2];
  long corte = -1;  // operaciones que quedan hasta el corte (-1 = nunca)
  bool muerta = false;
  Flash() { memset(m, 0xFF, sizeof(m)); hay[0] = hay[1] = false; }
  bool paso() { if (muerta) return false; if (corte == 0) { muerta = true; return false; } if (corte > 0) corte--; return true; }
  bool read(int c, Rec& r) { if (muerta || !hay[c]) return false; memcpy(&r, m[c], sizeof(r)); return true; }
  bool write(int c, const Rec& r) {
    if (!paso()) return false;
    memset(m[c], 0xFF, sizeof(m[c])); hay[c] = true;
    for (size_t i = 0; i < sizeof(Rec); ++i) { if (!paso()) return false; m[c][i] = ((const unsigned char*)&r)[i]; }
    return true;
  }
  void enciende() { muerta = false; corte = -1; }
};

int main() {
  static Rec v, w, x;
  Flash f;
  OK(VaultCore::load(f, w) == VaultCore::Load::Empty);
  for (size_t i = 0; i < 32; ++i) v.d.priv[i] = (unsigned char)(i * 7);
  v.d.pin = 111111;
  OK(VaultCore::save(f, v)); OK(VaultCore::load(f, w) == VaultCore::Load::Ok && w.d.pin == 111111);
  const long pasos = 2 * (long)(sizeof(Rec) + 1);
  for (long c = 0; c <= pasos; ++c) {
    Flash g = f; Rec n = v; n.d.pin = 222222; g.corte = c;
    bool ok = VaultCore::save(g, n);
    OK(ok == (c >= pasos / 2)); g.enciende();  // con la primera entera ya está guardado
    // otro corte mientras se arregla, en unos cuantos puntos
    for (long c2 : {0L, 1L, 40L, (long)sizeof(Rec) / 2, (long)sizeof(Rec), -1L}) {
      Flash h = g; h.corte = c2; VaultCore::load(h, w); h.enciende();
      OK(VaultCore::load(h, w) == VaultCore::Load::Ok);
      OK(w.d.pin == 111111 || w.d.pin == 222222); OK(!memcmp(w.d.priv, v.d.priv, 32));
      if (c > pasos / 2) OK(w.d.pin == 222222);  // la primera copia ya estaba entera
      OK(h.read(0, x) && VaultCore::valid(x) && h.read(1, x) && VaultCore::valid(x));  // quedan las dos
    }
  }
  // un byte estropeado en una copia: vale la otra y se rehace. En las dos: dañado, no «vacío»
  for (size_t i = 0; i < sizeof(Rec); ++i) {
    Flash g = f; g.m[0][i] ^= 0x10; OK(VaultCore::load(g, w) == VaultCore::Load::Ok && w.d.pin == 111111); OK(!memcmp(g.m[0], g.m[1], sizeof(Rec)));
    g = f; g.m[1][i] ^= 0x10; OK(VaultCore::load(g, w) == VaultCore::Load::Ok); OK(!memcmp(g.m[0], g.m[1], sizeof(Rec)));
    g = f; g.m[0][i] ^= 0x10; g.m[1][i] ^= 0x01; OK(VaultCore::load(g, w) == VaultCore::Load::Damaged);
  }
  { Flash g = f; g.hay[0] = false; OK(VaultCore::load(g, w) == VaultCore::Load::Ok && g.hay[0]); }  // ESP32: la web borra la NVS
  // Registro 1 (0.3.0-beta.1), sin las cuentas: se lee sin perder nada, y roto no cuela
  {
    static Rec o; o = v; memset(&o.d.adminSeq, 0xFF, sizeof(o.d) - VaultCore::DATA1);
    o.magic = VaultCore::MAGIC1; o.crc = VaultCore::crcOf(o, VaultCore::DATA1);
    Flash g; g.write(0, o); g.write(1, o);
    OK(VaultCore::ours(o) && VaultCore::load(g, w) == VaultCore::Load::Ok);
    OK(w.d.pin == 111111 && !memcmp(w.d.priv, v.d.priv, 32) && !w.d.openSeq && !w.d.adminSeq[0] && !w.d.adminSeq[3]);
    w.d.openSeq = 32; OK(VaultCore::save(g, w)); OK(VaultCore::load(g, x) == VaultCore::Load::Ok && x.d.openSeq == 32 && x.magic == VaultCore::MAGIC);
    g.write(0, o); g.write(1, o); g.m[0][20] ^= 1; g.m[1][20] ^= 1; OK(VaultCore::load(g, w) == VaultCore::Load::Damaged);
  }
  printf("%d comprobaciones, %d fallos (registro de %d bytes)\n", cuenta, fallos, (int)sizeof(Rec));
  return fallos ? 1 : 0;
}
