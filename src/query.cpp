// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "query.h"
#include "admin.h"
#include "app.h"
#include "config.h"

namespace Query {

// Para que nadie ocupe el canal ni gaste la batería preguntando: una espera entre respuestas y
// un tope por hora, para todos juntos
struct Gate {
  uint32_t gapMs;
  uint8_t perHour;
  uint32_t last = 0, hourAt = 0;
  uint8_t n = 0;
  bool any = false;
  Gate(uint32_t g, uint8_t h) : gapMs(g), perHour(h) {}
  bool pass(uint32_t now) {
    if (any && now - last < gapMs) return false;
    if (!any || now - hourAt >= 3600000UL) {
      hourAt = now;
      n = 0;
    }
    if (n >= perHour) return false;
    any = true;
    last = now;
    n++;
    return true;
  }
};
static Gate info(30000, 20), ping(10000, 60);

bool onMessage(const String& from, const String& text, const String& path, float rssi, float snr) {
  String t = text;
  t.trim();
  t.toUpperCase();
  bool s = t == "?APRSS", d = t == "?APRSD", p = t == "?PING?";
  if (!s && !d && !p) return false;
  if (!cfg.query.on || !App::canReply()) return true;
  if (!(p ? ping : info).pass(millis())) return true;
  String r = s ? Admin::statusText(60) : d ? TR("Directos: ", "Direct: ") + Admin::heardText(50, false) : Admin::pingText(path, rssi, snr);
  App::sendService(from.c_str(), r.c_str(), cfg.path, "query");
  return true;
}

}  // namespace Query
