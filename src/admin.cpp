// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "admin.h"
#include "admin_link.h"
#include "airtime.h"
#include "app.h"
#include "aprs.h"
#include "blocklist.h"
#include "comms.h"
#include "config.h"
#include "crypto.h"
#include "display.h"
#include "lang.h"
#include "net.h"
#include "peripherals.h"
#include "platform.h"
#include "radio.h"
#include "radio_check.h"
#include "state.h"
#include "vault.h"

namespace Admin {

static AdmLink::Node node;
static AdmLink::Client client;
static String clientPath;                 // camino de la sesión que hemos abierto nosotros
static String rxPath;                     // del mensaje que se está atendiendo, para «ping»
static float rxRssi = 0, rxSnr = 0;

// ------------------------------------------------------------ textos de solo lectura
static uint16_t digiPerHour() {
  // Repetidos en la última hora, en tramos de 10 min
  static uint32_t mark[6] = {0}, at = 0;
  static uint8_t i = 0;
  uint32_t now = millis();
  while (now - at >= 600000UL) {
    at += 600000UL;
    i = (i + 1) % 6;
    mark[i] = st.digi;
  }
  return st.digi - mark[(i + 1) % 6];
}

static String upText() {
  uint32_t m = millis() / 60000;
  char b[16];
  if (m < 60) snprintf(b, sizeof(b), "%um", (unsigned)m);
  else if (m < 1440) snprintf(b, sizeof(b), "%uh%um", (unsigned)(m / 60), (unsigned)(m % 60));
  else snprintf(b, sizeof(b), "%ud%uh", (unsigned)(m / 1440), (unsigned)(m / 60 % 24));
  return b;
}

static const char* modeText() {
  return cfg.mode == OpMode::Digi ? "Digi" : cfg.mode == OpMode::TrackerDigi ? "Tracker+Digi" : "Tracker";
}

String statusText(size_t max) {
  String s = modeText();
  char b[24];
  if (cfg.mode != OpMode::Tracker && !cfg.digi.on) s += TR(" PARADO", " OFF");
  s += " " CHIRP_FW_VERSION;
  if (Battery::percent() >= 0) {
    snprintf(b, sizeof(b), " %.2fV %d%%", Battery::volts(), Battery::percent());
    s += b;
  }
  snprintf(b, sizeof(b), " %urep/h", (unsigned)digiPerHour());
  if (cfg.mode != OpMode::Tracker) s += b;
  String up = " " + upText();
  if (s.length() + up.length() <= max) s += up;
  return s.substring(0, max);
}

String heardText(size_t max, bool withSignal) {
  String s;
  for (uint8_t i = 0; i < st.heardN; ++i) {
    const Heard& h = st.heard[i];
    if (h.viaDigi) continue;
    String x = h.call;
    if (withSignal) x += " " + String((int)lroundf(h.rssi));
    if (s.length() + x.length() + 2 > max) break;
    if (s.length()) s += withSignal ? ", " : " ";
    s += x;
  }
  return s.length() ? s : String(TR("Ninguna en directo", "None heard direct"));
}

// El último digi por el que pasó: el salto usado más a la derecha que no sea WIDEn-N
static String lastDigi(const String& path) {
  int star = path.lastIndexOf('*');
  if (star < 0) return "";
  String used = path.substring(0, star);
  while (used.length()) {
    int c = used.lastIndexOf(',');
    String h = used.substring(c + 1);
    if (!h.startsWith("WIDE") && !h.startsWith("TRACE")) return h;
    if (c < 0) break;
    used = used.substring(0, c);
  }
  return "?";
}

String pingText(const String& path, float rssi, float snr) {
  String via = lastDigi(path);
  char b[44];
  if (via.length()) snprintf(b, sizeof(b), TR("Por %s: %d dBm SNR %d", "Via %s: %d dBm SNR %d"), via.c_str(), (int)lroundf(rssi), (int)lroundf(snr));
  else snprintf(b, sizeof(b), TR("Directo: %d dBm SNR %d", "Direct: %d dBm SNR %d"), (int)lroundf(rssi), (int)lroundf(snr));
  return b;
}

// ------------------------------------------------------------ cambios a prueba
// Todo lo que se puede probar, junto: volver atrás es ponerlo todo como estaba
struct Snap {
  float freq, bw;
  uint8_t sf, cr;
  int8_t power;
  OpMode mode;
  bool digiOn, wide1, wideN, igate;
  uint8_t maxHops, gps;
};
static Snap take() {
  return {cfg.radio.freq, cfg.radio.bw, cfg.radio.sf, cfg.radio.cr, cfg.radio.power, cfg.mode,
          cfg.digi.on, cfg.digi.wide1, cfg.digi.wideN, cfg.igate.enabled, cfg.digi.maxHops, cfg.gps.mode};
}
static void put(const Snap& s) {
  cfg.radio.freq = s.freq; cfg.radio.bw = s.bw; cfg.radio.sf = s.sf; cfg.radio.cr = s.cr;
  cfg.radio.power = s.power; cfg.mode = s.mode;
  cfg.digi.on = s.digiOn; cfg.digi.wide1 = s.wide1; cfg.digi.wideN = s.wideN; cfg.digi.maxHops = s.maxHops;
  cfg.igate.enabled = s.igate; cfg.gps.mode = s.gps;
}
static bool radioDiffers(const Snap& a, const Snap& b) {
  return a.freq != b.freq || a.bw != b.bw || a.sf != b.sf || a.cr != b.cr || a.power != b.power;
}
static bool sameRadio(const Snap& a, const Snap& b) { return a.freq == b.freq && a.bw == b.bw && a.sf == b.sf && a.cr == b.cr; }

static const uint32_t TRIAL_MS = 600000, TRIAL_RADIO_MS = 300000;
static struct {
  bool on = false;      // cfg lleva los valores de prueba
  bool mine = false;    // es nuestro propio cambio de radio para seguir a un nodo, no una orden
  Snap before, after;
  char what[24] = "";   // "power=10"
  char by[10] = "";     // quién lo pidió: si se le quita, se deshace
  uint32_t at = 0, ms = 0;
} trial;

// Lo que cambia el equipo espera a que haya salido la respuesta
enum class Todo : uint8_t { None, Start, Revert, Reboot, Close };
static Todo todo = Todo::None;
static uint32_t todoAt = 0;
static void later(Todo t) {
  todo = t;
  todoAt = millis();
}

static bool apply(const Snap& s) {
  Snap now = take();
  put(s);
  uint32_t last = st.lastBeaconMs;  // que un cambio a prueba no saque una baliza de más
  bool ok = App::onConfigChanged(radioDiffers(now, s));
  st.lastBeaconMs = last;
  return ok;
}

static void trialStart() {
  trial.on = true;
  trial.at = millis();
  bool ok = apply(trial.after);
  Comms::log(String(TR("A prueba: ", "On trial: ")) + trial.what);
  if (!ok) trialCancel();  // el chip no puede: atrás ya, sin esperar
}

void trialCancel() {
  if (todo == Todo::Start || todo == Todo::Revert) todo = Todo::None;
  if (!trial.on) return;
  trial.on = false;
  apply(trial.before);
  Comms::log(String(TR("Deshecho: ", "Undone: ")) + trial.what);
}

bool trialActive() { return trial.on; }

void closeNode() {
  node.close();
  if (!trial.mine) trialCancel();
}

void hold(bool on) {
  if (trial.on) put(on ? trial.before : trial.after);
}

// ------------------------------------------------------------ registro de órdenes
struct LogEntry { char call[10]; char text[26]; uint32_t ms; };
static LogEntry logs[8];
static uint8_t logN = 0;
static void addLog(const char* call, const char* text) {
  for (int i = 7; i > 0; --i) logs[i] = logs[i - 1];
  strlcpy(logs[0].call, call, sizeof(logs[0].call));
  strlcpy(logs[0].text, text, sizeof(logs[0].text));
  logs[0].ms = millis();
  if (logN < 8) logN++;
}

// ------------------------------------------------------------ órdenes
static int words(char* s, char* w[], int max) {
  int n = 0;
  for (char* p = strtok(s, " "); p && n < max; p = strtok(nullptr, " ")) w[n++] = p;
  return n;
}
static bool number(const char* s, float& v) {
  char* e;
  v = strtof(s, &e);
  return e != s && !*e && isfinite(v);
}
static bool onOff(const char* s, bool& v) {
  if (!strcasecmp(s, "on") || !strcmp(s, "1")) v = true;
  else if (!strcasecmp(s, "off") || !strcmp(s, "0")) v = false;
  else return false;
  return true;
}

static String radioText() {
  char b[40];
  snprintf(b, sizeof(b), "%.4f", cfg.radio.freq);
  for (int i = strlen(b) - 1; b[i] == '0' && b[i - 1] != '.'; --i) b[i] = 0;
  String s = b;
  snprintf(b, sizeof(b), "%g", cfg.radio.bw);
  return s + " " + b + " " + String(cfg.radio.sf) + " " + String(cfg.radio.cr);
}

// Los cuatro valores de «set radio». why: por qué no
static bool parseRadio(char* w[], int n, Snap& s, const char*& why) {
  float f, bw, sf, cr;
  why = TR("faltan: freq bw sf cr", "need: freq bw sf cr");
  if (n != 4 || !number(w[0], f) || !number(w[1], bw) || !number(w[2], sf) || !number(w[3], cr)) return false;
  why = TR("frecuencia no valida", "bad frequency");
  int band = RadioCheck::hamBand(f);
  bool g24 = f > 1000;
  if (band < 0 || !(Radio::bands() & (g24 ? Radio::BAND_2G4 : Radio::BAND_SUB))) return false;
  why = TR("otra banda: cambiala a mano", "other band: change it by hand");
  if (band != RadioCheck::hamBand(cfg.radio.freq)) return false;  // la antena es otra
  if (sf != (int)sf || cr != (int)cr || sf < 0 || cr < 0 || sf > 99 || cr > 99) sf = 0;
  switch (RadioCheck::order(f, bw, (int)sf, (int)cr)) {
    case RadioCheck::Bad::Bw: why = TR("ancho de banda no valido", "bad bandwidth"); return false;
    case RadioCheck::Bad::SfCr: why = TR("SF de 7 a 12, CR de 5 a 8", "SF 7 to 12, CR 5 to 8"); return false;
    case RadioCheck::Bad::Slow: why = TR("demasiado lento", "too slow"); return false;
    default: break;
  }
  why = TR("el LLCC68 no puede", "LLCC68 cannot");
  if (!strcmp(Radio::chipName(), "LLCC68") && ((bw < 126 && sf > 9) || (bw > 126 && bw < 251 && sf > 10) || sf > 11)) return false;
  s.freq = f;
  s.bw = bw;
  s.sf = (uint8_t)sf;
  s.cr = (uint8_t)cr;
  return true;
}

static String startTrial(const char* by, const Snap& s, const String& what, uint32_t ms) {
  strlcpy(trial.by, by, sizeof(trial.by));
  strlcpy(trial.what, what.c_str(), sizeof(trial.what));
  trial.before = take();
  trial.after = s;
  trial.ms = ms;
  trial.mine = false;
  later(Todo::Start);
  return String(TR("A PRUEBA ", "TRIAL ")) + String(ms / 60000) + " min " + trial.what;
}

static uint16_t& intervalRef() {
  return cfg.mode == OpMode::Digi ? cfg.digi.interval : cfg.tracker.smart ? cfg.tracker.slowRate : cfg.tracker.interval;
}
static char* commentRef() { return cfg.mode == OpMode::Digi ? cfg.digi.comment : cfg.tracker.comment; }

static String getText(const char* k) {
  if (!strcasecmp(k, "power")) return "power=" + String(cfg.radio.power);
  if (!strcasecmp(k, "mode")) return String("mode=") + ConfigStore::modeName(cfg.mode);
  if (!strcasecmp(k, "radio")) return "radio=" + radioText();
  if (!strcasecmp(k, "comment")) return String("comment=") + String(commentRef()).substring(0, 34);
  if (!strcasecmp(k, "interval")) return "interval=" + String(intervalRef());
  if (!strcasecmp(k, "telem")) return String("telem=") + (cfg.digi.telem ? "on" : "off");
  if (!strcasecmp(k, "digi")) return String("digi=") + (cfg.digi.on ? "on" : "off");
  if (!strcasecmp(k, "wide1")) return String("wide1=") + (cfg.digi.wide1 ? "on" : "off");
  if (!strcasecmp(k, "widen")) return String("widen=") + (cfg.digi.wideN ? "on" : "off");
  if (!strcasecmp(k, "hops")) return "hops=" + String(cfg.digi.maxHops);
  if (!strcasecmp(k, "gps")) return String("gps=") + (cfg.gps.mode ? "on" : "off");
  if (!strcasecmp(k, "igate") && Net::SUPPORTED) return String("igate=") + (cfg.igate.enabled ? "on" : "off");
  return TR("ERROR no existe", "ERROR unknown");
}

static String listPage(const String& all, const char* page) {
  // Nombres separados por espacios, partidos en páginas de 36 letras: "1/2 EA1ABC EA2XYZ"
  static const size_t W = 36;
  if (!all.length()) return TR("Vacia", "Empty");
  int want = page ? atoi(page) : 1, n = 1;
  String cur, got;
  size_t i = 0;
  while (i < all.length()) {
    int e = all.indexOf(' ', i);
    if (e < 0) e = all.length();
    String x = all.substring(i, e);
    i = e + 1;
    if (!x.length()) continue;
    if (cur.length() + x.length() + 1 > W) {
      if (n == want) got = cur;
      n++;
      cur = "";
    }
    if (cur.length()) cur += " ";
    cur += x;
  }
  if (n == want) got = cur;
  if (!got.length()) return TR("ERROR no hay esa pagina", "ERROR no such page");
  return String(want) + "/" + String(n) + " " + got;
}

static String blockCmd(char* w[], int n) {
  if (n >= 2 && !strcasecmp(w[1], "list")) {
    String all = cfg.digi.block;
    all.replace(',', ' ');
    all.replace('\n', ' ');
    return listPage(all, n > 2 ? w[2] : nullptr);
  }
  if (n != 3) return TR("ERROR block add|del|list", "ERROR block add|del|list");
  String c = w[2];
  c.toUpperCase();
  bool add = !strcasecmp(w[1], "add");
  if (!add && strcasecmp(w[1], "del")) return TR("ERROR block add|del|list", "ERROR block add|del|list");
  static char out[BlockList::SIZE];
  String all = cfg.digi.block, next;
  size_t i = 0;
  bool found = false;
  while (i < all.length()) {
    size_t e = i;
    while (e < all.length() && all[e] != ' ' && all[e] != ',' && all[e] != '\n') e++;
    String x = all.substring(i, e);
    i = e + 1;
    if (!x.length()) continue;
    if (x == c) {
      found = true;
      if (!add) continue;
    }
    if (next.length()) next += " ";
    next += x;
  }
  if (add == found) return add ? TR("Ya estaba", "Already there") : TR("ERROR no estaba", "ERROR not there");
  if (add) next += (next.length() ? " " : "") + c;
  BlockList::clean(next.c_str(), out);
  if (add && !BlockList::has(out, c.c_str())) return TR("ERROR no cabe o no vale", "ERROR full or not valid");
  strlcpy(cfg.digi.block, out, sizeof(cfg.digi.block));
  ConfigStore::save();
  return String(add ? TR("Bloqueada ", "Blocked ") : TR("Quitada ", "Removed ")) + c;
}

static String setCmd(const char* from, char* w[], int n, const char* rest) {
  if (n < 3) return TR("ERROR falta el valor", "ERROR value missing");
  const char *k = w[1], *v = w[2];
  float f;
  bool b;
  // Directas: no pueden dejar al nodo sin contestar
  if (!strcasecmp(k, "comment")) {
    String c = String(rest).substring(0, 33);
    strlcpy(commentRef(), c.c_str(), 48);
    ConfigStore::save();
    return String("OK ") + getText("comment").substring(0, 40);
  }
  if (!strcasecmp(k, "interval")) {
    float lo = cfg.mode == OpMode::Digi ? 600 : 60;
    if (!number(v, f) || f < lo || f > 43200) return TR("ERROR segundos: de ", "ERROR seconds: ") + String((int)lo) + TR(" a 43200", " to 43200");
    intervalRef() = (uint16_t)f;
    ConfigStore::save();
    return String("OK ") + getText("interval");
  }
  if (!strcasecmp(k, "telem")) {
    if (!onOff(v, b)) return "ERROR on|off";
    cfg.digi.telem = b;
    ConfigStore::save();
    return String("OK ") + getText("telem");
  }
  // A prueba
  if (trial.on || todo == Todo::Start) return String(TR("ERROR antes ok o cancel: ", "ERROR first ok or cancel: ")) + trial.what;
  Snap s = take();
  if (!strcasecmp(k, "radio")) {
    const char* why;
    if (!parseRadio(w + 2, n - 2, s, why)) return String("ERROR ") + why;
    if (sameRadio(s, take())) return TR("Ya estaba asi", "Already so");
    return startTrial(from, s, "radio", TRIAL_RADIO_MS);
  }
  if (!strcasecmp(k, "power")) {
    if (!number(v, f) || f != (int)f || f < Radio::minPower() || f > Radio::maxPower())
      return String("ERROR ") + String(Radio::minPower()) + TR(" a ", " to ") + String(Radio::maxPower()) + " dBm";
    s.power = (int8_t)f;
  } else if (!strcasecmp(k, "mode")) {
    // Sin «solo RX»: el nodo dejaría de contestar y no habría vuelta atrás
    if (!ConfigStore::parseMode(v, s.mode)) return "ERROR digi|tracker|tracker_digi";
  } else if (!strcasecmp(k, "wide1") || !strcasecmp(k, "widen") || !strcasecmp(k, "gps") || !strcasecmp(k, "igate")) {
    if (!onOff(v, b)) return "ERROR on|off";
    if (!strcasecmp(k, "wide1")) s.wide1 = b;
    else if (!strcasecmp(k, "widen")) s.wideN = b;
    else if (!strcasecmp(k, "gps")) s.gps = b ? (cfg.gps.mode ? cfg.gps.mode : 1) : 0;
    else if (!Net::SUPPORTED) return TR("ERROR sin WiFi", "ERROR no WiFi");
    else s.igate = b;
  } else if (!strcasecmp(k, "hops")) {
    if (!number(v, f) || f != (int)f || f < 1 || f > 7) return "ERROR 1-7";
    s.maxHops = (uint8_t)f;
  } else {
    return TR("ERROR no se cambia por radio", "ERROR not settable by radio");
  }
  return startTrial(from, s, String(k) + "=" + v, TRIAL_MS);
}

static String runOrder(const char* from, const char* order) {
  char s[AdmLink::TEXT_MAX + 1];
  strlcpy(s, order, sizeof(s));
  char* w[8];
  int n = words(s, w, 8);
  if (!n) return "ERROR";
  const char* c = w[0];
  if (!strcasecmp(c, "status")) return statusText(AdmLink::ORDER_MAX);
  if (!strcasecmp(c, "heard")) return heardText(AdmLink::ORDER_MAX, true);
  if (!strcasecmp(c, "ping")) return pingText(rxPath, rxRssi, rxSnr);
  if (!strcasecmp(c, "get") && n == 2) return getText(w[1]);
  if (!strcasecmp(c, "log")) {
    int i = n > 1 ? atoi(w[1]) : 1;
    if (i < 1 || i > logN) return TR("Nada", "Nothing");
    const LogEntry& e = logs[i - 1];
    return String(e.call) + " " + String((millis() - e.ms) / 60000) + "m " + e.text;
  }
  addLog(from, order);
  Comms::log(String(TR("Orden por radio de ", "Radio order from ")) + from + ": " + order);
  Display::flash(TR("ORDEN POR RADIO", "RADIO ORDER"), String(from) + ": " + w[0], 4000);

  if (!strcasecmp(c, "beacon") && cfg.mode != OpMode::Tracker && !cfg.digi.on) return TR("ERROR parado: antes digi on", "ERROR stopped: digi on first");
  if (!strcasecmp(c, "beacon")) return App::beaconNow() ? TR("Baliza en camino", "Beacon going out") : TR("ERROR sin posicion o sin TX", "ERROR no position or no TX");
  if (!strcasecmp(c, "block")) return blockCmd(w, n);
  if (!strcasecmp(c, "set")) {
    // El comentario puede llevar espacios: va tal cual detrás de «set comment »
    const char* rest = n > 2 ? order + (w[2] - s) : "";
    return setCmd(from, w, n, rest);
  }
  if (!strcasecmp(c, "digi") && n == 2) {
    bool b;
    if (!onOff(w[1], b)) return "ERROR on|off";
    if (cfg.mode == OpMode::Tracker) return TR("ERROR no es un digi", "ERROR not a digi");
    if (trial.on || todo == Todo::Start) return String(TR("ERROR antes ok o cancel: ", "ERROR first ok or cancel: ")) + trial.what;
    if (cfg.digi.on == b) return TR("Ya estaba asi", "Already so");
    Snap t = take();
    t.digiOn = b;
    return startTrial(from, t, String("digi=") + (b ? "on" : "off"), TRIAL_MS);
  }
  if (!strcasecmp(c, "ok")) {
    if (!trial.on || trial.mine) return TR("ERROR nada a prueba", "ERROR nothing on trial");
    trial.on = false;
    if (ConfigStore::save()) return String(TR("GUARDADO ", "SAVED ")) + trial.what;
    trial.on = true;  // sigue a prueba: se deshará solo
    return String(TR("ERROR al guardar ", "ERROR saving ")) + trial.what;
  }
  if (!strcasecmp(c, "cancel")) {
    if ((!trial.on || trial.mine) && todo != Todo::Start) return TR("ERROR nada a prueba", "ERROR nothing on trial");
    if (trial.on) later(Todo::Revert);
    else todo = Todo::None;
    return String(TR("DESHECHO ", "UNDONE ")) + trial.what;
  }
  if (!strcasecmp(c, "reboot")) {
    later(Todo::Reboot);
    return TR("Reiniciando", "Restarting");
  }
  if (!strcasecmp(c, "end")) {
    later(Todo::Close);
    return TR("Sesion cerrada", "Session closed");
  }
  if (!strcasecmp(c, "admin") && n >= 2) {
    const VaultData& d = Vault::data();
    if (!strcasecmp(w[1], "list")) {
      String all;
      for (uint8_t i = 0; i < d.adminN; ++i) all += String(d.admins[i].call) + " ";
      return listPage(all, n > 2 ? w[2] : nullptr);
    }
    if (!strcasecmp(w[1], "del") && n == 3) {
      if (!strcasecmp(w[2], from)) return TR("ERROR no a ti mismo", "ERROR not yourself");
      if (d.adminN < 2) return TR("ERROR es el ultimo", "ERROR it is the last one");
      // El primero de la lista es el dueño: un equipo robado no puede echarlo por radio
      if (!strcasecmp(w[2], d.admins[0].call)) return TR("ERROR es el primero: por USB", "ERROR it is the first: use USB");
      if (!Vault::delPeer(true, w[2])) return TR("ERROR no esta", "ERROR not there");
      if (!strcasecmp(trial.by, w[2])) {  // y lo que tuviera a prueba
        if (todo == Todo::Start) todo = Todo::None;
        else if (trial.on && !trial.mine) later(Todo::Revert);
      }
      return String(TR("Quitado ", "Removed ")) + w[2];
    }
  }
  return TR("ERROR orden desconocida", "ERROR unknown order");
}

// ------------------------------------------------------------ enlaces con la sesión
static bool nodeSend(void*, const char* to, const char* text) { return App::sendService(to, text, cfg.path, "adm"); }
static bool clientSend(void*, const char* to, const char* text) { return App::sendService(to, text, clientPath.c_str(), "adm"); }

static bool allowed(void*, const char* call) {
  return Vault::data().remote && !Vault::damaged() && !Vault::pinDefault() && Vault::find(true, call);
}
static bool freshOpen(void*, const char* call, uint32_t count) { return Vault::freshOpen(call, count); }
static uint32_t counter(void*) { return Vault::nextOpen(); }

static bool keyFor(void*, const char* call, uint8_t k[32]) {
  if (!allowed(nullptr, call)) return false;
  const VaultData::Peer* p = Vault::find(true, call);
  return AdmLink::deriveKey(k, Vault::data().priv, p->pub, p->pub, Vault::publicKey());
}

static void nodeRun(void*, const char* from, const char* order, char* reply, size_t n) {
  strlcpy(reply, runOrder(from, order).c_str(), n);
}

static String lastOrder;
static Snap wanted;       // valores del último «set radio» que hemos mandado
static bool wantRadio = false;

static void emit(const char* what, uint8_t num, const char* text) {
  JsonDocument d;
  d["evt"] = "adm";
  d["what"] = what;
  if (num) d["n"] = num;
  if (text && *text) d["text"] = text;
  if (num) d["order"] = lastOrder;
  stateJson(d.as<JsonObject>());
  Comms::emit(d);
}

static void follow() {
  trial.before = take();
  trial.after = trial.before;
  trial.after.freq = wanted.freq; trial.after.bw = wanted.bw; trial.after.sf = wanted.sf; trial.after.cr = wanted.cr;
  trial.ms = TRIAL_RADIO_MS;
  trial.mine = true;
  strlcpy(trial.what, TR("radio para seguir al nodo", "radio to follow node"), sizeof(trial.what));
  trialStart();
}

static void clientEvent(void*, AdmLink::Client::Event e, uint8_t num, const char* text) {
  using E = AdmLink::Client::Event;
  switch (e) {
    case E::Opened: emit("opened", 0, ""); break;
    case E::OpenFailed: emit("nosession", 0, ""); break;
    case E::Expired: emit("expired", 0, ""); break;
    case E::Lost: emit("lost", num, ""); break;
    case E::Reply:
      // El nodo se va a la radio nueva: vamos detrás. Confirmado o deshecho, volvemos a la nuestra
      if (wantRadio && (!strncmp(text, "A PRUEBA", 8) || !strncmp(text, "TRIAL", 5)) && !trial.on) follow();
      else if (trial.on && trial.mine && (lastOrder == "ok" || lastOrder == "cancel") && strncmp(text, "ERROR", 5)) trialCancel();
      wantRadio = false;
      if (lastOrder == "end") client.close();
      emit("reply", num, text);
      break;
  }
}

void begin() {
  AdmLink::Node::Hooks n = {nullptr, Vault::random, nodeSend, keyFor, nodeRun, allowed, freshOpen};
  node.begin(n);
  AdmLink::Client::Hooks c = {nullptr, Vault::random, clientSend, clientEvent, counter};
  client.begin(c);
}

void tick() {
  uint32_t now = millis();
  digiPerHour();
  client.tick(now);
  if (todo != Todo::None && ((now - todoAt > 1500 && !App::txWaiting()) || now - todoAt > 20000)) {
    Todo t = todo;
    todo = Todo::None;
    if (t == Todo::Start) trialStart();
    else if (t == Todo::Revert) trialCancel();
    else if (t == Todo::Close) node.close();
    else if (t == Todo::Reboot) {
      delay(100);
      Platform::reboot();
    }
  }
  if (trial.on && now - trial.at >= trial.ms) {
    bool mine = trial.mine;
    trialCancel();
    if (mine) emit("untuned", 0, "");
  }
}

bool onMessage(const String& from, const String& text, const String& path, float rssi, float snr) {
  if (!AdmLink::isAdm(text.c_str()) || text.indexOf(" SIG ") < 0) return false;
  rxPath = path;
  rxRssi = rssi;
  rxSnr = snr;
  String me = ConfigStore::myCall();
  if (!client.onMessage(from.c_str(), me.c_str(), text.c_str(), millis()) && !st.lowBat)
    node.onMessage(from.c_str(), me.c_str(), text.c_str(), millis());
  return true;
}

// ------------------------------------------------------------ como administrador
bool open(const String& to, const String& path, const char*& why) {
  why = TR("sin transmitir no se puede administrar (solo RX o bateria baja)", "cannot administer without TX (RX only or low battery)");
  if (!ConfigStore::canTransmit() || st.lowBat) return false;
  why = TR("cambia antes el PIN de fabrica", "change the factory PIN first");
  if (Vault::pinDefault()) return false;
  why = TR("ese nodo no esta en tu lista", "that node is not in your list");
  const VaultData::Peer* p = Vault::find(false, to.c_str());
  if (!p) return false;
  why = TR("claves danadas", "keys damaged");
  uint8_t k[32];
  if (Vault::damaged() || !AdmLink::deriveKey(k, Vault::data().priv, p->pub, Vault::publicKey(), p->pub)) return false;
  clientPath = path;
  clientPath.toUpperCase();
  wantRadio = false;
  why = TR("no ha salido por radio", "not sent by radio");
  bool ok = client.open(ConfigStore::myCall().c_str(), p->call, k, millis());
  Crypto::wipe(k, 32);
  return ok;
}

bool order(const String& text, const char*& why) {
  String t = text;
  t.trim();
  wantRadio = false;
  if (t.startsWith("set radio ")) {
    char s[64];
    strlcpy(s, t.c_str() + 10, sizeof(s));
    char* w[5];
    int n = words(s, w, 5);
    wanted = take();
    if (!parseRadio(w, n, wanted, why)) return false;  // si este equipo no puede, no podría seguirlo
    wantRadio = true;
  }
  why = client.waiting() ? TR("espera a la respuesta anterior", "wait for the previous reply")
                         : TR("sin sesion, o la orden es muy larga", "no session, or order too long");
  if (!client.order(t.c_str(), millis())) return false;
  lastOrder = t;
  return true;
}

void close() {
  client.close();
  wantRadio = false;
}

bool tune(const String& radio, const char*& why) {
  if (trial.on && trial.mine) trialCancel();
  if (!radio.length()) return true;  // vuelve a la suya
  why = TR("hay otro cambio a prueba", "another change is on trial");
  if (trial.on || todo == Todo::Start) return false;
  char s[64];
  strlcpy(s, radio.c_str(), sizeof(s));
  char* w[5];
  int n = words(s, w, 5);
  wanted = take();
  if (!parseRadio(w, n, wanted, why)) return false;
  follow();
  return true;
}

void stateJson(JsonObject o) {
  using S = AdmLink::Client::State;
  uint32_t now = millis();
  o["state"] = client.state() == S::Open ? "open" : client.state() == S::Opening ? "opening" : "closed";
  if (client.state() != S::Closed) {
    o["node"] = client.node();
    o["left"] = client.leftMs(now) / 1000;
    o["wait"] = client.waiting();
    o["try"] = client.tries();
  }
  if (trial.on) {
    JsonObject t = o["trial"].to<JsonObject>();
    t["what"] = trial.what;
    t["mine"] = trial.mine;
    t["left"] = (trial.ms - (now - trial.at)) / 1000;
    if (trial.mine) t["radio"] = radioText();
  }
}

}  // namespace Admin
