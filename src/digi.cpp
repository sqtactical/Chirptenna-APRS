// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "digi.h"
#include "config.h"

namespace Digi {

static const int MAX_HOPS = 8;
struct Seen { uint32_t hash; uint32_t ms; };
static Seen seen[24];
static uint8_t seenIdx = 0;

bool isDupe(uint32_t h, uint32_t windowMs) {
  uint32_t now = millis();
  for (auto& s : seen)
    if (s.ms && s.hash == h && now - s.ms < windowMs) return true;
  return false;
}

void remember(uint32_t h) {
  seen[seenIdx] = {h, millis() | 1};
  seenIdx = (seenIdx + 1) % (sizeof(seen) / sizeof(seen[0]));
}

static int split(const String& path, String* hops) {
  int n = 0, start = 0;
  if (!path.length()) return 0;
  while (n < MAX_HOPS) {
    int c = path.indexOf(',', start);
    hops[n++] = c < 0 ? path.substring(start) : path.substring(start, c);
    if (c < 0) break;
    start = c + 1;
  }
  return n;
}

// En la lista negra: el que envía o, en lo que un iGate pasa de APRS-IS («}ORIGEN>...»), el de dentro
static bool blocked(const Aprs::Packet& p) {
  if (BlockList::has(cfg.digi.block, p.src.c_str())) return true;
  int gt = p.info.indexOf('>');
  return p.info.startsWith("}") && gt > 1 && BlockList::has(cfg.digi.block, p.info.substring(1, gt).c_str());
}

bool process(const Aprs::Packet& in, const String& myCall, Aprs::Packet& out) {
  if (in.src.equalsIgnoreCase(myCall) || Aprs::noCall(in.src) || blocked(in)) return false;

  String hops[MAX_HOPS];
  int n = split(in.path, hops);
  if (n == 0) return false;

  // En TNC2 sólo el último salto usado lleva '*'; los anteriores también están usados.
  int idx = 0;
  for (int i = 0; i < n; ++i)
    if (hops[i].endsWith("*")) idx = i + 1;
  if (idx >= n) return false;

  String h = hops[idx];
  h.toUpperCase();
  String alias = cfg.digi.alias;
  String repl;

  if (h == myCall || (alias.length() && h == alias)) {
    repl = myCall + "*";
  } else if (h.startsWith("WIDE") && h.length() == 7 && h[5] == '-') {
    int nn = h[4] - '0';
    int N = h[6] - '0';
    if (nn < 1 || nn > 7 || N < 1 || N > nn) return false;
    if (nn == 1 && !cfg.digi.wide1) return false;
    if (nn > 1 && (!cfg.digi.wideN || nn > cfg.digi.maxHops)) return false;
    N--;
    if (N == 0) repl = myCall + ",WIDE" + String(nn) + "*";
    else repl = myCall + "*,WIDE" + String(nn) + "-" + String(N);
  } else {
    return false;
  }

  if (n + 1 > MAX_HOPS) return false;

  String path;
  for (int i = 0; i < n; ++i) {
    String hop = hops[i];
    if (i < idx && hop.endsWith("*")) hop.remove(hop.length() - 1);  // un solo '*'
    if (path.length()) path += ",";
    path += (i == idx) ? repl : hop;
  }
  out = in;
  out.path = path;
  return true;
}

bool sosFresh(const String& src) {
  static struct { char call[10]; uint32_t at; uint8_t n; } who[8];
  uint32_t now = millis();
  auto* s = &who[0];
  for (auto& w : who) {
    if (w.n && src.equalsIgnoreCase(w.call)) { s = &w; break; }
    if (!w.n || (s->n && now - w.at > now - s->at)) s = &w;
  }
  if (!s->n || !src.equalsIgnoreCase(s->call) || now - s->at >= 600000UL) {
    strlcpy(s->call, src.c_str(), sizeof(s->call));
    s->at = now;
    s->n = 0;
  }
  if (s->n >= 3) return false;
  s->n++;
  return true;
}

bool processSos(const Aprs::Packet& in, const String& myCall, Aprs::Packet& out) {
  if (process(in, myCall, out)) return true;
  if (in.src.equalsIgnoreCase(myCall)) return false;
  String hops[MAX_HOPS];
  int n = split(in.path, hops);
  if (n + 1 > MAX_HOPS) return false;
  int idx = 0;
  for (int i = 0; i < n; ++i) {
    String h = hops[i];
    if (h.endsWith("*")) {
      idx = i + 1;
      h.remove(h.length() - 1);
    }
    if (h.equalsIgnoreCase(myCall)) return false;  // ya pasó por aquí
  }
  String path;
  for (int i = 0; i <= n; ++i) {
    String hop;
    if (i == idx) hop = myCall + "*";
    else {
      hop = hops[i < idx ? i : i - 1];
      if (hop.endsWith("*")) hop.remove(hop.length() - 1);  // un solo '*'
    }
    if (path.length()) path += ",";
    path += hop;
  }
  out = in;
  out.path = path;
  return true;
}

}  // namespace Digi
