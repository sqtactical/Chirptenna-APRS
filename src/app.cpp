// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "lang.h"
#include "admin.h"
#include "app.h"
#include "airtime.h"
#include "aprs.h"
#include "board.h"
#include "comms.h"
#include "digi.h"
#include "display.h"
#include "lowbat.h"
#include "net.h"
#include "platform.h"
#include "power.h"
#include "query.h"
#include "peripherals.h"
#include "radio.h"
#include "radio_check.h"
#include "state.h"

Status st;

namespace App {

// ------------------------------------------------------------ cola de envío
// Lo que repite el digi (tras su retardo) y lo propio que encontró el canal ocupado
struct Pending { String tnc2; const char* kind; TxWait::Kind wait; uint32_t born, due; bool used; };
static Pending queue[8];

// GPS apagado a mano (3 pulsaciones): no se guarda; al reiniciar vuelve a lo configurado
static bool gpsUserOff = false;
static bool sosActive();  // cuenta atrás o repeticiones pendientes

static bool enqueue(const String& tnc2, const char* kind, TxWait::Kind wait, uint32_t delayMs) {
  Pending* slot = nullptr;
  for (auto& q : queue) {
    if (q.used && q.tnc2 == tnc2) return true;  // ya está esperando (p.ej. un mensaje que se repite)
    if (!q.used && !slot) slot = &q;
  }
  // Llena: el SOS le quita el sitio a otro que no lo sea
  if (!slot && wait == TxWait::Kind::Sos)
    for (auto& q : queue)
      if (q.wait != TxWait::Kind::Sos) { slot = &q; break; }
  if (!slot) return false;
  uint32_t now = millis();
  *slot = {tnc2, kind, wait, now, now + delayMs, true};
  return true;
}

// ¿Puede salir ahora? El SOS, aunque el equipo esté en solo escucha (ver sosAllowed) o con la
// batería baja; el último aviso de batería (Last), también con la batería baja.
static bool txAllowed(TxWait::Kind wait) {
  // bandOk: p.ej. 2,4 GHz configurado en un SX1262 -> sólo escucha en su banda
  if (!Radio::ready() || !Radio::bandOk()) return false;
  if (wait == TxWait::Kind::Sos) return true;
  return ConfigStore::canTransmit() && (!st.lowBat || wait == TxWait::Kind::Last);
}

static Radio::Tx sendNow(const String& tnc2, const char* kind, TxWait::Act act) {
  if (act != TxWait::Act::Now && Radio::receiving()) return Radio::Tx::Busy;
#ifdef PIN_LED1
  digitalWrite(PIN_LED1, LED_STATE_ON);
#endif
  Radio::Tx r = Radio::send(tnc2, act);
#ifdef PIN_LED1
  digitalWrite(PIN_LED1, !LED_STATE_ON);
#endif
  if (r == Radio::Tx::Busy) return r;
  Aprs::Packet p;
  if (Aprs::parse(tnc2, p)) Digi::remember(Aprs::dupeHash(p));
  if (r == Radio::Tx::Sent) {
    st.tx++;
    st.lastTx = tnc2;
    Comms::emitTx(tnc2, kind);
    Net::ownTx(tnc2);  // iGate: lo nuestro también a APRS-IS
  }
  return r;
}

// Envía ya o, con el canal ocupado, lo deja en la cola (true también: saldrá en cuanto pueda, y
// entonces se avisa con el evento «tx»)
static bool transmit(const String& tnc2, const char* kind, TxWait::Kind wait = TxWait::Kind::Own) {
  if (!txAllowed(wait)) return false;
  Radio::Tx r = sendNow(tnc2, kind, TxWait::Act::Listen);
  if (r != Radio::Tx::Busy) return r == Radio::Tx::Sent;
  if (!enqueue(tnc2, kind, wait, Radio::backoffMs(wait == TxWait::Kind::Sos))) return false;
  Comms::log(TR("Canal ocupado: sale en cuanto quede libre", "Channel busy: it goes out as soon as it clears"));
  return true;
}

bool canReply() { return txAllowed(TxWait::Kind::Own); }

bool sendService(const char* to, const char* text, const char* path, const char* kind) {
  char addr[10];
  snprintf(addr, sizeof(addr), "%-9s", to);
  String p = ConfigStore::myCall() + ">" CHIRP_TOCALL;
  if (path && *path) p += String(",") + path;
  return transmit(p + "::" + addr + ":" + text, kind);
}

// Digi parado (por radio o en la configuración): ni repite ni baliza
static bool digiStopped() { return cfg.mode != OpMode::Tracker && !cfg.digi.on; }

bool txWaiting() {
  for (auto& q : queue)
    if (q.used && q.wait != TxWait::Kind::Digi) return true;
  return false;
}

// ------------------------------------------------------------ posición del digi por GPS
// Un digi fijo no debe "bailar" en el mapa: se promedian 2 min de fijaciones y la posición
// se congela. Sólo se recalcula si el equipo se aleja más de 200 m durante 5 min seguidos.
static const uint32_t DPOS_AVG_MS = 120000, DPOS_AWAY_MS = 300000;
static const float DPOS_AWAY_M = 200;
static struct {
  bool locked = false;
  double lat = 0, lon = 0, sLat = 0, sLon = 0;
  float alt = 0, sAlt = 0;
  uint16_t n = 0;
  uint32_t startMs = 0, awaySince = 0, lastSample = 0;
} dpos;

static void digiPosReset() {
  dpos.locked = false;
  dpos.n = 0;
  dpos.sLat = dpos.sLon = 0;
  dpos.sAlt = 0;
  dpos.startMs = dpos.awaySince = 0;
}

static void digiPosTick() {
  if (cfg.mode != OpMode::Digi || !cfg.digi.useGps) return;
  if (!Gps::hasFix() || Gps::sats() < 5) return;  // sólo fijaciones decentes
  uint32_t now = millis();
  if (now - dpos.lastSample < 1000) return;
  dpos.lastSample = now;
  if (!dpos.locked) {
    if (!dpos.n) dpos.startMs = now;
    dpos.sLat += Gps::lat();
    dpos.sLon += Gps::lon();
    dpos.sAlt += Gps::altM();
    dpos.n++;
    if (now - dpos.startMs >= DPOS_AVG_MS && dpos.n >= 30) {
      dpos.lat = dpos.sLat / dpos.n;
      dpos.lon = dpos.sLon / dpos.n;
      dpos.alt = dpos.sAlt / dpos.n;
      dpos.locked = true;
      st.lastBeaconMs = 0;  // balizar enseguida con la posición nueva
      Comms::log(TR("Digi: posicion GPS fijada (", "Digi: GPS position fixed (") + String(dpos.n) + TR(" muestras)", " samples)"));
    }
    return;
  }
  float m = Aprs::distanceKm(dpos.lat, dpos.lon, Gps::lat(), Gps::lon()) * 1000.0f;
  if (m <= DPOS_AWAY_M) {
    dpos.awaySince = 0;
  } else if (!dpos.awaySince) {
    dpos.awaySince = now;
  } else if (now - dpos.awaySince >= DPOS_AWAY_MS) {
    Comms::log(TR("Digi: desplazado ", "Digi: moved ") + String((int)m) + TR(" m, recalculando posicion", " m, recalculating position"));
    digiPosReset();
  }
}

// ------------------------------------------------------------ posición propia
static bool myPosition(double& lat, double& lon, float& altM) {
  if (cfg.mode == OpMode::Digi) {
    if (cfg.digi.useGps && dpos.locked) {
      lat = dpos.lat; lon = dpos.lon; altM = dpos.alt;
      return true;
    }
    // sin GPS (o aún promediando): la posición fija de la configuración, si la hay
  } else if (Gps::hasFix()) {
    lat = Gps::lat(); lon = Gps::lon(); altM = Gps::altM();
    return true;
  }
  if (cfg.digi.lat != 0 || cfg.digi.lon != 0) {
    lat = cfg.digi.lat; lon = cfg.digi.lon; altM = cfg.digi.alt;
    return true;
  }
  return false;
}

static String header() {
  String h = ConfigStore::myCall() + ">" CHIRP_TOCALL;
  if (cfg.path[0]) h += String(",") + cfg.path;
  return h + ":";
}

static String telemetryComment(bool alt, float altM) {
  String c;
  char b[24];
  if (alt) { snprintf(b, sizeof(b), "/A=%06ld", lround(altM * 3.28084f)); c += b; }
  if (cfg.tracker.battery && Battery::volts() > 1) {
    snprintf(b, sizeof(b), " Bat=%.2fV", Battery::volts()); c += b;
  }
  if (cfg.tracker.sensors) {
    if (Sensors::hasTemp()) { snprintf(b, sizeof(b), " T=%.1fC", Sensors::tempC()); c += b; }
    if (Sensors::hasHum()) { snprintf(b, sizeof(b), " H=%.0f%%", Sensors::hum()); c += b; }
    if (Sensors::hasPress()) { snprintf(b, sizeof(b), " P=%.1fhPa", Sensors::hPa()); c += b; }
  }
  return c;
}

// ------------------------------------------------------------ símbolo según velocidad
// Andando / bici / coche. Sólo cambia tras 60 s seguidos en la nueva franja, para que un
// semáforo o una cuesta no hagan saltar el icono. El SSID no se toca.
enum : uint8_t { BAND_NONE = 255 };
static uint8_t symBand = BAND_NONE, symCand = BAND_NONE;
static uint32_t symCandSince = 0, symLastCheck = 0;
static const uint32_t SYM_HOLD_MS = 60000;

static void symbolTick() {
  if (!cfg.tracker.autoSymbol || !Gps::hasFix()) return;
  uint32_t now = millis();
  if (now - symLastCheck < 1000) return;
  symLastCheck = now;
  float v = Gps::speedKmh();
  uint8_t target = v < cfg.tracker.bikeKmh ? 0 : v < cfg.tracker.carKmh ? 1 : 2;
  if (symBand == BAND_NONE) { symBand = target; return; }
  if (target == symBand) { symCand = BAND_NONE; return; }
  if (target != symCand) { symCand = target; symCandSince = now; return; }
  if (now - symCandSince >= SYM_HOLD_MS) {
    symBand = target;
    symCand = BAND_NONE;
    static const char* const N[] = {TR("andando", "walking"), TR("bici", "bike"), TR("coche", "car")};
    Comms::log(String(TR("Simbolo automatico: ", "Auto symbol: ")) + N[target]);
  }
}

static void mySymbol(char& table, char& sym) {
  table = cfg.tracker.table;
  sym = cfg.tracker.symbol;
  if (!cfg.tracker.autoSymbol || symBand == BAND_NONE) return;
  const char* s = symBand == 0 ? cfg.tracker.symWalk : symBand == 1 ? cfg.tracker.symBike : cfg.tracker.symCar;
  if (strlen(s) == 2) { table = s[0]; sym = s[1]; }
}

// Posición y rumbo de la última baliza del tracker (para la distancia mínima y los giros)
static double lastBLat = 0, lastBLon = 0;
static float lastCourse = 0;
static bool lastBValid = false;

static bool trackerBeacon() {
  if (!Gps::hasFix()) return false;
  double lat = Gps::lat(), lon = Gps::lon();
  float spd = Gps::speedKmh(), crs = Gps::course();
  char table, sym;
  mySymbol(table, sym);
  String body;
  if (cfg.tracker.compressed) {
    body = Aprs::compressedPosition(lat, lon, table, sym, (int)crs, spd, spd > 2);
  } else {
    body = Aprs::uncompressedPosition(lat, lon, table, sym);
    char cs[10];
    snprintf(cs, sizeof(cs), "%03d/%03d", ((int)crs) % 360, (int)lround(spd / 1.852f));
    body += cs;
  }
  body += cfg.tracker.comment;
  body += telemetryComment(cfg.tracker.altitude, Gps::altM());
  if (!transmit(header() + body, "beacon")) return false;
  lastBLat = lat;
  lastBLon = lon;
  lastCourse = crs;
  lastBValid = true;
  return true;
}

static bool digiBeacon() {
  double lat, lon;
  float alt;
  if (!myPosition(lat, lon, alt)) return false;
  String body;
  if (cfg.digi.wx && (Sensors::hasTemp() || Sensors::hasPress())) {
    body = Aprs::weather(lat, lon, Sensors::hasTemp(), Sensors::tempC(), Sensors::hasHum(),
                         Sensors::hum(), Sensors::hasPress(), Sensors::hPa());
    body += cfg.digi.comment;
  } else {
    body = Aprs::uncompressedPosition(lat, lon, cfg.digi.table, cfg.digi.symbol);
    body += cfg.digi.comment;
    if (alt) {
      char b[16];
      snprintf(b, sizeof(b), " /A=%06ld", lround(alt * 3.28084f));
      body += b;
    }
  }
  // El digi baliza sin path para no inundar la red
  return transmit(ConfigStore::myCall() + ">" CHIRP_TOCALL ":" + body, "beacon");
}

bool beaconNow() {
  bool ok = (cfg.mode == OpMode::Digi) ? digiBeacon() : trackerBeacon();
  if (ok) st.lastBeaconMs = st.beaconSentMs = millis();
  return ok;
}

// ------------------------------------------------------------ SmartBeaconing
// Como CA2RXU y Meshtastic: la velocidad y los giros solo cuentan si de verdad te has movido
// (distancia mínima desde la última baliza, por perfil) y con satélites suficientes. Si no,
// solo sale la baliza lenta, que hace de «sigo aquí». Así el ruido del GPS a cubierto no
// dispara balizas cada pocos segundos.
static uint32_t lastTurnMs = 0;

static uint8_t speedProfile(float spd) {  // 0 andando, 1 bici, 2 coche
  return spd < cfg.tracker.bikeKmh ? 0 : spd < cfg.tracker.carKmh ? 1 : 2;
}

static float metersFromLastBeacon() {
  if (!lastBValid) return 1e9f;
  const double k = 0.017453292519943295;  // grados a radianes
  double dLat = (Gps::lat() - lastBLat) * k;
  double dLon = (Gps::lon() - lastBLon) * k * cos((Gps::lat() + lastBLat) * 0.5 * k);
  return (float)(6371000.0 * sqrt(dLat * dLat + dLon * dLon));
}

// ¿Cuenta el movimiento? Satélites suficientes y distancia mínima de su perfil
static bool reallyMoving(float spd) {
  auto& t = cfg.tracker;
  if (t.minSats && Gps::sats() < t.minSats) return false;
  uint8_t p = speedProfile(spd);
  uint16_t minD = p == 0 ? t.minDistWalk : p == 1 ? t.minDistBike : t.minDistCar;
  return metersFromLastBeacon() >= minD;
}

// Intervalo según la velocidad, nunca más largo que el lento (antes, justo por encima de la
// velocidad baja, salía más largo que parado: 60 × 90 / 5 = 1080 s > 900 s)
static uint32_t smartRate(float spd, bool moving) {
  auto& t = cfg.tracker;
  if (!moving || spd < t.lowSpeed) return t.slowRate;
  if (spd > t.highSpeed) return t.fastRate;
  uint32_t r = (uint32_t)(t.fastRate * (float)t.highSpeed / spd);
  if (r < RadioCheck::MIN_FAST) r = RadioCheck::MIN_FAST;
  return r < t.slowRate ? r : t.slowRate;
}

static bool smartBeaconDue() {
  uint32_t since = (millis() - st.lastBeaconMs) / 1000;
  if (!Gps::hasFix()) return false;
  if (st.lastBeaconMs == 0) return true;
  float spd = Gps::speedKmh();
  auto& t = cfg.tracker;
  bool moving = reallyMoving(spd);
  if (since >= smartRate(spd, moving)) return true;

  if (moving && spd > t.lowSpeed) {
    float turn = fabs(Gps::course() - lastCourse);
    if (turn > 180) turn = 360 - turn;
    float threshold = t.turnMin + t.turnSlope / spd;
    uint8_t p = speedProfile(spd);
    uint32_t minT = p == 0 ? t.turnTimeWalk : p == 1 ? t.turnTimeBike : t.turnTimeCar;
    if (turn > threshold && since >= minT && millis() - lastTurnMs > minT * 1000UL) {
      lastTurnMs = millis();
      return true;
    }
  }
  return false;
}

// GPS que no se apaga nunca: modo «siempre encendido», o una placa sin pin para cortarlo
// (entonces «encendido» y «ahorro» no pueden apagarlo de verdad)
static bool gpsAlwaysOn() {
  return cfg.gps.mode == 3 || (cfg.gps.mode != 0 && !Gps::canSwitch());
}

// GPS en ahorro (sólo con intervalo fijo > 3 min; el smart necesita el GPS siempre encendido)
static bool gpsSaver() {
  return cfg.gps.mode == 2 && !gpsAlwaysOn() && !cfg.tracker.smart && cfg.tracker.interval > 180 &&
         !gpsUserOff && cfg.mode != OpMode::Digi;
}

static uint32_t gpsOnSince = 0;
static const uint32_t GPS_LEAD_MS = 90000;  // se enciende 90 s antes de la baliza

static void trackerTick() {
  bool due;
  if (cfg.tracker.smart) {
    due = smartBeaconDue();
  } else {
    uint32_t interval = max(cfg.tracker.interval, RadioCheck::MIN_TRACKER) * 1000UL;
    uint32_t elapsed = millis() - st.lastBeaconMs;
    bool timeDue = st.lastBeaconMs == 0 || elapsed >= interval;
    due = timeDue && Gps::hasFix();
    if (gpsSaver() && !sosActive()) {
      bool needGps = st.lastBeaconMs == 0 || elapsed + GPS_LEAD_MS >= interval;
      if (needGps && !Gps::powered()) { Gps::setPower(true); gpsOnSince = millis(); }
      if (!needGps && Gps::powered()) Gps::setPower(false);
      // Como Meshtastic: si no fija a tiempo, se apaga y esta baliza se omite (no se envía
      // una posición vieja). En el primer arranque se da el doble de margen (arranque en frío).
      uint32_t limit = GPS_LEAD_MS + cfg.gps.fixTimeout * 1000UL * (st.lastBeaconMs == 0 ? 2 : 1);
      if (timeDue && !due && Gps::powered() && millis() - gpsOnSince >= limit) {
        Gps::setPower(false);
        st.lastBeaconMs = millis();  // siguiente intento en el próximo intervalo
        st.gpsSkipped++;
        Comms::log(TR("GPS sin fijar a tiempo: baliza omitida", "GPS fix timed out: beacon skipped"));
        return;
      }
    }
  }
  // Si la anterior no ha salido (la radio falla), no se insiste en cada vuelta
  static uint32_t failedAt = 0;
  if (failedAt && millis() - failedAt < 30000) return;
  failedAt = 0;
  if (!due) return;
  // Aviso en pantalla mientras sale (a SF12 la transmisión dura un par de segundos)
  // En e-ink no: serían dos refrescos seguidos; allí se ve en «Última baliza»
  if (!Display::eink()) {
    Display::flash(TR("BALIZA", "BEACON"), TR("Enviando posición", "Sending position"), 2500);
    Display::update();
  }
  if (!beaconNow()) failedAt = millis() | 1;
  else if (gpsSaver()) Gps::setPower(false);
}

int secondsToBeacon() {
  if (!ConfigStore::canTransmit() || st.lowBat || digiStopped()) return -1;
  uint32_t rate;
  if (cfg.mode == OpMode::Digi) {
    rate = cfg.digi.interval;
    if (!st.lastBeaconMs) return millis() > 30000 ? 0 : (30000 - millis()) / 1000;
  } else {
    // en ahorro el GPS está apagado entre balizas: la cuenta atrás sigue igualmente
    if (!Gps::hasFix() && !(gpsSaver() && st.lastBeaconMs)) return -1;
    if (!st.lastBeaconMs) return 0;
    if (!cfg.tracker.smart) {
      rate = cfg.tracker.interval;
    } else {
      float spd = Gps::speedKmh();
      rate = smartRate(spd, reallyMoving(spd));
    }
  }
  uint32_t since = (millis() - st.lastBeaconMs) / 1000;
  return since >= rate ? 0 : (int)(rate - since);
}

static void digiTick() {
  uint32_t interval = max(cfg.digi.interval, RadioCheck::MIN_DIGI) * 1000UL;
  bool first = st.lastBeaconMs == 0 && millis() > 30000;
  if (first || (st.lastBeaconMs && millis() - st.lastBeaconMs >= interval)) {
    if (!beaconNow()) st.lastBeaconMs = millis();  // reintenta en el próximo intervalo
  }
}

// ------------------------------------------------------------ telemetría del digi
// Formato APRS 1.0 (cap. 13): T#nnn con 5 analógicos de 0 a 255 y 8 bits. Las etiquetas,
// unidades y escalas van en mensajes a uno mismo (PARM, UNIT, EQNS, BITS); aprs.fi las usa
// para las gráficas. Se mandan al empezar y luego cada 6 telemetrías, una cada 10 s para no
// ocupar el canal de golpe. Sin path, como la baliza del digi.
//   A1 batería (V)     = 0,02·x       (0..5,1 V)
//   A2 temperatura (C) = 0,5·x − 50   (−50..77,5 °C; la del sensor, o la del chip si no hay)
//   A3 paquetes oídos en el intervalo, A4 repetidos (hasta 255)
//   A5 uso del canal en la última hora (%) = 0,5·x
// Los bits van a 0 (con batería baja el digi no transmite, así que no tendría sentido avisarlo).
static const uint8_t TELEM_DEFS_EVERY = 6;
static const uint32_t TELEM_DEF_GAP_MS = 10000;
static struct {
  uint16_t seq = 0;
  uint32_t lastMs = 0, rx0 = 0, digi0 = 0;
  uint8_t sinceDefs = TELEM_DEFS_EVERY;  // la primera vez, con definiciones
  uint8_t defsLeft = 0;
  uint32_t defNextAt = 0;
} tel;

static String toSelf(const char* text) {
  String addr = ConfigStore::myCall();
  while (addr.length() < 9) addr += ' ';
  return ConfigStore::myCall() + ">" CHIRP_TOCALL "::" + addr + ":" + text;
}

static uint8_t clamp255(float v) { return (uint8_t)constrain((int)lroundf(v), 0, 255); }

static bool telemSend() {
  float t = Sensors::hasTemp() ? Sensors::tempC() : Platform::cpuTempC();
  uint32_t rx = st.rx - tel.rx0, dg = st.digi - tel.digi0;
  char b[64];
  snprintf(b, sizeof(b), "T#%03u,%03u,%03u,%03u,%03u,%03u,00000000", tel.seq,
           clamp255(Battery::volts() / 0.02f), clamp255((t + 50) / 0.5f), rx > 255 ? 255u : (unsigned)rx,
           dg > 255 ? 255u : (unsigned)dg, clamp255(Airtime::channelPct() / 0.5f));
  if (!transmit(ConfigStore::myCall() + ">" CHIRP_TOCALL ":" + b, "telem")) return false;
  tel.seq = (tel.seq + 1) % 1000;
  tel.rx0 = st.rx;
  tel.digi0 = st.digi;
  return true;
}

static void telemTick() {
  uint32_t now = millis();
  if (tel.defsLeft && (int32_t)(now - tel.defNextAt) >= 0) {
    static const char* const DEFS[] = {
        TR("PARM.Bat,Temp,RxPkt,Digi,Canal", "PARM.Batt,Temp,RxPkt,Digi,ChUse"),
        "UNIT.V,C,pkt,pkt,%",
        "EQNS.0,0.02,0,0,0.5,-50,0,1,0,0,1,0,0,0.5,0",
        "BITS.00000000," CHIRP_NAME_SHORT};
    transmit(toSelf(DEFS[4 - tel.defsLeft]), "telem");
    tel.defsLeft--;
    tel.defNextAt = now + TELEM_DEF_GAP_MS;
  }
  // La primera, 2 min después de la primera baliza del digi (que sale a los 30 s)
  uint32_t interval = cfg.digi.telemInterval * 1000UL;
  bool due = tel.lastMs ? now - tel.lastMs >= interval : now > 150000;
  if (!due) return;
  tel.lastMs = now;  // si no sale (canal, radio), se reintenta en el próximo intervalo
  if (!telemSend()) return;
  if (++tel.sinceDefs >= TELEM_DEFS_EVERY) {
    tel.sinceDefs = 0;
    tel.defsLeft = 4;
    tel.defNextAt = now + TELEM_DEF_GAP_MS;
  }
}

// ------------------------------------------------------------ recepción
static void addHeard(const Aprs::Packet& p, float rssi, float snr) {
  Heard h{};
  strlcpy(h.call, p.src.c_str(), sizeof(h.call));
  h.rssi = rssi;
  h.snr = snr;
  h.ms = millis();
  h.viaDigi = p.path.indexOf('*') >= 0;
  h.distKm = -1;
  h.bearing = -1;
  double la, lo, mla, mlo;
  float malt;
  if (Aprs::positionOf(p, la, lo) && myPosition(mla, mlo, malt)) {
    h.distKm = Aprs::distanceKm(mla, mlo, la, lo);
    h.bearing = Aprs::bearingDeg(mla, mlo, la, lo);
  }
  // quitar entrada previa del mismo indicativo
  int n = st.heardN;
  for (int i = 0; i < n; ++i) {
    if (!strcmp(st.heard[i].call, h.call)) {
      for (int j = i; j < n - 1; ++j) st.heard[j] = st.heard[j + 1];
      n--;
      break;
    }
  }
  const int cap = sizeof(st.heard) / sizeof(st.heard[0]);
  if (n == cap) n--;
  for (int j = n; j > 0; --j) st.heard[j] = st.heard[j - 1];
  st.heard[0] = h;
  st.heardN = n + 1;
}

// ------------------------------------------------------------ SOS de otros
// Path del SOS propio, sea cual sea el configurado: el máximo recomendado en APRS
#define SOS_PATH "WIDE1-1,WIDE2-2"

static const uint32_t SOS_REALERT_MS = 10UL * 60 * 1000;  // el mismo, tras darlo por visto

static void checkSosRx(const Aprs::Packet& p, float rssi) {
  if (!Aprs::isEmergency(p)) return;
  if (p.src.equalsIgnoreCase(ConfigStore::myCall()) || p.src.equalsIgnoreCase(sosCall())) return;
  SosHeard& s = st.sosRx;
  uint32_t now = millis();
  bool same = s.valid && p.src.equalsIgnoreCase(s.call);
  // Uno nuevo avisa siempre; el mismo (repetido por digis o balizas seguidas) sólo vuelve a
  // avisar si ya se había visto hace más de 10 min.
  bool alert = !same || s.alert || (now - s.ackMs > SOS_REALERT_MS);
  strlcpy(s.call, p.src.c_str(), sizeof(s.call));
  s.valid = true;
  s.ms = now;
  s.rssi = rssi;
  double la, lo, mla, mlo;
  float malt;
  if (Aprs::positionOf(p, la, lo)) {
    s.hasPos = true;
    s.lat = la;
    s.lon = lo;
  } else if (!same) {
    s.hasPos = false;
  }
  s.distKm = s.bearing = -1;
  if (s.hasPos && myPosition(mla, mlo, malt)) {
    s.distKm = Aprs::distanceKm(mla, mlo, s.lat, s.lon);
    s.bearing = Aprs::bearingDeg(mla, mlo, s.lat, s.lon);
  }
  char b[64];
  if (s.hasPos)
    snprintf(b, sizeof(b), TR("SOS RECIBIDO de %s en %.5f %.5f", "SOS RECEIVED from %s at %.5f %.5f"), s.call, s.lat, s.lon);
  else
    snprintf(b, sizeof(b), TR("SOS RECIBIDO de %s (sin posicion)", "SOS RECEIVED from %s (no position)"), s.call);
  Comms::log(b);
  if (alert && !s.alert) {
    s.alert = true;
    s.alertMs = now;
    Display::sosRxAlert();
  }
}

static void sosRxAck() {
  st.sosRx.alert = false;
  st.sosRx.ackMs = millis();
#ifdef PIN_LED1
  digitalWrite(PIN_LED1, !LED_STATE_ON);
#endif
  Display::sosRxAck();
}

// ------------------------------------------------------------ mensajes para nosotros
static void ledConfirm(uint8_t n);
static void outAck(const String& from, const String& id, bool rej);

// De dónde viene: oído por radio; de Internet, pasado a radio por un iGate; o de nuestro APRS-IS
enum class Src : uint8_t { Rf, Third, Is };

// El acuse vuelve por donde llegó el mensaje. Lo de Internet, nunca por radio: cualquiera del mundo
// podría tener al iGate transmitiendo. Y por radio, con un tope para todos juntos
static void sendAck(const Aprs::Packet& p, const String& id, Src from) {
  if (from == Src::Is) {
    Net::sendIs(ConfigStore::myCall() + ">" CHIRP_TOCALL ",TCPIP*:" + Aprs::ackFor(p.src, id));
    return;
  }
  static uint32_t at = 0;
  static uint8_t n = 0;
  if (!n || millis() - at >= 300000UL) {
    at = millis();
    n = 0;
  }
  if (n >= 10) return;
  n++;
  transmit(header() + Aprs::ackFor(p.src, id), "ack");
}

// dupe: copia de otro ya oído
static void checkMessage(const Aprs::Packet& p, Src from, bool dupe = false) {
  const bool rf = from == Src::Rf;
  if (!Aprs::callsignValid(cfg.callsign)) return;
  Aprs::Msg m;
  if (!Aprs::parseMessage(p, m)) return;
  String me = ConfigStore::myCall();
  if (!m.to.equalsIgnoreCase(me) || p.src.equalsIgnoreCase(me)) return;
  // Administración y preguntas: dos caminos separados, y solo por radio. La administración lleva
  // su propia cuenta de copias y reintentos
  if (!m.ack && !m.rej && rf && Admin::onMessage(p.src, m.text, p.path, st.lastRssi, st.lastSnr)) return;
  if (dupe) return;
  if (!m.ack && !m.rej && rf && Query::onMessage(p.src, m.text, p.path, st.lastRssi, st.lastSnr)) {
    if (m.id.length()) sendAck(p, m.id, from);
    return;
  }
  if (m.ack || m.rej) {
    Comms::log(String(m.ack ? TR("Acuse (ack) de ", "Ack from ") : TR("Rechazo (rej) de ", "Reject from ")) + p.src +
               " {" + m.id + "}");
    outAck(p.src, m.id, m.rej);
    return;
  }
  // Acuse siempre que lleve número, también si es una repetición (el que lo manda no nos
  // oyó el primer ack). transmit() ya respeta solo escucha y batería baja.
  if (m.id.length()) sendAck(p, m.id, from);
  // ¿Repetición de uno que ya tenemos?
  for (uint8_t i = 0; i < st.msgN; ++i) {
    const InMsg& o = st.msgs[i];
    if (p.src.equalsIgnoreCase(o.from) && m.text == o.text && m.id == o.id) return;
  }
  const uint8_t cap = sizeof(st.msgs) / sizeof(st.msgs[0]);
  uint8_t n = st.msgN < cap ? st.msgN : cap - 1;
  for (int j = n; j > 0; --j) st.msgs[j] = st.msgs[j - 1];
  InMsg& x = st.msgs[0];
  strlcpy(x.from, p.src.c_str(), sizeof(x.from));
  strlcpy(x.text, m.text.c_str(), sizeof(x.text));
  strlcpy(x.id, m.id.c_str(), sizeof(x.id));
  x.ms = millis();
  x.unread = true;
  st.msgN = n + 1;
  Comms::log(String(TR("Mensaje de ", "Message from ")) + p.src + ": " + m.text);
  ledConfirm(3);
  Display::onMessage();
}

static void handleRx() {
  String raw;
  float rssi, snr;
  if (!Radio::receive(raw, rssi, snr)) return;
  Aprs::Packet p;
  if (!Aprs::parse(raw, p)) {
    Comms::log(TR("RX no APRS (", "RX non-APRS (") + String(raw.length()) + " bytes)");
    return;
  }
  st.rx++;
  st.lastRx = Aprs::toTnc2(p);
  st.lastRssi = rssi;
  st.lastSnr = snr;
  addHeard(p, rssi, snr);
  Comms::emitRx(st.lastRx, rssi, snr);
  Comms::kissRxPacket(p);
  Net::rfPacket(p);  // iGate: radio -> APRS-IS
#ifdef PIN_LED1
  digitalWrite(PIN_LED1, LED_STATE_ON);
  delay(20);
  digitalWrite(PIN_LED1, !LED_STATE_ON);
#endif

  uint32_t h = Aprs::dupeHash(p);
  bool dupe = Digi::isDupe(h, cfg.digi.dupeSec * 1000UL);
  Digi::remember(h);
  bool digiOn = cfg.mode == OpMode::Digi || cfg.mode == OpMode::TrackerDigi;
  if (digiOn && dupe) st.dupes++;
  Display::onRx(p.src, st.heard[0].distKm);
  checkSosRx(p, rssi);
  // La copia repetida por un digi no cuenta (ni se acusa otra vez). Lo que un iGate pasa de Internet
  // va envuelto: se mira el de dentro, que nunca llega a la administración ni a las preguntas
  Aprs::Packet inner;
  if (Aprs::unwrap(p, inner)) checkMessage(inner, Src::Third, dupe);
  else checkMessage(p, Src::Rf, dupe);
  if (!digiOn || digiStopped() || dupe || !ConfigStore::canTransmit() || st.lowBat) return;

  Aprs::Packet out;
  if (Aprs::isEmergency(p) && Digi::sosFresh(p.src)) {
    // SOS: siempre una vez, y sin el retardo base (sólo un poco de azar para no pisarse con
    // otros digis que lo oyeron a la vez)
    if (Digi::processSos(p, ConfigStore::myCall(), out))
      enqueue(Aprs::toTnc2(out), "digi", TxWait::Kind::Sos, random(cfg.digi.delayMs / 2 + 1));
  } else if (Digi::process(p, ConfigStore::myCall(), out)) {
    enqueue(Aprs::toTnc2(out), "digi", TxWait::Kind::Digi, cfg.digi.delayMs + random(cfg.digi.delayMs / 2 + 1));
  }
}

static void handleQueue() {
  // Uno por vuelta, para leer lo recibido entre envío y envío: primero los SOS y luego el que
  // más lleva esperando
  Pending* q = nullptr;
  uint32_t now = millis();
  for (auto& x : queue) {
    if (!x.used || (int32_t)(now - x.due) < 0) continue;
    bool xs = x.wait == TxWait::Kind::Sos, qs = q && q->wait == TxWait::Kind::Sos;
    if (!q || (xs && !qs) || (xs == qs && (int32_t)(q->born - x.born) > 0)) q = &x;
  }
  if (!q) return;
  // Un paquete ajeno solo espera lo que dura la ventana de duplicados: más tarde, los demás
  // digis lo tomarían por nuevo y lo volverían a repetir
  uint32_t digiMax = (cfg.digi.dupeSec < 10 ? 10 : cfg.digi.dupeSec) * 1000UL;
  TxWait::Act act = TxWait::act(q->wait, now - q->born, digiMax);
  bool digi = !strcmp(q->kind, "digi");
  if (act == TxWait::Act::Drop || !txAllowed(q->wait) || (digi && !ConfigStore::canTransmit())) {
    if (act == TxWait::Act::Drop) Comms::log(TR("Canal ocupado: paquete sin repetir", "Channel busy: packet not repeated"));
    q->used = false;
    return;
  }
  Radio::Tx r = sendNow(q->tnc2, q->kind, act);
  if (r == Radio::Tx::Busy) {
    q->due = millis() + Radio::backoffMs(q->wait == TxWait::Kind::Sos);
    return;
  }
  if (r == Radio::Tx::Sent && digi) {
    st.digi++;
    st.lastDigiMs = millis();
    int gt = q->tnc2.indexOf('>');
    strlcpy(st.lastDigi, q->tnc2.substring(0, gt > 0 ? gt : 0).c_str(), sizeof(st.lastDigi));
  }
  q->used = false;
}

// ------------------------------------------------------------ modos
static void applyGpsPolicy() {
  if (gpsAlwaysOn()) {  // ni el digi sin GPS ni el botón lo apagan
    gpsUserOff = false;
    Gps::setPower(true);
    return;
  }
  bool want = cfg.gps.mode != 0 && !gpsUserOff;
  if (cfg.mode == OpMode::Digi && (!cfg.digi.useGps || st.lowBat)) want = false;
  Gps::setPower(want);
}

// Batería baja sin transmitir. Digi: GPS y sensores fuera. Tracker: el GPS se enciende cada
// 15 min hasta que fija, para tener una posición reciente en la pantalla, la app y el SOS.
static const uint32_t LOW_GPS_EVERY_MS = 15UL * 60 * 1000;
static uint32_t lowGpsMs = 0;  // cuándo se encendió por última vez

static void applyPowerPolicy() {
  Sensors::sleep(st.lowBat && cfg.mode == OpMode::Digi);
  applyGpsPolicy();
  lowGpsMs = millis();
}

static void lowGpsTick() {
  if (!st.lowBat || cfg.mode == OpMode::Digi || cfg.gps.mode == 0 || gpsAlwaysOn() || gpsUserOff || sosActive()) return;
  uint32_t on = millis() - lowGpsMs;
  if (Gps::powered()) {
    bool done = on > 20000 && Gps::hasFix() && Gps::sats() >= 4;
    if (done || on > cfg.gps.fixTimeout * 1000UL) Gps::setPower(false);
  } else if (on >= LOW_GPS_EVERY_MS) {
    Gps::setPower(true);
    lowGpsMs = millis();
  }
}

void setMode(OpMode m, bool persist) {
  Admin::trialCancel();  // cambio a mano: manda sobre lo que esté a prueba por radio
  if (m != cfg.mode) digiPosReset();
  cfg.mode = m;
  st.lastBeaconMs = 0;
  applyPowerPolicy();
  if (persist) ConfigStore::save();
  const char* name = m == OpMode::Digi ? "Digi" : m == OpMode::TrackerDigi ? "Tracker + Digi" : "Tracker";
  Display::flash(TR("MODO", "MODE"), ConfigStore::canTransmit() ? name : TR("Solo RX", "RX only"));
  Comms::emitStatus();
}

void cycleMode() {
  Admin::trialCancel();  // antes de mirar cfg.mode: podría ser el de prueba
  if (!ConfigStore::canTransmit()) {
    if (!Aprs::callsignValid(cfg.callsign)) {
      Display::flash(TR("MODO", "MODE"), TR("Sin indicativo: ponlo en la web", "No callsign: set it in the web"));
      return;
    }
    cfg.txEnabled = true;
    setMode(OpMode::Tracker);
    return;
  }
  switch (cfg.mode) {
    case OpMode::Tracker: setMode(OpMode::Digi); break;
    case OpMode::Digi: setMode(OpMode::TrackerDigi); break;
    default:
      cfg.txEnabled = false;  // -> solo RX
      setMode(cfg.mode);
      break;
  }
}

bool onConfigChanged(bool radioChanged) {
  bool ok = !radioChanged || !Radio::ready() || Radio::reconfigure();
  applyPowerPolicy();
  st.lastBeaconMs = 0;
  return ok;
}

// ------------------------------------------------------------ mensajes enviados
// Como hacen las apps: se repite hasta que llega el acuse, con esperas crecientes (45, 90 y
// 180 s; 4 envíos en total, y 6 min más antes de avisar de que no llegó). La primera, más larga que
// la ventana de duplicados de los digis (30 s), o no repetirían el reintento. Sólo se sigue uno:
// uno nuevo sustituye al anterior.
static const uint8_t OUT_SENDS = 4;
static const uint32_t OUT_FIRST_GAP_MS = 45000;
static struct {
  String to, tnc2;
  char id[6] = "";
  uint8_t left = 0;     // reenvíos que faltan + la espera final
  uint32_t gap = 0, nextAt = 0;
} om;  // mensaje enviado en curso

bool sendMessage(const String& to, const String& text) {
  static uint16_t id = 1;
  String dest = to;
  dest.trim();
  dest.toUpperCase();
  String t = text;
  t.trim();
  if (!dest.length() || dest.length() > 9 || !t.length() || !Aprs::oneLine(dest) || !Aprs::oneLine(t)) return false;
  uint16_t n = id;
  id = id >= 999 ? 1 : id + 1;
  String pkt = header() + Aprs::message(dest, t, n);
  if (!transmit(pkt, "msg")) return false;
  om.to = dest;
  om.tnc2 = pkt;
  snprintf(om.id, sizeof(om.id), "%u", n);
  const uint8_t cap = sizeof(st.sent) / sizeof(st.sent[0]);
  uint8_t k = st.sentN < cap ? st.sentN : cap - 1;
  for (int j = k; j > 0; --j) st.sent[j] = st.sent[j - 1];
  strlcpy(st.sent[0].to, dest.c_str(), sizeof(st.sent[0].to));
  strlcpy(st.sent[0].text, t.c_str(), sizeof(st.sent[0].text));
  st.sent[0].ms = millis();
  st.sent[0].state = OUT_SENDING;
  st.sentN = k + 1;
  om.left = OUT_SENDS;  // 3 reenvíos y, tras el último, una espera más antes de darlo por perdido
  om.gap = OUT_FIRST_GAP_MS;
  om.nextAt = millis() + om.gap;
  return true;
}

static void outTick() {
  if (!om.left || (int32_t)(millis() - om.nextAt) < 0) return;
  if (--om.left == 0) {  // tras el último envío ha pasado otra espera sin acuse
    Comms::log(String(TR("Sin acuse de ", "No ack from ")) + om.to + " {" + om.id + "}");
    if (st.sentN && om.to.equalsIgnoreCase(st.sent[0].to)) st.sent[0].state = OUT_LOST;
    return;
  }
  transmit(om.tnc2, "msg");  // con solo RX o batería baja no sale, pero cuenta igual
  om.gap *= 2;
  om.nextAt = millis() + om.gap;
}

// Acuse (o rechazo) de nuestro mensaje en curso: se dejan de repetir
static void outAck(const String& from, const String& id, bool rej) {
  // tnc2 se guarda tras el último envío: un acuse tardío también se enseña
  if (!om.tnc2.length() || !from.equalsIgnoreCase(om.to) || id != om.id) return;
  om.left = 0;
  for (auto& q : queue)
    if (q.used && q.tnc2 == om.tnc2) q.used = false;  // una repetición que esperaba: ya no hace falta
  om.tnc2 = "";
  if (st.sentN && from.equalsIgnoreCase(st.sent[0].to)) st.sent[0].state = rej ? OUT_REJECTED : OUT_ACKED;
  Display::flash(rej ? TR("RECHAZADO", "REJECTED") : TR("RECIBIDO", "RECEIVED"), from, 3000);
}

bool sendRaw(const String& tnc2) {
  Aprs::Packet p;
  if (!Aprs::parse(tnc2, p) || !Aprs::oneLine(p.info)) return false;
  // Venga por donde venga (KISS, JSON, API), solo con nuestro indicativo y cualquier SSID: el equipo
  // no transmite en nombre de otro
  int dash = p.src.indexOf('-');
  if (!(dash < 0 ? p.src : p.src.substring(0, dash)).equalsIgnoreCase(cfg.callsign)) return false;
  return transmit(Aprs::toTnc2(p), "raw");
}

bool position(double& lat, double& lon, float& altM) { return myPosition(lat, lon, altM); }

// Mensaje para nosotros llegado por APRS-IS: igual que por radio, con el acuse por APRS-IS
void onIsPacket(const Aprs::Packet& p) { checkMessage(p, Src::Is); }

// ------------------------------------------------------------ GPS manual
void toggleGps() {
  if (cfg.gps.mode == 0) {
    Display::flash("GPS", TR("Desactivado en config", "Disabled in config"));
    return;
  }
  if (gpsAlwaysOn()) {
    Display::flash("GPS", TR("Siempre encendido", "Always on"));
    return;
  }
  gpsUserOff = !gpsUserOff;
  applyGpsPolicy();
  Display::flash("GPS", gpsUserOff ? TR("Apagado", "Off") : TR("Encendido", "On"));
  Comms::emitStatus();
}

// ------------------------------------------------------------ SOS
// Baliza de emergencia en Mic-E (mensaje "Emergency", bits A/B/C = 0), que es la
// forma estándar en APRS de marcar una emergencia (aprs.fi la enseña como texto en el globo).
static String micEEmergency(double lat, double lon, float spdKmh, float crs) {
  char dest[7];
  double alat = fabs(lat), alon = fabs(lon);
  int latD = (int)alat;
  int latM100 = (int)lround((alat - latD) * 6000.0);  // minutos * 100
  if (latM100 >= 6000) { latD++; latM100 -= 6000; }
  char ld[7];
  snprintf(ld, sizeof(ld), "%02d%04d", latD, latM100);
  int lonD = (int)alon;
  int lonM100 = (int)lround((alon - lonD) * 6000.0);
  if (lonM100 >= 6000) { lonD++; lonM100 -= 6000; }
  bool lonOffset = lonD < 10 || lonD >= 100;
  // A, B, C = 0 -> dígitos tal cual (Emergency); 4: N/S; 5: +100 lon; 6: W/E
  dest[0] = ld[0];
  dest[1] = ld[1];
  dest[2] = ld[2];
  dest[3] = lat >= 0 ? ld[3] - '0' + 'P' : ld[3];
  dest[4] = lonOffset ? ld[4] - '0' + 'P' : ld[4];
  dest[5] = lon < 0 ? ld[5] - '0' + 'P' : ld[5];
  dest[6] = 0;

  String info = "`";
  int d;
  if (lonD < 10) d = lonD + 118;
  else if (lonD < 100) d = lonD + 28;
  else if (lonD < 110) d = lonD + 8;
  else d = lonD - 72;
  info += (char)d;
  int lm = lonM100 / 100, lh = lonM100 % 100;
  info += (char)(lm < 10 ? lm + 88 : lm + 28);
  info += (char)(lh + 28);
  int kn = constrain((int)lround(spdKmh / 1.852f), 0, 799);
  int c = constrain((int)lround(crs), 0, 360);
  int sp = kn / 10;
  info += (char)(sp < 20 ? sp + 108 : sp + 28);
  info += (char)((kn % 10) * 10 + c / 100 + 32);
  info += (char)(c % 100 + 28);
  // Símbolo «Emergency» (\!): aprs.fi lo dibuja como un triángulo de peligro amarillo. El
  // estado Mic-E Emergency sólo sale como texto en el globo, no destaca en el mapa.
  info += '!';
  info += '\\';
  // Sin indicativo, que en el mapa se entienda qué es y por qué no lleva indicativo
  info += Aprs::callsignValid(cfg.callsign) ? " SOS " CHIRP_NAME_SHORT : TR(" SOS sin indicativo", " SOS no callsign");

  return sosCall() + ">" + dest + "," SOS_PATH ":" + info;
}

static uint32_t sosAt = 0;  // 0 = sin cuenta atrás
// Tras la cuenta atrás el SOS sale 3 veces (0, 45 y 90 s): contra los choques en el canal
// ayuda más que pedir más saltos. 45 s > ventana de duplicados de los digis (30 s).
static const uint8_t SOS_SENDS = 3;
static const uint32_t SOS_GAP_MS = 45000;
static uint8_t sosLeftToSend = 0;
static uint32_t sosNextAt = 0;

// Con indicativo, el SOS sale con él aunque el equipo esté en solo escucha. Sin indicativo,
// sólo si sos.noCall (de fábrica sí): origen "SOS" + 3 cifras hex del chip, p.ej. SOS3F2. No
// vale NOCALL: los servidores APRS-IS (aprsc) y muchos iGates lo descartan.
String sosCall() {
  if (Aprs::callsignValid(cfg.callsign)) return ConfigStore::myCall();
  char b[8];
  snprintf(b, sizeof(b), "SOS%03X", (unsigned)(Platform::chipId() & 0xFFF));
  return b;
}

static bool sosActive() { return sosAt || sosLeftToSend; }

static bool sosAllowed() { return Aprs::callsignValid(cfg.callsign) || cfg.sos.noCall; }

void sosArm() {
  if (!sosAllowed()) {
    Display::flash("SOS", TR("Sin indicativo: activa SOS en la web", "No callsign: enable SOS in the web"));
    return;
  }
  // sin indicativo, más margen para cancelar una pulsación accidental
  sosAt = millis() + (Aprs::callsignValid(cfg.callsign) ? 5000 : 10000);
  // Con el GPS en ahorro estaría apagado: así las repeticiones salen con posición nueva
  if (cfg.gps.mode != 0 && !Gps::powered()) Gps::setPower(true);
}

static void sosCancel() {
  sosAt = 0;
  sosLeftToSend = 0;
  applyGpsPolicy();
  Display::sosCountdown(0);
  Display::flash("SOS", TR("Cancelado", "Cancelled"), 1500);
}

// Una pulsación entre los envíos para las repeticiones que faltan
__attribute__((unused)) static void sosStopRepeats() {
  sosLeftToSend = 0;
  applyGpsPolicy();
  Display::flash("SOS", TR("Sin más repeticiones", "No more repeats"), 2000);
}

static void sosSend() {
  double lat, lon;
  float alt;
  bool ok;
  // GPS recién encendido (ahorro): mejor la última posición buena, diciendo de cuándo es,
  // que ninguna o que la fija de la configuración
  uint32_t age = Gps::fixAgeMs();
  if (!Gps::hasFix() && cfg.mode != OpMode::Digi && age < 60UL * 60 * 1000) {
    char b[24];
    snprintf(b, sizeof(b), TR(" pos hace %u min", " pos %u min ago"), (unsigned)(age / 60000));
    ok = transmit(micEEmergency(Gps::lat(), Gps::lon(), 0, 0) + b, "sos", TxWait::Kind::Sos);
  } else if (myPosition(lat, lon, alt)) {
    float spd = Gps::hasFix() ? Gps::speedKmh() : 0, crs = Gps::hasFix() ? Gps::course() : 0;
    ok = transmit(micEEmergency(lat, lon, spd, crs), "sos", TxWait::Kind::Sos);
  } else {
    ok = transmit(sosCall() + ">" CHIRP_TOCALL "," SOS_PATH TR(":>EMERGENCY SOS sin posicion", ":>EMERGENCY SOS no position") +
                  (Aprs::callsignValid(cfg.callsign) ? "" : TR(" sin indicativo", " no callsign")), "sos", TxWait::Kind::Sos);
  }
  Display::sosResult(ok);
  if (!--sosLeftToSend) applyGpsPolicy();  // si estaba apagado, vuelve a como estaba
  sosNextAt = millis() + SOS_GAP_MS;
}

static void sosTick() {
  if (!sosAt) {
    if (sosLeftToSend && (int32_t)(millis() - sosNextAt) >= 0) sosSend();
    return;
  }
  int32_t left = (int32_t)(sosAt - millis());
  if (left > 0) {
    Display::sosCountdown((int8_t)((left + 999) / 1000));
#ifdef PIN_LED1
    digitalWrite(PIN_LED1, (millis() / 200) % 2 ? LED_STATE_ON : !LED_STATE_ON);
#endif
    return;
  }
#ifdef PIN_LED1
  digitalWrite(PIN_LED1, !LED_STATE_ON);
#endif
  sosAt = 0;
  sosLeftToSend = SOS_SENDS;
  sosSend();
}

static LowBat guard;

// ------------------------------------------------------------ botón
// corta: pantalla | larga: menú | 2: baliza | 3: GPS on/off | 4: modo | 5: SOS
// LED: parpadea tantas veces como pulsaciones se han reconocido (2-4), para
// confirmar la orden también sin mirar la pantalla o en placas sin OLED; 3 al llegar un mensaje
__attribute__((unused)) static uint8_t ledBlinks = 0;  // cambios de estado pendientes (2 por parpadeo)
__attribute__((unused)) static uint32_t ledNext = 0;

static void ledConfirm(uint8_t n) {
#ifdef PIN_LED1
  ledBlinks = n * 2;
  ledNext = millis() + 150;  // pequeña pausa para no confundirlo con el LED de TX/RX
  digitalWrite(PIN_LED1, !LED_STATE_ON);
#else
  (void)n;
#endif
}

static void ledTick() {
#ifdef PIN_LED1
  if (!ledBlinks || sosAt || st.sosRx.alert || (int32_t)(millis() - ledNext) < 0) return;
  ledBlinks--;
  bool on = ledBlinks % 2;  // impar = encendido
  digitalWrite(PIN_LED1, on ? LED_STATE_ON : !LED_STATE_ON);
  ledNext = millis() + (on ? 150 : 250);
#endif
}

#if defined(BUTTON_PIN)
#ifndef BUTTON_ACTIVE_LOW
#define BUTTON_ACTIVE_LOW true
#endif
static const uint16_t LONG_MS = 1000, MULTI_GAP_MS = 350, DEBOUNCE_MS = 30;
// Mantenido OFF_MS se apaga al soltarlo; desde OFF_SHOW_MS la pantalla avisa
static const uint16_t OFF_MS = 5000, OFF_SHOW_MS = 2000;
static bool btnDown = false, longFired = false, swallow = false, noOff = false;
static uint32_t btnSince = 0, lastClick = 0;
static uint8_t clicks = 0;

static void dispatchClicks(uint8_t n) {
  if (n == 1) { Display::onShortPress(); return; }
  Display::wake();
  switch (n) {
    case 2: Display::onDoublePress(); break;
    case 3: toggleGps(); break;
    case 4: cycleMode(); break;
    default: sosArm(); break;  // 5 o más: el SOS ya hace parpadear el LED
  }
  Display::pressCount(0);
  if (n <= 4) ledConfirm(n);
}

static void handleButton() {
  bool pressed = digitalRead(BUTTON_PIN) == (BUTTON_ACTIVE_LOW ? LOW : HIGH);
  uint32_t now = millis();
  if (pressed && !btnDown) {
    Comms::pairingOpen();  // quien tiene el equipo en la mano puede emparejar un móvil
    btnDown = true;
    btnSince = now;
    longFired = false;
    // Cualquier pulsación cancela el SOS propio o da por visto el SOS recibido, y no
    // cuenta para nada más
    bool used = false;
    if (sosAt) { sosCancel(); used = true; }
    else if (sosLeftToSend) { sosStopRepeats(); used = true; }
    if (st.sosRx.alert) { sosRxAck(); used = true; }
    else if (Display::msgPopupDismiss()) used = true;  // aviso de mensaje: lo cierra (leído)
    if (used) {
      swallow = true;
      clicks = 0;
    }
  }
  // Sin pantalla, la pulsación larga (cambiar de modo) espera a soltar: si se sigue
  // manteniendo es para apagar
  bool deferLong = !Display::present();
  if (pressed && btnDown && !swallow && !longFired && !deferLong && now - btnSince >= LONG_MS) {
    longFired = true;  // se dispara mientras se mantiene, como en Meshtastic
    clicks = 0;
    Display::onLongPress();
  }
  uint32_t held = pressed && btnDown && !noOff ? now - btnSince : 0;
  if (held >= OFF_SHOW_MS) {
    Display::powerHold(held >= OFF_MS ? 0 : (OFF_MS - held + 999) / 1000);
#ifdef PIN_LED1
    if (held >= OFF_MS) digitalWrite(PIN_LED1, LED_STATE_ON);  // sin pantalla: LED fijo = suelta
#endif
  }
  if (!pressed && btnDown) {
    btnDown = false;
    uint32_t heldMs = now - btnSince;
    Display::powerHold(-1);
    if (!noOff && heldMs >= OFF_MS) Power::off(BUTTON_PIN, BUTTON_ACTIVE_LOW);
    noOff = false;
    if (swallow) { swallow = false; return; }
    if (deferLong && heldMs >= LONG_MS) {
      clicks = 0;
      Display::onLongPress();
      return;
    }
    if (!longFired && now - btnSince > DEBOUNCE_MS) {
      if (Display::menuOpen()) {  // en el menú no hay multipulsación: respuesta inmediata
        Display::onShortPress();
      } else {
        clicks++;
        lastClick = now;
        Display::pressCount(clicks);  // desde 2: aviso con un punto por pulsación
      }
    }
  }
  if (clicks && !btnDown && now - lastClick > MULTI_GAP_MS) {
    dispatchClicks(clicks);
    clicks = 0;
  }
}
#endif

void begin() {
#ifdef PIN_LED1
  pinMode(PIN_LED1, OUTPUT);
  digitalWrite(PIN_LED1, !LED_STATE_ON);
#endif
#if defined(BUTTON_PIN)
  pinMode(BUTTON_PIN, BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
  // Si se enciende con el botón y aún está pulsado, esa pulsación no cuenta (ni apaga)
  if (digitalRead(BUTTON_PIN) == (BUTTON_ACTIVE_LOW ? LOW : HIGH)) btnDown = swallow = noOff = true;
#endif
  // Si ya arranca con la batería baja, que no transmita antes de haberlo comprobado
  if (cfg.battery.lowCut && Battery::percent() >= 0 && Battery::volts() < cfg.battery.lowV) guard.noTx = st.lowBat = true;
  applyPowerPolicy();
  randomSeed(Platform::chipId());
}

// SOS recibido sin ver: el LED hace un doble destello cada segundo (también en placas sin
// pantalla). Sin botón, o en un digi que nadie mira, se calla solo a los 30 min: la pantalla
// encendida y el LED acabarían con la batería. Queda en su página.
static void sosRxTick() {
  SosHeard& s = st.sosRx;
  if (!s.alert) return;
  uint32_t now = millis();
#if defined(BUTTON_PIN)
  bool alone = cfg.mode == OpMode::Digi;
#else
  bool alone = true;
#endif
  if (alone && now - s.alertMs > 30UL * 60 * 1000) {
    sosRxAck();
    return;
  }
#ifdef PIN_LED1
  if (!sosAt) {
    uint32_t ph = now % 1000;
    digitalWrite(PIN_LED1, (ph < 100 || (ph >= 200 && ph < 300)) ? LED_STATE_ON : !LED_STATE_ON);
  }
#endif
}

// Protección de batería baja con histéresis: por debajo de lowV deja de transmitir y no
// vuelve hasta superar resumeV (con placa solar, evita encender y apagar en bucle).
// Sin lectura de batería (percent < 0) no hace nada.
static void batteryGuard() {
  float v = Battery::volts();
  auto& c = cfg.battery;
  if (!c.lowCut || Battery::percent() < 0) {
    guard.reset();
    if (st.lowBat) {
      st.lowBat = false;
      applyPowerPolicy();
    }
    return;
  }
  char b[64];
  LowBat::Event ev = guard.step(v, c.lowV, c.sleepV, c.resumeV, c.steps == 2);
  if (ev == LowBat::Event::StopTx) {
    // Último aviso, como estado APRS: en el mapa se ve por qué ha dejado de salir
    snprintf(b, sizeof(b), TR(">Bateria baja %.2fV: sin TX", ">Low battery %.2fV: TX off"), v);
    String to = ConfigStore::myCall() + ">" CHIRP_TOCALL;
    if (cfg.mode != OpMode::Digi && cfg.path[0]) to += String(",") + cfg.path;
    transmit(to + ":" + b, "status", TxWait::Kind::Last);
    st.lowBat = true;
    applyPowerPolicy();
    snprintf(b, sizeof(b), TR("Bateria baja (%.2f V): sin TX hasta %.2f V", "Low battery (%.2f V): no TX until %.2f V"), v, cfg.battery.resumeV);
    Comms::log(b);
    Display::flash(TR("BATERÍA BAJA", "LOW BATTERY"), TR("Sin transmitir", "TX stopped"));
  } else if (ev == LowBat::Event::Resume) {
    st.lowBat = false;
    applyPowerPolicy();
    st.lastBeaconMs = 0;  // baliza en cuanto se pueda
    snprintf(b, sizeof(b), TR("Bateria recuperada (%.2f V): TX de nuevo", "Battery recovered (%.2f V): TX resumed"), v);
    Comms::log(b);
    Display::flash(TR("BATERÍA", "BATTERY"), TR("Transmite de nuevo", "TX resumed"));
  } else if (ev == LowBat::Event::Sleep && !sosActive() && !Platform::usbPowered()) {
    // Despertado con el botón: 5 min para usarlo (o para pedir ayuda) antes de volver a dormir
    if (Platform::wakeCause() == Platform::Wake::Button && millis() < 5UL * 60 * 1000) return;
    snprintf(b, sizeof(b), TR("Bateria muy baja (%.2f V): a dormir hasta %.2f V", "Very low battery (%.2f V): sleeping until %.2f V"), v, c.resumeV);
    Comms::log(b);
    Display::off(TR("Batería baja", "Low battery"), TR("DURMIENDO", "SLEEPING"));
    Power::lowBatterySleep();
  }
}

void loop() {
  static uint32_t tBat = 0, tSens = 0;
  Radio::keepAlive();
  handleRx();
  handleQueue();
#if defined(BUTTON_PIN)
  handleButton();
#endif
  ledTick();
  sosTick();
  sosRxTick();
  digiPosTick();
  symbolTick();
  outTick();
  lowGpsTick();
  Admin::tick();
  if (ConfigStore::canTransmit() && !st.lowBat && !digiStopped()) {
    if (cfg.mode == OpMode::Digi) {
      digiTick();
      if (cfg.digi.telem) telemTick();
    } else {
      trackerTick();
    }
  }
  uint32_t now = millis();
  if (now - tBat > 10000) { tBat = now; Battery::update(); batteryGuard(); }
  if (now - tSens > 30000) { tSens = now; Sensors::update(); }
  Display::update();  // se autolimita: inmediato tras pulsar, 1 Hz en reposo, 5 Hz en SOS
}

}  // namespace App
