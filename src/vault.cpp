// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "vault.h"
#include "crypto.h"
#include "platform.h"
#if defined(CHIRP_ESP32)
#include <LittleFS.h>
#include <Preferences.h>
#include <bootloader_random.h>
#include <esp_bt.h>
#include <esp_random.h>
#include <esp_wifi.h>
#else
#include <flash/flash_nrf5x.h>
#include <nrf_sdm.h>
#include <nrf_soc.h>
#endif

namespace Vault {

typedef VaultCore::Record Record;
static Record rec;
static bool isDamaged = false;
static uint8_t pub[32];

// ------------------------------------------------------------ dónde van las copias
#if defined(CHIRP_ESP32)
// Una en la NVS y otra en LittleFS: grabar el .factory.bin desde la web borra la NVS, y la
// actualización limpia formatea LittleFS, pero nunca las dos a la vez
struct Io {
  bool read(int c, Record& r) {
    if (c == 0) {
      Preferences p;
      if (!p.begin("chirpkeys", true)) return false;
      size_t n = p.getBytesLength("k");
      bool any = n > 0;
      if (n != sizeof(r) || p.getBytes("k", &r, sizeof(r)) != sizeof(r)) memset(&r, 0, sizeof(r));
      p.end();
      return any;
    }
    if (!LittleFS.exists("/claves.bin")) return false;
    File f = LittleFS.open("/claves.bin", "r");
    if (!f || f.read((uint8_t*)&r, sizeof(r)) != sizeof(r)) memset(&r, 0, sizeof(r));
    f.close();
    return true;
  }
  bool write(int c, const Record& r) {
    if (c == 0) {
      Preferences p;
      if (!p.begin("chirpkeys", false)) return false;
      bool ok = p.putBytes("k", &r, sizeof(r)) == sizeof(r);
      p.end();
      return ok;
    }
    File f = LittleFS.open("/claves.bin", "w");
    if (!f) return false;
    bool ok = f.write((const uint8_t*)&r, sizeof(r)) == sizeof(r);
    f.close();
    return ok;
  }
};
#else
// Dos páginas propias, bajo la copia de la configuración (backup.cpp, 0xEC000) y fuera de LittleFS
static const uint32_t PAGES[2] = {0xEB000, 0xEA000};
extern "C" uint32_t __etext[];
struct Io {
  static bool room() { return (uint32_t)__etext + 0x8000 < PAGES[1]; }
  bool read(int c, Record& r) {
    if (!room()) return false;
    memcpy(&r, (const void*)PAGES[c], sizeof(r));
    // Restos de otro firmware (o nada): como si no existiera. Con solo la marca, o solo el CRC,
    // sí era nuestra y está dañada
    return r.magic == VaultCore::MAGIC || r.crc == VaultCore::crcOf(r);
  }
  bool write(int c, const Record& r) {
    if (!room()) return false;
    flash_nrf5x_write(PAGES[c], &r, sizeof(r));
    flash_nrf5x_flush();
    return true;  // VaultCore lo vuelve a leer y lo compara
  }
};
#endif
static Io io;

// ------------------------------------------------------------ azar
static uint8_t seed[32];
static uint32_t drawn = 0;

static void hwRandom(uint8_t* p, size_t n) {
#if defined(CHIRP_ESP32)
  esp_fill_random(p, n);
#else
  uint8_t sd = 0;
  sd_softdevice_is_enabled(&sd);
  if (sd) {
    while (n) {
      uint8_t k = n > 16 ? 16 : n;
      if (sd_rand_application_vector_get(p, k) == NRF_SUCCESS) {
        p += k;
        n -= k;
      } else {
        delay(1);  // la reserva se rellena sola
      }
    }
    return;
  }
  NRF_RNG->CONFIG = RNG_CONFIG_DERCEN_Enabled;
  NRF_RNG->TASKS_START = 1;
  while (n--) {
    NRF_RNG->EVENTS_VALRDY = 0;
    while (!NRF_RNG->EVENTS_VALRDY) {}
    *p++ = NRF_RNG->VALUE;
  }
  NRF_RNG->TASKS_STOP = 1;
#endif
}

void random(uint8_t* out, size_t n) {
  while (n) {
    uint8_t hw[16], h[32];
    hwRandom(hw, sizeof(hw));
    drawn++;
    Crypto::Sha256 s;
    s.add(seed, sizeof(seed));
    s.add(&drawn, sizeof(drawn));
    s.add(hw, sizeof(hw));
    s.end(h);
    size_t k = n > 32 ? 32 : n;
    memcpy(out, h, k);
    Crypto::wipe(h, sizeof(h));
    out += k;
    n -= k;
  }
}

// ------------------------------------------------------------
static bool noKey() {
  uint8_t any = 0;
  for (uint8_t b : rec.d.priv) any |= b;
  return !any;
}

void begin() {
  VaultCore::Load l = VaultCore::load(io, rec);
  isDamaged = l == VaultCore::Load::Damaged;
  if (l != VaultCore::Load::Ok) {
    memset(&rec, 0, sizeof(rec));
    rec.d.pin = PIN_DEFAULT;
  }
}

void ready() {
#if defined(CHIRP_ESP32)
  // El generador del ESP32 solo da azar de verdad con la radio encendida; si no, con el ruido
  // del conversor, como hace el propio arranque
  wifi_mode_t m = WIFI_MODE_NULL;
  bool rf = esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED ||
            (esp_wifi_get_mode(&m) == ESP_OK && m != WIFI_MODE_NULL);
  if (!rf) bootloader_random_enable();
#endif
  hwRandom(seed, sizeof(seed));
#if defined(CHIRP_ESP32)
  if (!rf) bootloader_random_disable();
#endif
  if (noKey() && !isDamaged) {
    random(rec.d.priv, 32);
    VaultCore::save(io, rec);
  }
  if (!noKey()) Crypto::x25519Public(pub, rec.d.priv);
}

bool damaged() { return isDamaged; }
const VaultData& data() { return rec.d; }
const uint8_t* publicKey() { return pub; }
bool pinDefault() { return rec.d.pin == PIN_DEFAULT; }

static bool store() {
  // Dañado: guardar encima acabaría con lo que quede. Primero, newKeys()
  return !isDamaged && VaultCore::save(io, rec);
}
void rewrite() { store(); }

bool setPin(uint32_t p) {
  if (p > 999999) return false;
  uint32_t old = rec.d.pin;
  rec.d.pin = p;
  if (store()) return true;
  rec.d.pin = old;
  return false;
}
bool setCodeMode(bool on) {
  rec.d.codeMode = on;
  return store();
}
bool setRemote(bool on) {
  rec.d.remote = on;
  return store();
}

static VaultData::Peer* list(bool admin, uint8_t*& n, uint8_t& cap) {
  n = admin ? &rec.d.adminN : &rec.d.nodeN;
  cap = admin ? VaultData::ADMINS : VaultData::NODES;
  return admin ? rec.d.admins : rec.d.nodes;
}

const VaultData::Peer* find(bool admin, const char* call) {
  uint8_t *n, cap;
  VaultData::Peer* l = list(admin, n, cap);
  for (uint8_t i = 0; i < *n; ++i)
    if (!strcasecmp(l[i].call, call)) return &l[i];
  return nullptr;
}

bool addPeer(bool admin, const char* call, const uint8_t key[32]) {
  if (strlen(call) >= sizeof(VaultData::Peer::call)) return false;
  uint8_t *n, cap;
  VaultData::Peer* l = list(admin, n, cap);
  auto* p = (VaultData::Peer*)find(admin, call);
  if (!p) {
    if (*n >= cap) return false;
    p = &l[(*n)++];
  }
  memset(p, 0, sizeof(*p));
  for (size_t i = 0; call[i]; ++i) p->call[i] = toupper((unsigned char)call[i]);
  memcpy(p->pub, key, 32);
  return store();
}

bool delPeer(bool admin, const char* call) {
  uint8_t *n, cap;
  VaultData::Peer* l = list(admin, n, cap);
  auto* p = (VaultData::Peer*)find(admin, call);
  if (!p) return false;
  for (; p + 1 < l + *n; ++p) *p = p[1];
  memset(p, 0, sizeof(*p));
  (*n)--;
  return store();
}

bool newKeys() {
  if (isDamaged) {
    isDamaged = false;
    memset(&rec, 0, sizeof(rec));
    rec.d.pin = PIN_DEFAULT;
  }
  random(rec.d.priv, 32);
  Crypto::x25519Public(pub, rec.d.priv);
  return store();
}

void fingerprint(const uint8_t key[32], char out[15]) {
  static const char ABC[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // sin I, L, O ni U
  uint8_t h[32];
  Crypto::Sha256 s;
  s.add(key, 32);
  s.end(h);
  uint64_t v = 0;
  for (int i = 0; i < 8; ++i) v = (v << 8) | h[i];
  char* o = out;
  for (int i = 0; i < 12; ++i) {
    if (i && i % 4 == 0) *o++ = ' ';
    *o++ = ABC[(v >> (59 - 5 * i)) & 31];
  }
  *o = 0;
}

}  // namespace Vault
