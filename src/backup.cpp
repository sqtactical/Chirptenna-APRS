// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "backup.h"
#include "platform.h"
#if defined(CHIRP_ESP32)
#include <Preferences.h>
#else
#include <flash/flash_nrf5x.h>
#endif

namespace Backup {

struct Header { uint32_t magic, len, crc; };
static const uint32_t MAGIC = 0x46434843;  // "CHCF"
static const size_t MAX_LEN = 4096 - sizeof(Header);

static uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFF;
  while (n--) {
    c ^= *p++;
    for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (c & 1 ? 0xEDB88320 : 0);
  }
  return ~c;
}

#if defined(CHIRP_ESP32)
// NVS: partición aparte de LittleFS, y no borra el valor viejo hasta tener escrito el nuevo
static bool load(uint8_t* buf, size_t& n) {
  Preferences p;
  if (!p.begin("chirptenna", true)) return false;
  n = p.getBytesLength("cfg");
  bool ok = n > sizeof(Header) && n <= 4096 && p.getBytes("cfg", buf, n) == n;
  p.end();
  return ok;
}
static bool store(const uint8_t* buf, size_t n) {
  Preferences p;
  if (!p.begin("chirptenna", false)) return false;
  bool ok = p.putBytes("cfg", buf, n) == n;
  p.end();
  return ok;
}
void erase() {
  Preferences p;
  if (!p.begin("chirptenna", false)) return;
  p.clear();
  p.end();
}
#else
#if defined(CHIRP_NRF54_USB)
// nRF54LM20A: LittleFS ocupa las 8 páginas reservadas y no hay sitio para la copia. Basta con
// cómo escribe fsWrite() en los nRF54
static const uint32_t PAGE = 0;
static bool room() { return false; }
#elif defined(CHIRP_NRF54)
// La página que sobra entre LittleFS (7 páginas) y los ajustes del cargador, que reserva 8 para
// datos y no las toca al actualizar. En el nRF54L15, la 0x14E000
extern "C" uint32_t __flash_arduino_start[], __flash_arduino_end[];
#define PAGE ((uint32_t)__flash_arduino_start + 0x7000)
static bool room() { return PAGE + 0x1000 <= (uint32_t)__flash_arduino_end; }
#else
// Última página de la zona del programa, justo debajo de LittleFS (0xED000). El firmware no
// llega ni a la mitad, y al actualizar solo se borran las páginas que ocupa el nuevo.
static const uint32_t PAGE = 0xEC000;
extern "C" uint32_t __etext[];  // fin del código: si algún día llegase aquí, no hay copia
static bool room() { return (uint32_t)__etext + 0x8000 < PAGE; }
#endif
static bool load(uint8_t* buf, size_t& n) {
  if (!room()) return false;
  flash_nrf5x_read(buf, PAGE, 4096);
  n = 4096;
  return true;
}
static bool store(const uint8_t* buf, size_t n) {
  if (!room()) return false;
  flash_nrf5x_write(PAGE, buf, n);
  flash_nrf5x_flush();
  return memcmp((const void*)PAGE, buf, n) == 0;
}
void erase() {
  if (room()) flash_nrf5x_erase(PAGE);
}
#endif

bool read(String& data) {
  uint8_t* buf = (uint8_t*)malloc(4096 + 1);
  if (!buf) return false;
  size_t n = 0;
  Header h;
  bool ok = load(buf, n);
  if (ok) {
    memcpy(&h, buf, sizeof(h));
    ok = h.magic == MAGIC && h.len && h.len <= n - sizeof(h) && crc32(buf + sizeof(h), h.len) == h.crc;
  }
  if (ok) {
    buf[sizeof(h) + h.len] = 0;
    data = (const char*)(buf + sizeof(h));
  }
  free(buf);
  return ok;
}

bool write(const String& data) {
  if (!data.length() || data.length() > MAX_LEN) return false;
  String old;
  if (read(old) && old == data) return true;
  size_t n = sizeof(Header) + data.length();
  uint8_t* buf = (uint8_t*)malloc(n);
  if (!buf) return false;
  Header h = {MAGIC, data.length(), crc32((const uint8_t*)data.c_str(), data.length())};
  memcpy(buf, &h, sizeof(h));
  memcpy(buf + sizeof(h), data.c_str(), data.length());
  bool ok = store(buf, n);
  free(buf);
  return ok;
}

}  // namespace Backup
