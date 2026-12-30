// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lo justo para firmar la administración por radio: SHA-256 (FIPS 180-4), HMAC (RFC 2104) y
// X25519 (RFC 7748). Aquí no se cifra nada. Es C++ sin nada de Arduino: el mismo código va en
// todas las placas y se comprueba en el PC con los ejemplos oficiales (tools/prueba_admin.py).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace Crypto {

struct Sha256 {
  Sha256();
  void add(const void* data, size_t n);
  void end(uint8_t out[32]);

 private:
  void block(const uint8_t* p);
  uint32_t h[8];
  uint64_t total;
  uint8_t buf[64];
  size_t fill;
};

struct Hmac {
  Hmac(const uint8_t* key, size_t n);
  void add(const void* data, size_t n) { in.add(data, n); }
  void end(uint8_t out[32]);

 private:
  Sha256 in;
  uint8_t opad[64];
};

// q = n·p. false si el resultado es cero (clave pública inválida)
bool x25519(uint8_t q[32], const uint8_t n[32], const uint8_t p[32]);
void x25519Public(uint8_t pub[32], const uint8_t priv[32]);

bool equal(const uint8_t* a, const uint8_t* b, size_t n);  // en tiempo constante
void wipe(void* p, size_t n);

// Base64 de URL (A-Z a-z 0-9 - _), sin relleno. n bytes ocupan b64Len(n) letras, más el 0 final
constexpr size_t b64Len(size_t n) { return (n * 8 + 5) / 6; }
void b64Encode(const uint8_t* in, size_t n, char* out);
// Exactamente b64Len(n) letras; false si alguna no vale o si sobran bits (una sola escritura válida)
bool b64Decode(const char* in, size_t chars, uint8_t* out, size_t n);

}  // namespace Crypto
