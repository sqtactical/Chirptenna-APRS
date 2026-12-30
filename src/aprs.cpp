// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "aprs.h"
#include <math.h>

namespace Aprs {

bool parse(const String& raw, Packet& p) {
  p = Packet();
  String s = raw;
  if (s.length() >= 3 && s[0] == '<' && (uint8_t)s[1] == 0xFF && (uint8_t)s[2] == 0x01)
    s = s.substring(3);
  int gt = s.indexOf('>');
  int colon = s.indexOf(':');
  if (gt <= 0 || colon <= gt) return false;
  for (int i = 0; i < colon; ++i)
    if ((uint8_t)s[i] <= 32 || (uint8_t)s[i] >= 127) return false;
  p.src = s.substring(0, gt);
  String hdr = s.substring(gt + 1, colon);
  int comma = hdr.indexOf(',');
  if (comma < 0) {
    p.dest = hdr;
  } else {
    p.dest = hdr.substring(0, comma);
    p.path = hdr.substring(comma + 1);
  }
  p.info = s.substring(colon + 1);
  while (p.info.endsWith("\n") || p.info.endsWith("\r")) p.info.remove(p.info.length() - 1);
  p.valid = p.src.length() > 0 && p.src.length() <= 9 && p.dest.length() > 0;
  return p.valid;
}

bool unwrap(const Packet& p, Packet& inner) {
  return p.info.startsWith("}") && parse(p.info.substring(1), inner) && !inner.info.startsWith("}");
}

bool oneLine(const String& s) {
  for (size_t i = 0; i < s.length(); ++i)
    if (s[i] == '\r' || s[i] == '\n' || !s[i]) return false;
  return true;
}

bool noCall(const String& src) {
  int dash = src.indexOf('-');
  String b = dash < 0 ? src : src.substring(0, dash);
  return b.equalsIgnoreCase("NOCALL") || b.equalsIgnoreCase("N0CALL");
}

String toTnc2(const Packet& p) {
  String s = p.src + ">" + p.dest;
  if (p.path.length()) s += "," + p.path;
  return s + ":" + p.info;
}

static void base91(uint32_t v, char* out, int n) {
  for (int i = n - 1; i >= 0; --i) {
    out[i] = (char)(v % 91 + 33);
    v /= 91;
  }
}

String compressedPosition(double lat, double lon, char table, char sym, int courseDeg,
                          float speedKmh, bool withCourse) {
  char b[14];
  uint32_t y = (uint32_t)lround(380926.0 * (90.0 - lat));
  uint32_t x = (uint32_t)lround(190463.0 * (180.0 + lon));
  b[0] = table;
  base91(y, b + 1, 4);
  base91(x, b + 5, 4);
  b[9] = sym;
  if (withCourse) {
    int c = courseDeg % 360;
    if (c < 0) c += 360;
    float kn = speedKmh / 1.852f;
    int s = (int)lround(log(kn + 1.0) / log(1.08));
    if (s > 89) s = 89;
    b[10] = (char)(c / 4 + 33);
    b[11] = (char)(s + 33);
  } else {
    b[10] = ' ';
    b[11] = ' ';
  }
  b[12] = (char)(0x3A + 33);  // fix actual | RMC | software  => '['
  b[13] = 0;
  return String("!") + b;
}

static String latStr(double lat) {
  char b[12];
  char h = lat >= 0 ? 'N' : 'S';
  lat = fabs(lat);
  int d = (int)lat;
  double m = (lat - d) * 60.0;
  if (m >= 59.995) { m = 0; d++; }
  snprintf(b, sizeof(b), "%02d%05.2f%c", d, m, h);
  return b;
}

static String lonStr(double lon) {
  char b[12];
  char h = lon >= 0 ? 'E' : 'W';
  lon = fabs(lon);
  int d = (int)lon;
  double m = (lon - d) * 60.0;
  if (m >= 59.995) { m = 0; d++; }
  snprintf(b, sizeof(b), "%03d%05.2f%c", d, m, h);
  return b;
}

String uncompressedPosition(double lat, double lon, char table, char sym) {
  return "!" + latStr(lat) + String(table) + lonStr(lon) + String(sym);
}

String weather(double lat, double lon, bool hasT, float tC, bool hasH, float hum, bool hasP,
               float hPa) {
  String s = "!" + latStr(lat) + "/" + lonStr(lon) + "_.../...g...";
  char b[12];
  if (hasT) {
    int f = (int)lround(tC * 9.0f / 5.0f + 32.0f);
    if (f < 0) snprintf(b, sizeof(b), "t-%02d", -f);
    else snprintf(b, sizeof(b), "t%03d", f);
  } else {
    strcpy(b, "t...");
  }
  s += b;
  if (hasH) {
    int h = (int)lround(hum);
    if (h < 1) h = 1;
    if (h >= 100) h = 0;  // APRS: "00" = 100 %
    snprintf(b, sizeof(b), "h%02d", h);
    s += b;
  }
  if (hasP) {
    snprintf(b, sizeof(b), "b%05ld", lround(hPa * 10.0f));
    s += b;
  }
  return s;
}

String message(const String& to, const String& text, uint16_t id) {
  String addr = to;
  addr.toUpperCase();
  while (addr.length() < 9) addr += ' ';
  return ":" + addr.substring(0, 9) + ":" + text.substring(0, 67) + "{" + String(id);
}

String ackFor(const String& to, const String& id) {
  String addr = to;
  addr.toUpperCase();
  while (addr.length() < 9) addr += ' ';
  return ":" + addr.substring(0, 9) + ":ack" + id;
}

bool parseMessage(const Packet& p, Msg& m) {
  const String& s = p.info;
  if (!s.length() || s[0] != ':') return false;
  // Lo normal es el destinatario relleno a 9 caracteres (:EA1ABC-7 :texto); algunos equipos no
  // lo rellenan (:EA1ABC-7:texto) y se acepta si es un indicativo
  int sep = s.indexOf(':', 1);
  if (sep < 2 || sep > 10) return false;
  String to = s.substring(1, sep);
  to.trim();
  if (!to.length()) return false;
  if (sep < 10)
    for (size_t i = 0; i < to.length(); ++i)
      if (!isalnum((unsigned char)to[i]) && to[i] != '-') return false;
  m = Msg();
  m.to = to;
  String body = s.substring(sep + 1);
  // ack/rej: "ack12" (o "ack12}" del formato reply-ack)
  if ((body.startsWith("ack") || body.startsWith("rej")) && body.indexOf('{') < 0) {
    String id = body.substring(3);
    int e = id.indexOf('}');
    if (e >= 0) id = id.substring(0, e);
    id.trim();
    if (id.length() >= 1 && id.length() <= 5) {
      m.ack = body[0] == 'a';
      m.rej = !m.ack;
      m.id = id;
      return true;
    }
  }
  int b = body.lastIndexOf('{');
  if (b >= 0) {
    m.id = body.substring(b + 1);
    int e = m.id.indexOf('}');  // reply-ack: {MM}AA
    if (e >= 0) m.id = m.id.substring(0, e);
    if (m.id.length() > 5) m.id = m.id.substring(0, 5);
    body = body.substring(0, b);
  }
  m.text = body;
  return true;
}

static double numAt(const char* s, int n) {
  char tmp[12];
  if (n > 11) n = 11;
  memcpy(tmp, s, n);
  tmp[n] = 0;
  return atof(tmp);
}

bool decodePosition(const String& info, double& lat, double& lon) {
  if (info.length() < 10) return false;
  char t = info[0];
  int off;
  if (t == '!' || t == '=') off = 1;
  else if (t == '/' || t == '@') off = 8;
  else return false;
  if ((int)info.length() < off + 13) return false;
  const char* s = info.c_str() + off;

  if (isdigit((unsigned char)s[0])) {  // DDMM.mmN/DDDMM.mmE
    if ((int)info.length() < off + 19) return false;
    lat = numAt(s, 2) + numAt(s + 2, 5) / 60.0;
    if (s[7] == 'S') lat = -lat;
    lon = numAt(s + 9, 3) + numAt(s + 12, 5) / 60.0;
    if (s[17] == 'W') lon = -lon;
    return lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
  }
  // comprimida: T YYYY XXXX
  uint32_t y = 0, x = 0;
  for (int i = 1; i <= 4; ++i) y = y * 91 + (uint8_t)(s[i] - 33);
  for (int i = 5; i <= 8; ++i) x = x * 91 + (uint8_t)(s[i] - 33);
  lat = 90.0 - y / 380926.0;
  lon = -180.0 + x / 190463.0;
  return lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
}

// Mic-E (APRS 1.0.1, cap. 10). Cada carácter del destino da un dígito de la latitud y,
// los tres primeros, un bit del mensaje: '0'-'9' y 'L' = 0; 'A'-'K' y 'P'-'Z' = 1.
bool decodeMicE(const String& dest, const String& info, MicE& m) {
  if (info.length() < 9) return false;
  char t = info[0];
  if (t != '`' && t != '\'' && t != 0x1c && t != 0x1d) return false;
  int dl = dest.indexOf('-');
  String d = dl >= 0 ? dest.substring(0, dl) : dest;
  if (d.length() != 6) return false;
  int dig[6];
  bool bit[6];
  for (int i = 0; i < 6; ++i) {
    char c = d[i];
    if (c >= '0' && c <= '9') { dig[i] = c - '0'; bit[i] = false; }
    else if (c >= 'A' && c <= 'J') { dig[i] = c - 'A'; bit[i] = true; }
    else if (c == 'K' || c == 'Z') { dig[i] = 0; bit[i] = true; }   // espacio (ambigüedad)
    else if (c == 'L') { dig[i] = 0; bit[i] = false; }
    else if (c >= 'P' && c <= 'Y') { dig[i] = c - 'P'; bit[i] = true; }
    else return false;
  }
  m.lat = dig[0] * 10 + dig[1] + (dig[2] * 10 + dig[3] + (dig[4] * 10 + dig[5]) / 100.0) / 60.0;
  if (!bit[3]) m.lat = -m.lat;  // 3: N si 'P'-'Z'
  const uint8_t* s = (const uint8_t*)info.c_str();
  int lonD = s[1] - 28;
  if (bit[4]) lonD += 100;      // 4: +100 grados
  if (lonD >= 180 && lonD <= 189) lonD -= 80;
  else if (lonD >= 190 && lonD <= 199) lonD -= 190;
  int lonM = s[2] - 28;
  if (lonM >= 60) lonM -= 60;
  int lonH = s[3] - 28;
  m.lon = lonD + (lonM + lonH / 100.0) / 60.0;
  if (bit[5]) m.lon = -m.lon;   // 5: W si 'P'-'Z'
  int sp = s[4] - 28, dc = s[5] - 28, se = s[6] - 28;
  int kn = sp * 10 + dc / 10;
  if (kn >= 800) kn -= 800;
  int crs = (dc % 10) * 100 + se;
  if (crs >= 400) crs -= 400;
  m.kmh = kn * 1.852f;
  m.course = crs;
  m.emergency = !bit[0] && !bit[1] && !bit[2];
  return m.lat >= -90 && m.lat <= 90 && m.lon >= -180 && m.lon <= 180;
}

bool positionOf(const Packet& p, double& lat, double& lon) {
  if (decodePosition(p.info, lat, lon)) return true;
  MicE m;
  if (!decodeMicE(p.dest, p.info, m)) return false;
  lat = m.lat;
  lon = m.lon;
  return true;
}

bool isEmergency(const Packet& p) {
  if (p.info.startsWith(">EMERGENCY")) return true;
  MicE m;
  return decodeMicE(p.dest, p.info, m) && m.emergency;
}

double distanceKm(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371.0, d2r = M_PI / 180.0;
  double dlat = (lat2 - lat1) * d2r, dlon = (lon2 - lon1) * d2r;
  double a = sin(dlat / 2) * sin(dlat / 2) +
             cos(lat1 * d2r) * cos(lat2 * d2r) * sin(dlon / 2) * sin(dlon / 2);
  return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

float bearingDeg(double lat1, double lon1, double lat2, double lon2) {
  const double d2r = M_PI / 180.0;
  double y = sin((lon2 - lon1) * d2r) * cos(lat2 * d2r);
  double x = cos(lat1 * d2r) * sin(lat2 * d2r) -
             sin(lat1 * d2r) * cos(lat2 * d2r) * cos((lon2 - lon1) * d2r);
  double b = atan2(y, x) / d2r;
  return (float)fmod(b + 360.0, 360.0);
}

bool callsignValid(const char* c) {
  size_t n = strlen(c);
  if (n < 3 || n > 6) return false;
  if (!strcasecmp(c, "NOCALL") || !strcasecmp(c, "N0CALL")) return false;
  bool digit = false, alpha = false;
  for (size_t i = 0; i < n; ++i) {
    if (isdigit((unsigned char)c[i])) digit = true;
    else if (isalpha((unsigned char)c[i])) alpha = true;
    else return false;
  }
  return digit && alpha;
}

uint32_t dupeHash(const Packet& p) {
  uint32_t h = 2166136261u;
  auto mix = [&h](const String& s) {
    for (size_t i = 0; i < s.length(); ++i) {
      h ^= (uint8_t)s[i];
      h *= 16777619u;
    }
  };
  String src = p.src;
  src.toUpperCase();
  mix(src);
  // El destino cuenta: en Mic-E lleva la latitud y si es una emergencia
  mix(p.dest);
  mix(p.info);
  return h;
}

}  // namespace Aprs
