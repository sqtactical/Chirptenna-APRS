// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "config.h"
#include "admin.h"
#include "aprs.h"
#include "backup.h"
#include "platform.h"
#include "radio_check.h"
#include "vault.h"
#include <new>

// Memoria interna: InternalFS (LittleFS de Adafruit) en nRF52, LittleFS en ESP32
#if defined(CHIRP_ESP32)
#include <LittleFS.h>
#include <nvs_flash.h>
#else
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
using namespace Adafruit_LittleFS_Namespace;
#endif

Config cfg;
static const char* CFG_FILE = "/chirptenna.json";

namespace {

void setStr(char* dst, size_t n, JsonVariantConst v, bool upper = false) {
  if (!v.is<const char*>()) return;
  strlcpy(dst, v.as<const char*>(), n);
  if (upper)
    for (char* p = dst; *p; ++p) *p = toupper(*p);
}
void setChar(char& dst, JsonVariantConst v) {
  if (v.is<const char*>() && v.as<const char*>()[0]) dst = v.as<const char*>()[0];
}
template <typename T>
bool setNum(T& dst, JsonVariantConst v) {
  if (v.isNull()) return false;
  T nv = v.as<T>();
  bool changed = nv != dst;
  dst = nv;
  return changed;
}
// Segundos entre balizas, siempre dentro de sus límites (también lo que ya estuviera guardado)
void setSecs(uint16_t& dst, JsonVariantConst v, uint16_t lo) {
  double n = v.is<double>() ? v.as<double>() : 0;
  dst = RadioCheck::seconds(n > 1e6 ? 1000000 : (int64_t)n, dst, lo);
}
String ch(char c) { return String(c); }

const char* MASK = "********";
// Contraseñas: no se cambian si llega la máscara
void setSecret(char* dst, size_t n, JsonVariantConst v) {
  if (v.is<const char*>() && strcmp(v.as<const char*>(), MASK)) strlcpy(dst, v.as<const char*>(), n);
}

#if defined(CHIRP_ESP32)
bool fsBegin() { return LittleFS.begin(true); }  // si no hay sistema de ficheros, lo crea
bool fsWrite(const char* name, const String& data) {
  File f = LittleFS.open(name, "w");
  if (!f) return false;
  f.print(data);
  f.close();
  return true;
}
bool fsRead(const char* name, String& data) {
  if (!LittleFS.exists(name)) return false;
  File f = LittleFS.open(name, "r");
  if (!f) return false;
  data = f.readString();
  f.close();
  return true;
}
void fsFormat() {
  LittleFS.format();
  // Todo lo de la NVS menos las claves, que así tienen siempre una copia entera
  static char spaces[24][NVS_KEY_NAME_MAX_SIZE];
  int n = 0;
  for (nvs_iterator_t it = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY); it;) {
    nvs_entry_info_t e;
    nvs_entry_info(it, &e);
    bool seen = !strcmp(e.namespace_name, "chirpkeys");
    for (int i = 0; i < n; ++i) seen |= !strcmp(e.namespace_name, spaces[i]);
    if (!seen && n < 24) strlcpy(spaces[n++], e.namespace_name, NVS_KEY_NAME_MAX_SIZE);
    it = nvs_entry_next(it);
  }
  for (int i = 0; i < n; ++i) {
    nvs_handle_t h;
    if (nvs_open(spaces[i], NVS_READWRITE, &h) != ESP_OK) continue;
    nvs_erase_all(h);
    nvs_commit(h);
    nvs_close(h);
  }
}
#else
bool fsBegin() { return InternalFS.begin(); }
bool fsWrite(const char* name, const String& data) {
  InternalFS.remove(name);
  File f(InternalFS);
  if (!f.open(name, FILE_O_WRITE)) return false;
  f.write((const uint8_t*)data.c_str(), data.length());
  f.close();
  return true;
}
bool fsRead(const char* name, String& data) {
  File f(InternalFS);
  if (!f.open(name, FILE_O_READ)) return false;
  data = "";
  while (f.available()) data += (char)f.read();
  f.close();
  return true;
}
void fsFormat() { InternalFS.format(); }
#endif

}  // namespace

namespace ConfigStore {

const char* modeName(OpMode m) {
  switch (m) {
    case OpMode::Digi: return "digi";
    case OpMode::TrackerDigi: return "tracker_digi";
    default: return "tracker";
  }
}

bool parseMode(const char* s, OpMode& m) {
  if (!s) return false;
  if (!strcmp(s, "tracker")) m = OpMode::Tracker;
  else if (!strcmp(s, "digi")) m = OpMode::Digi;
  else if (!strcmp(s, "tracker_digi")) m = OpMode::TrackerDigi;
  else return false;
  return true;
}

String myCall() {
  String c = cfg.callsign;
  if (cfg.ssid) c += "-" + String(cfg.ssid);
  return c;
}

bool canTransmit() { return cfg.txEnabled && Aprs::callsignValid(cfg.callsign); }

void toJson(JsonObject o, bool secrets) {
  Admin::hold(true);  // un cambio a prueba por radio no se guarda ni se enseña como definitivo
  o["callsign"] = cfg.callsign;
  o["ssid"] = cfg.ssid;
  o["mode"] = modeName(cfg.mode);
  o["tx"] = cfg.txEnabled;
  o["path"] = cfg.path;

  JsonObject r = o["radio"].to<JsonObject>();
  r["freq"] = cfg.radio.freq;
  r["bw"] = cfg.radio.bw;
  r["sf"] = cfg.radio.sf;
  r["cr"] = cfg.radio.cr;
  r["power"] = cfg.radio.power;
  r["preamble"] = cfg.radio.preamble;
  r["sync"] = cfg.radio.sync;
  r["boosted"] = cfg.radio.boostedRx;
  r["pa24"] = cfg.radio.pa24;

  JsonObject t = o["tracker"].to<JsonObject>();
  t["table"] = ch(cfg.tracker.table);
  t["symbol"] = ch(cfg.tracker.symbol);
  t["comment"] = cfg.tracker.comment;
  t["smart"] = cfg.tracker.smart;
  t["interval"] = cfg.tracker.interval;
  t["slowRate"] = cfg.tracker.slowRate;
  t["fastRate"] = cfg.tracker.fastRate;
  t["lowSpeed"] = cfg.tracker.lowSpeed;
  t["highSpeed"] = cfg.tracker.highSpeed;
  t["turnMin"] = cfg.tracker.turnMin;
  t["turnSlope"] = cfg.tracker.turnSlope;
  t["minDistWalk"] = cfg.tracker.minDistWalk;
  t["minDistBike"] = cfg.tracker.minDistBike;
  t["minDistCar"] = cfg.tracker.minDistCar;
  t["turnTimeWalk"] = cfg.tracker.turnTimeWalk;
  t["turnTimeBike"] = cfg.tracker.turnTimeBike;
  t["turnTimeCar"] = cfg.tracker.turnTimeCar;
  t["minSats"] = cfg.tracker.minSats;
  t["compressed"] = cfg.tracker.compressed;
  t["altitude"] = cfg.tracker.altitude;
  t["battery"] = cfg.tracker.battery;
  t["sensors"] = cfg.tracker.sensors;
  t["autoSymbol"] = cfg.tracker.autoSymbol;
  t["symWalk"] = cfg.tracker.symWalk;
  t["symBike"] = cfg.tracker.symBike;
  t["symCar"] = cfg.tracker.symCar;
  t["bikeKmh"] = cfg.tracker.bikeKmh;
  t["carKmh"] = cfg.tracker.carKmh;

  JsonObject d = o["digi"].to<JsonObject>();
  d["table"] = ch(cfg.digi.table);
  d["symbol"] = ch(cfg.digi.symbol);
  d["comment"] = cfg.digi.comment;
  d["interval"] = cfg.digi.interval;
  d["lat"] = cfg.digi.lat;
  d["lon"] = cfg.digi.lon;
  d["alt"] = cfg.digi.alt;
  d["useGps"] = cfg.digi.useGps;
  d["wide1"] = cfg.digi.wide1;
  d["wideN"] = cfg.digi.wideN;
  d["maxHops"] = cfg.digi.maxHops;
  d["dupeSec"] = cfg.digi.dupeSec;
  d["delayMs"] = cfg.digi.delayMs;
  d["alias"] = cfg.digi.alias;
  d["wx"] = cfg.digi.wx;
  d["telem"] = cfg.digi.telem;
  d["telemInterval"] = cfg.digi.telemInterval;
  d["block"] = cfg.digi.block;
  d["on"] = cfg.digi.on;
  o["query"]["on"] = cfg.query.on;

  JsonObject g = o["gps"].to<JsonObject>();
  g["mode"] = cfg.gps.mode;
  g["baud"] = cfg.gps.baud;
  g["fixTimeout"] = cfg.gps.fixTimeout;

  JsonObject bt = o["battery"].to<JsonObject>();
  bt["multiplier"] = cfg.battery.multiplier;
  bt["lowCut"] = cfg.battery.lowCut;
  bt["lowV"] = cfg.battery.lowV;
  bt["resumeV"] = cfg.battery.resumeV;
  bt["steps"] = cfg.battery.steps;
  bt["sleepV"] = cfg.battery.sleepV;

  JsonObject s = o["display"].to<JsonObject>();
  s["type"] = cfg.display.type;
  s["timeout"] = cfg.display.timeout;
  s["flip"] = cfg.display.flip;
  s["contrast"] = cfg.display.contrast;
  s["tz"] = cfg.display.tz;
  s["dst"] = cfg.display.dst;

  o["ble"]["enabled"] = cfg.ble.enabled;
  o["ble"]["kiss"] = cfg.ble.kiss;
  o["sos"]["noCall"] = cfg.sos.noCall;
  o["msg"]["popup"] = cfg.msg.popup;
  JsonArray q = o["msg"]["quick"].to<JsonArray>();
  for (auto& s : cfg.msg.quick) q.add(s);
  o["usb"]["kiss"] = cfg.usb.kiss;

  JsonObject w = o["wifi"].to<JsonObject>();
  w["enabled"] = cfg.wifi.enabled;
  w["ssid"] = cfg.wifi.ssid;
  w["pass"] = secrets || !cfg.wifi.pass[0] ? cfg.wifi.pass : MASK;
  JsonObject ig = o["igate"].to<JsonObject>();
  ig["enabled"] = cfg.igate.enabled;
  ig["server"] = cfg.igate.server;
  ig["port"] = cfg.igate.port;
  ig["passcode"] = cfg.igate.passcode;
  ig["filter"] = cfg.igate.filter;
  ig["rfToIs"] = cfg.igate.rfToIs;
  ig["isToRf"] = cfg.igate.isToRf;
  ig["beacon"] = cfg.igate.beacon;
  ig["beaconSec"] = cfg.igate.beaconSec;
  ig["comment"] = cfg.igate.comment;
  JsonObject n = o["net"].to<JsonObject>();
  n["kissTcp"] = cfg.net.kissTcp;
  n["http"] = cfg.net.http;
  n["apiKey"] = secrets || !cfg.net.apiKey[0] ? cfg.net.apiKey : MASK;
  Admin::hold(false);
}

static bool radioBad = false;
bool radioRejected() { return radioBad; }

bool fromJson(JsonObjectConst o) {
  bool radioChanged = false;
  radioBad = false;
  setStr(cfg.callsign, sizeof(cfg.callsign), o["callsign"], true);
  setNum(cfg.ssid, o["ssid"]);
  if (cfg.ssid > 15) cfg.ssid = 0;
  OpMode m;
  if (parseMode(o["mode"] | (const char*)nullptr, m)) cfg.mode = m;
  setNum(cfg.txEnabled, o["tx"]);
  setStr(cfg.path, sizeof(cfg.path), o["path"], true);

  JsonObjectConst r = o["radio"];
  if (!r.isNull()) {
    float freq = cfg.radio.freq, bw = cfg.radio.bw;
    int sf = cfg.radio.sf, cr = cfg.radio.cr;
    setNum(freq, r["freq"]);
    setNum(bw, r["bw"]);
    setNum(sf, r["sf"]);
    setNum(cr, r["cr"]);
    if (RadioCheck::settings(freq, bw, sf, cr) != RadioCheck::Bad::No) {
      radioBad = true;
    } else {
      radioChanged |= freq != cfg.radio.freq || bw != cfg.radio.bw || sf != cfg.radio.sf || cr != cfg.radio.cr;
      cfg.radio.freq = freq;
      cfg.radio.bw = bw;
      cfg.radio.sf = (uint8_t)sf;
      cfg.radio.cr = (uint8_t)cr;
    }
    radioChanged |= setNum(cfg.radio.power, r["power"]);
    radioChanged |= setNum(cfg.radio.preamble, r["preamble"]);
    cfg.radio.preamble = constrain(cfg.radio.preamble, (uint16_t)6, (uint16_t)64);
    radioChanged |= setNum(cfg.radio.sync, r["sync"]);
    radioChanged |= setNum(cfg.radio.boostedRx, r["boosted"]);
    radioChanged |= setNum(cfg.radio.pa24, r["pa24"]);
  }

  JsonObjectConst t = o["tracker"];
  if (!t.isNull()) {
    setChar(cfg.tracker.table, t["table"]);
    setChar(cfg.tracker.symbol, t["symbol"]);
    setStr(cfg.tracker.comment, sizeof(cfg.tracker.comment), t["comment"]);
    setNum(cfg.tracker.smart, t["smart"]);
    setSecs(cfg.tracker.interval, t["interval"], RadioCheck::MIN_TRACKER);
    setSecs(cfg.tracker.slowRate, t["slowRate"], RadioCheck::MIN_TRACKER);
    setSecs(cfg.tracker.fastRate, t["fastRate"], RadioCheck::MIN_FAST);
    setNum(cfg.tracker.lowSpeed, t["lowSpeed"]);
    setNum(cfg.tracker.highSpeed, t["highSpeed"]);
    setNum(cfg.tracker.turnMin, t["turnMin"]);
    setNum(cfg.tracker.turnSlope, t["turnSlope"]);
    setNum(cfg.tracker.minDistWalk, t["minDistWalk"]);
    setNum(cfg.tracker.minDistBike, t["minDistBike"]);
    setNum(cfg.tracker.minDistCar, t["minDistCar"]);
    setNum(cfg.tracker.turnTimeWalk, t["turnTimeWalk"]);
    setNum(cfg.tracker.turnTimeBike, t["turnTimeBike"]);
    setNum(cfg.tracker.turnTimeCar, t["turnTimeCar"]);
    setNum(cfg.tracker.minSats, t["minSats"]);
    for (uint16_t* d : {&cfg.tracker.minDistWalk, &cfg.tracker.minDistBike, &cfg.tracker.minDistCar})
      if (*d > 2000) *d = 2000;
    for (uint16_t* s : {&cfg.tracker.turnTimeWalk, &cfg.tracker.turnTimeBike, &cfg.tracker.turnTimeCar})
      *s = constrain(*s, (uint16_t)5, (uint16_t)600);
    if (cfg.tracker.minSats > 12) cfg.tracker.minSats = 12;
    setNum(cfg.tracker.compressed, t["compressed"]);
    setNum(cfg.tracker.altitude, t["altitude"]);
    setNum(cfg.tracker.battery, t["battery"]);
    setNum(cfg.tracker.sensors, t["sensors"]);
    setNum(cfg.tracker.autoSymbol, t["autoSymbol"]);
    setStr(cfg.tracker.symWalk, sizeof(cfg.tracker.symWalk), t["symWalk"]);
    setStr(cfg.tracker.symBike, sizeof(cfg.tracker.symBike), t["symBike"]);
    setStr(cfg.tracker.symCar, sizeof(cfg.tracker.symCar), t["symCar"]);
    setNum(cfg.tracker.bikeKmh, t["bikeKmh"]);
    setNum(cfg.tracker.carKmh, t["carKmh"]);
    if (cfg.tracker.carKmh <= cfg.tracker.bikeKmh) cfg.tracker.carKmh = cfg.tracker.bikeKmh + 1;
  }

  JsonObjectConst d = o["digi"];
  if (!d.isNull()) {
    setChar(cfg.digi.table, d["table"]);
    setChar(cfg.digi.symbol, d["symbol"]);
    setStr(cfg.digi.comment, sizeof(cfg.digi.comment), d["comment"]);
    setSecs(cfg.digi.interval, d["interval"], RadioCheck::MIN_DIGI);
    setNum(cfg.digi.lat, d["lat"]);
    setNum(cfg.digi.lon, d["lon"]);
    setNum(cfg.digi.alt, d["alt"]);
    setNum(cfg.digi.useGps, d["useGps"]);
    setNum(cfg.digi.wide1, d["wide1"]);
    setNum(cfg.digi.wideN, d["wideN"]);
    setNum(cfg.digi.maxHops, d["maxHops"]);
    setNum(cfg.digi.dupeSec, d["dupeSec"]);
    setNum(cfg.digi.delayMs, d["delayMs"]);
    setStr(cfg.digi.alias, sizeof(cfg.digi.alias), d["alias"], true);
    if (d["block"].is<const char*>()) BlockList::clean(d["block"].as<const char*>(), cfg.digi.block);
    setNum(cfg.digi.wx, d["wx"]);
    setNum(cfg.digi.on, d["on"]);
    setNum(cfg.digi.telem, d["telem"]);
    setSecs(cfg.digi.telemInterval, d["telemInterval"], RadioCheck::MIN_DIGI);  // es un canal compartido
  }

  JsonObjectConst g = o["gps"];
  if (!g.isNull()) {
    setNum(cfg.gps.mode, g["mode"]);
    if (cfg.gps.mode > 3) cfg.gps.mode = 1;  // 0 sin GPS, 1 on, 2 ahorro, 3 siempre encendido
    setNum(cfg.gps.baud, g["baud"]);
    setNum(cfg.gps.fixTimeout, g["fixTimeout"]);
    if (cfg.gps.fixTimeout < 30) cfg.gps.fixTimeout = 30;
  }
  JsonObjectConst bt = o["battery"];
  if (!bt.isNull()) {
    setNum(cfg.battery.multiplier, bt["multiplier"]);
    setNum(cfg.battery.lowCut, bt["lowCut"]);
    setNum(cfg.battery.lowV, bt["lowV"]);
    setNum(cfg.battery.resumeV, bt["resumeV"]);
    // límites sensatos para una LiPo / LiFePO4 y histéresis de al menos 0,1 V
    cfg.battery.lowV = constrain(cfg.battery.lowV, 2.8f, 4.0f);
    if (cfg.battery.resumeV < cfg.battery.lowV + 0.1f) cfg.battery.resumeV = cfg.battery.lowV + 0.1f;
    if (cfg.battery.resumeV > 4.2f) cfg.battery.resumeV = 4.2f;
    setNum(cfg.battery.steps, bt["steps"]);
    if (cfg.battery.steps != 2) cfg.battery.steps = 1;
    setNum(cfg.battery.sleepV, bt["sleepV"]);
    cfg.battery.sleepV = constrain(cfg.battery.sleepV, 2.7f, cfg.battery.lowV - 0.1f);
  }
  JsonObjectConst s = o["display"];
  if (!s.isNull()) {
    setNum(cfg.display.type, s["type"]);
    setNum(cfg.display.timeout, s["timeout"]);
    setNum(cfg.display.flip, s["flip"]);
    setNum(cfg.display.contrast, s["contrast"]);
    setNum(cfg.display.tz, s["tz"]);
    setNum(cfg.display.dst, s["dst"]);
  }
  if (!o["ble"].isNull()) {
    setNum(cfg.ble.enabled, o["ble"]["enabled"]);
    setNum(cfg.ble.kiss, o["ble"]["kiss"]);
  }
  if (!o["query"].isNull()) setNum(cfg.query.on, o["query"]["on"]);
  if (!o["sos"].isNull()) setNum(cfg.sos.noCall, o["sos"]["noCall"]);
  if (!o["msg"].isNull()) {
    setNum(cfg.msg.popup, o["msg"]["popup"]);
    JsonArrayConst q = o["msg"]["quick"];
    if (!q.isNull()) {
      for (uint8_t i = 0; i < Config::QUICK_N; ++i) {
        char* s = cfg.msg.quick[i];
        setStr(s, Config::QUICK_LEN, q[i]);
        if (q[i].isNull()) s[0] = 0;  // la lista nueva es más corta: el resto, vacío
        // '|', '~' y '{' no valen en un mensaje APRS ('{' abriría el número de mensaje)
        for (char* p = s; *p; ++p)
          if (*p == '|' || *p == '~' || *p == '{') *p = ' ';
      }
    }
  }
  if (!o["usb"].isNull()) setNum(cfg.usb.kiss, o["usb"]["kiss"]);
  JsonObjectConst w = o["wifi"];
  if (!w.isNull()) {
    setNum(cfg.wifi.enabled, w["enabled"]);
    setStr(cfg.wifi.ssid, sizeof(cfg.wifi.ssid), w["ssid"]);
    setSecret(cfg.wifi.pass, sizeof(cfg.wifi.pass), w["pass"]);
  }
  JsonObjectConst ig = o["igate"];
  if (!ig.isNull()) {
    setNum(cfg.igate.enabled, ig["enabled"]);
    setStr(cfg.igate.server, sizeof(cfg.igate.server), ig["server"]);
    setNum(cfg.igate.port, ig["port"]);
    if (!cfg.igate.port) cfg.igate.port = 14580;
    setNum(cfg.igate.passcode, ig["passcode"]);
    if (cfg.igate.passcode < -1 || cfg.igate.passcode > 32767) cfg.igate.passcode = -1;
    setStr(cfg.igate.filter, sizeof(cfg.igate.filter), ig["filter"]);
    setNum(cfg.igate.rfToIs, ig["rfToIs"]);
    setNum(cfg.igate.isToRf, ig["isToRf"]);
    setNum(cfg.igate.beacon, ig["beacon"]);
    setSecs(cfg.igate.beaconSec, ig["beaconSec"], RadioCheck::MIN_DIGI);  // APRS-IS: no más de 1 cada 10 min
    setStr(cfg.igate.comment, sizeof(cfg.igate.comment), ig["comment"]);
  }
  JsonObjectConst n = o["net"];
  if (!n.isNull()) {
    setNum(cfg.net.kissTcp, n["kissTcp"]);
    setNum(cfg.net.http, n["http"]);
    setSecret(cfg.net.apiKey, sizeof(cfg.net.apiKey), n["apiKey"]);
  }
  // Sin indicativo válido no se puede activar TX, venga de donde venga la orden
  if (!Aprs::callsignValid(cfg.callsign)) cfg.txEnabled = false;
  return radioChanged;
}

// Cada guardado lleva un número. Al arrancar vale el más alto entero, no siempre el fichero: si solo
// se pudo escribir la copia, sin él volvería lo de antes
static uint32_t rev = 0;
static uint32_t savedHash = 0;  // lo último que quedó bien en los dos sitios (0 = no se sabe)

static uint32_t hashOf(const String& s) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < s.length(); ++i) h = (h ^ (uint8_t)s[i]) * 16777619u;
  return h ? h : 1;
}

bool save() {
  JsonDocument doc;
  toJson(doc.to<JsonObject>());
  String out;
  serializeJson(doc, out);
  uint32_t h = hashOf(out);
  if (h == savedHash) return true;  // nada nuevo: no se gasta la memoria
  doc["rev"] = ++rev;
  out = "";
  serializeJson(doc, out);
  // Primero el fichero y luego la copia: se corte cuando se corte, una de las dos está entera
  String back;
  bool file = fsWrite(CFG_FILE, out) && fsRead(CFG_FILE, back) && back == out;
  bool copy = Backup::write(out);
  savedHash = file && copy ? h : 0;
  return file || copy;
}

static bool fromBackup = false;
bool restored() { return fromBackup; }

static bool isConfig(const String& s, JsonDocument& d) { return !deserializeJson(d, s) && d.is<JsonObject>(); }

bool begin() {
  bool fs = fsBegin();
  String in, copy;
  JsonDocument doc, dcopy;
  bool a = fs && fsRead(CFG_FILE, in) && isConfig(in, doc);
  bool b = Backup::read(copy) && isConfig(copy, dcopy);
  uint32_t ra = a ? doc["rev"] | 0u : 0, rb = b ? dcopy["rev"] | 0u : 0;
  rev = ra > rb ? ra : rb;
  if (a && (!b || ra >= rb)) {
    fromJson(doc.as<JsonObjectConst>());
    Backup::write(in);  // la primera vez tras actualizar, o si un corte pilló a la copia
    return true;
  }
  if (b) {
    fromJson(dcopy.as<JsonObjectConst>());
    fromBackup = !a;
  }
  return save();  // rehace el fichero (la primera vez, con los valores de fábrica)
}

void factoryReset() {
  Admin::trialCancel();  // que no vuelvan luego los valores de antes de la prueba
  // En su sitio: una copia entera en la pila son 1,5 KB de los 4 del nRF52
  cfg.~Config();
  new (&cfg) Config();
  save();
}

void eraseAll() {
  Backup::erase();
  fsFormat();
  savedHash = 0;
  Vault::rewrite();
}

}  // namespace ConfigStore
