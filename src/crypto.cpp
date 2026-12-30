// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "crypto.h"
#include <string.h>
#include <initializer_list>

namespace Crypto {

// ------------------------------------------------------------ SHA-256
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

Sha256::Sha256() : total(0), fill(0) {
  static const uint32_t H0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  memcpy(h, H0, sizeof(h));
}

void Sha256::block(const uint8_t* p) {
  uint32_t w[64];
  for (int i = 0; i < 16; ++i)
    w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
  for (int i = 16; i < 64; ++i) {
    uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
  for (int i = 0; i < 64; ++i) {
    uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
    uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    hh = g; g = f; f = e; e = d + t1;
    d = c; c = b; b = a; a = t1 + t2;
  }
  h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void Sha256::add(const void* data, size_t n) {
  const uint8_t* p = (const uint8_t*)data;
  total += n;
  while (n--) {
    buf[fill++] = *p++;
    if (fill == 64) {
      block(buf);
      fill = 0;
    }
  }
}

void Sha256::end(uint8_t out[32]) {
  uint64_t bits = total * 8;
  uint8_t b = 0x80;
  add(&b, 1);
  b = 0;
  while (fill != 56) add(&b, 1);
  uint8_t len[8];
  for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - 8 * i));
  add(len, 8);
  for (int i = 0; i < 32; ++i) out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}

Hmac::Hmac(const uint8_t* key, size_t n) {
  uint8_t k[64] = {0};
  if (n > 64) {
    Sha256 s;
    s.add(key, n);
    s.end(k);
  } else {
    memcpy(k, key, n);
  }
  uint8_t ipad[64];
  for (int i = 0; i < 64; ++i) {
    ipad[i] = k[i] ^ 0x36;
    opad[i] = k[i] ^ 0x5c;
  }
  in.add(ipad, 64);
  wipe(k, sizeof(k));
  wipe(ipad, sizeof(ipad));
}

void Hmac::end(uint8_t out[32]) {
  uint8_t t[32];
  in.end(t);
  Sha256 o;
  o.add(opad, 64);
  o.add(t, 32);
  o.end(out);
  wipe(opad, sizeof(opad));
}

// ------------------------------------------------------------ X25519
// Aritmética módulo 2^255-19 con 16 cifras de 16 bits, como en TweetNaCl (dominio público):
// compacta y sin saltos ni accesos a memoria que dependan de la clave.
typedef int64_t Gf[16];
static const Gf C121665 = {0xDB41, 1};

static void carry(Gf o) {
  for (int i = 0; i < 16; ++i) {
    o[i] += (int64_t)1 << 16;
    int64_t c = o[i] >> 16;
    if (i < 15) o[i + 1] += c - 1;
    else o[0] += 38 * (c - 1);
    o[i] -= c * 65536;
  }
}

static void cswap(Gf p, Gf q, int b) {
  int64_t c = ~((int64_t)b - 1);
  for (int i = 0; i < 16; ++i) {
    int64_t t = c & (p[i] ^ q[i]);
    p[i] ^= t;
    q[i] ^= t;
  }
}

static void pack(uint8_t o[32], const Gf n) {
  Gf m, t;
  memcpy(t, n, sizeof(Gf));
  carry(t);
  carry(t);
  carry(t);
  for (int j = 0; j < 2; ++j) {
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; ++i) {
      m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
      m[i - 1] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    int b = (int)((m[15] >> 16) & 1);
    m[14] &= 0xffff;
    cswap(t, m, 1 - b);
  }
  for (int i = 0; i < 16; ++i) {
    o[2 * i] = (uint8_t)(t[i] & 0xff);
    o[2 * i + 1] = (uint8_t)(t[i] >> 8);
  }
}

static void unpack(Gf o, const uint8_t n[32]) {
  for (int i = 0; i < 16; ++i) o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
  o[15] &= 0x7fff;
}

static void add(Gf o, const Gf a, const Gf b) { for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i]; }
static void sub(Gf o, const Gf a, const Gf b) { for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i]; }

static void mul(Gf o, const Gf a, const Gf b) {
  int64_t t[31] = {0};
  for (int i = 0; i < 16; ++i)
    for (int j = 0; j < 16; ++j) t[i + j] += (int64_t)(int32_t)a[i] * (int32_t)b[j];
  for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
  memcpy(o, t, sizeof(Gf));
  carry(o);
  carry(o);
}

static void inverse(Gf o, const Gf i) {
  Gf c;
  memcpy(c, i, sizeof(Gf));
  for (int a = 253; a >= 0; --a) {
    mul(c, c, c);
    if (a != 2 && a != 4) mul(c, c, i);
  }
  memcpy(o, c, sizeof(Gf));
}

bool x25519(uint8_t q[32], const uint8_t n[32], const uint8_t p[32]) {
  uint8_t z[32];
  memcpy(z, n, 32);
  z[31] = (z[31] & 127) | 64;
  z[0] &= 248;
  // Fuera de la pila (la del nRF52 es de 4 KB). Solo se llama desde el bucle principal
  static Gf x, a, b, c, d, e, f;
  memset(a, 0, sizeof(Gf));
  memset(c, 0, sizeof(Gf));
  memset(d, 0, sizeof(Gf));
  a[0] = d[0] = 1;
  unpack(x, p);
  memcpy(b, x, sizeof(Gf));
  for (int i = 254; i >= 0; --i) {
    int r = (z[i >> 3] >> (i & 7)) & 1;
    cswap(a, b, r);
    cswap(c, d, r);
    add(e, a, c);
    sub(a, a, c);
    add(c, b, d);
    sub(b, b, d);
    mul(d, e, e);
    mul(f, a, a);
    mul(a, c, a);
    mul(c, b, e);
    add(e, a, c);
    sub(a, a, c);
    mul(b, a, a);
    sub(c, d, f);
    mul(a, c, C121665);
    add(a, a, d);
    mul(c, c, a);
    mul(a, d, f);
    mul(d, b, x);
    mul(b, e, e);
    cswap(a, b, r);
    cswap(c, d, r);
  }
  inverse(c, c);
  mul(a, a, c);
  pack(q, a);
  wipe(z, sizeof(z));
  for (Gf* g : {&a, &b, &c, &d, &e, &f}) wipe(*g, sizeof(Gf));
  uint8_t any = 0;
  for (int i = 0; i < 32; ++i) any |= q[i];
  return any != 0;
}

void x25519Public(uint8_t pub[32], const uint8_t priv[32]) {
  static const uint8_t base[32] = {9};
  x25519(pub, priv, base);
}

// ------------------------------------------------------------ varios
bool equal(const uint8_t* a, const uint8_t* b, size_t n) {
  uint8_t d = 0;
  while (n--) d |= *a++ ^ *b++;
  return d == 0;
}

void wipe(void* p, size_t n) {
  volatile uint8_t* v = (volatile uint8_t*)p;
  while (n--) *v++ = 0;
}

static const char ABC[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

void b64Encode(const uint8_t* in, size_t n, char* out) {
  uint32_t acc = 0;
  int bits = 0;
  while (n--) {
    acc = (acc << 8) | *in++;
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      *out++ = ABC[(acc >> bits) & 63];
    }
  }
  if (bits) *out++ = ABC[(acc << (6 - bits)) & 63];
  *out = 0;
}

bool b64Decode(const char* in, size_t chars, uint8_t* out, size_t n) {
  if (chars != b64Len(n)) return false;
  uint32_t acc = 0;
  int bits = 0;
  size_t w = 0;
  for (size_t i = 0; i < chars; ++i) {
    const char* p = in[i] ? strchr(ABC, in[i]) : nullptr;
    if (!p) return false;
    acc = (acc << 6) | (uint32_t)(p - ABC);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (w < n) out[w++] = (uint8_t)(acc >> bits);
    }
  }
  return w == n && !(acc & ((1u << bits) - 1));
}

}  // namespace Crypto
