// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "kiss.h"

namespace Kiss {

static const uint8_t FEND = 0xC0, FESC = 0xDB, TFEND = 0xDC, TFESC = 0xDD;

// "EA1ABC-7" o "WIDE1-1*" -> 7 bytes AX.25. last: último campo de dirección.
// flag: bit 7 del byte SSID (C en destino/origen, H "ya repetido" en los digis).
static bool addr(const String& s, uint8_t* o, bool flag, bool last) {
  String c = s;
  if (c.endsWith("*")) c.remove(c.length() - 1);
  int dash = c.indexOf('-');
  String base = dash < 0 ? c : c.substring(0, dash);
  int ssid = 0;
  if (dash >= 0) {
    String sv = c.substring(dash + 1);
    if (!sv.length() || sv.length() > 2) return false;
    for (unsigned i = 0; i < sv.length(); ++i)
      if (!isdigit(sv[i])) return false;
    ssid = sv.toInt();
  }
  if (!base.length() || base.length() > 6 || ssid > 15) return false;
  for (int i = 0; i < 6; ++i) {
    char ch = i < (int)base.length() ? toupper(base[i]) : ' ';
    if (ch != ' ' && !isalnum(ch)) return false;
    o[i] = (uint8_t)ch << 1;
  }
  o[6] = 0x60 | (ssid << 1) | (flag ? 0x80 : 0) | (last ? 0x01 : 0);
  return true;
}

static String call(const uint8_t* a) {
  String s;
  for (int i = 0; i < 6; ++i) {
    char ch = (char)(a[i] >> 1);
    if (ch != ' ') s += ch;
  }
  int ssid = (a[6] >> 1) & 0x0F;
  if (ssid) s += "-" + String(ssid);
  return s;
}

bool toAx25(const Aprs::Packet& p, uint8_t* out, size_t max, size_t& len) {
  // Digis del path TNC2: el '*' marca el último ya usado; en AX.25 todos hasta él llevan H
  String digis[8];
  int nd = 0, lastUsed = -1;
  String path = p.path;
  while (path.length()) {
    int comma = path.indexOf(',');
    String d = comma < 0 ? path : path.substring(0, comma);
    path = comma < 0 ? "" : path.substring(comma + 1);
    if (!d.length()) continue;
    if (nd >= 8) return false;
    if (d.endsWith("*")) lastUsed = nd;
    digis[nd++] = d;
  }
  size_t need = 14 + 7 * nd + 2 + p.info.length();
  if (need > max) return false;
  if (!addr(p.dest, out, true, false)) return false;         // destino: C = 1 (orden)
  if (!addr(p.src, out + 7, false, nd == 0)) return false;   // origen: C = 0
  for (int i = 0; i < nd; ++i)
    if (!addr(digis[i], out + 14 + 7 * i, i <= lastUsed, i == nd - 1)) return false;
  size_t k = 14 + 7 * nd;
  out[k++] = 0x03;  // UI
  out[k++] = 0xF0;  // sin capa 3
  memcpy(out + k, p.info.c_str(), p.info.length());
  len = k + p.info.length();
  return true;
}

bool fromAx25(const uint8_t* in, size_t len, Aprs::Packet& p) {
  p = Aprs::Packet();
  if (len < 16) return false;
  size_t k = 0;
  int n = 0;  // nº de direcciones
  while (true) {
    if (k + 7 > len || n >= 10) return false;
    bool last = in[k + 6] & 0x01;
    k += 7;
    ++n;
    if (last) break;
  }
  if (n < 2 || k + 2 > len) return false;
  if (in[k] != 0x03 || in[k + 1] != 0xF0) return false;  // solo UI de APRS
  p.dest = call(in);
  p.src = call(in + 7);
  int lastH = -1;
  for (int i = 2; i < n; ++i)
    if (in[7 * i + 6] & 0x80) lastH = i;
  for (int i = 2; i < n; ++i) {
    if (p.path.length()) p.path += ",";
    p.path += call(in + 7 * i);
    if (i == lastH) p.path += "*";
  }
  for (size_t i = k + 2; i < len; ++i) p.info += (char)in[i];
  p.valid = p.src.length() && p.dest.length();
  return p.valid;
}

size_t encode(const uint8_t* data, size_t len, uint8_t* out, size_t max) {
  size_t k = 0;
  auto put = [&](uint8_t b) { if (k < max) out[k++] = b; };
  put(FEND);
  put(0x00);  // puerto 0, trama de datos
  for (size_t i = 0; i < len; ++i) {
    if (data[i] == FEND) { put(FESC); put(TFEND); }
    else if (data[i] == FESC) { put(FESC); put(TFESC); }
    else put(data[i]);
  }
  put(FEND);
  return k < max ? k : 0;  // 0 si no cupo
}

bool Decoder::feed(uint8_t b) {
  if (b == FEND) {
    bool done = in_ && n_ > 1 && !over_ && (buf_[0] & 0x0F) == 0x00;  // solo «datos»
    if (done) {
      len_ = n_ - 1;
      memmove(buf_, buf_ + 1, len_);
    }
    in_ = true;
    n_ = 0;
    esc_ = over_ = false;
    return done;
  }
  if (!in_) return false;
  if (esc_) {
    b = b == TFEND ? FEND : b == TFESC ? FESC : b;
    esc_ = false;
  } else if (b == FESC) {
    esc_ = true;
    return false;
  }
  if (n_ < MAX) buf_[n_++] = b;
  else over_ = true;
  return false;
}

}  // namespace Kiss
