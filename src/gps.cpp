// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "board.h"
#include "config.h"
#include "peripherals.h"
#include "pmu.h"
#include <TinyGPSPlus.h>

#if !defined(GPS_RX_PIN) && defined(PIN_SERIAL1_RX)
#define GPS_RX_PIN PIN_SERIAL1_RX
#define GPS_TX_PIN PIN_SERIAL1_TX
#endif

namespace Gps {

static TinyGPSPlus gps;
static bool on = false;
static bool seenNmea = false;

void setPower(bool p) {
  on = p;
  Pmu::setGps(p);  // T-Beam: el GPS cuelga de un raíl del AXP
#if defined(PIN_GPS_EN)
  // MOSFET / pin de alimentación del GPS, igual que en Meshtastic
  digitalWrite(PIN_GPS_EN, p ? GPS_EN_ACTIVE : !GPS_EN_ACTIVE);
#endif
#if defined(PIN_GPS_STANDBY)
  digitalWrite(PIN_GPS_STANDBY, p ? HIGH : LOW);
#endif
}

void begin() {
#if defined(PIN_GPS_EN)
  pinMode(PIN_GPS_EN, OUTPUT);
#endif
#if defined(PIN_GPS_STANDBY)
  pinMode(PIN_GPS_STANDBY, OUTPUT);
#endif
#if defined(PIN_GPS_RESET)
  pinMode(PIN_GPS_RESET, OUTPUT);
#ifndef GPS_RESET_MODE
#define GPS_RESET_MODE LOW
#endif
  digitalWrite(PIN_GPS_RESET, !GPS_RESET_MODE);
#endif
#if defined(GPS_RX_PIN)
#if defined(CHIRP_ESP32)
  Serial1.begin(cfg.gps.baud ? cfg.gps.baud : GPS_BAUDRATE, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
#else
  Serial1.setPins(GPS_RX_PIN, GPS_TX_PIN);
  Serial1.begin(cfg.gps.baud ? cfg.gps.baud : GPS_BAUDRATE);
#endif
  setPower(cfg.gps.mode != 0);
#else
  setPower(false);
#endif
}

void poll() {
#if defined(GPS_RX_PIN)
  while (Serial1.available()) {
    char c = Serial1.read();
    if (gps.encode(c)) seenNmea = true;
  }
#endif
}

bool powered() { return on; }

// ¿Puede la placa cortar de verdad la alimentación del GPS? (MOSFET o standby)
bool canSwitch() {
#if defined(PIN_GPS_EN) || defined(PIN_GPS_STANDBY)
  return true;
#else
  return Pmu::present();  // T-Beam con AXP
#endif
}
bool present() { return seenNmea; }
bool hasFix() { return gps.location.isValid() && gps.location.age() < 5000; }
double lat() { return gps.location.lat(); }
double lon() { return gps.location.lng(); }
float altM() { return gps.altitude.isValid() ? gps.altitude.meters() : 0; }
float speedKmh() { return gps.speed.isValid() ? gps.speed.kmph() : 0; }
float course() { return gps.course.isValid() ? gps.course.deg() : 0; }
uint8_t sats() { return gps.satellites.isValid() ? gps.satellites.value() : 0; }
uint32_t fixAgeMs() { return gps.location.isValid() ? gps.location.age() : UINT32_MAX; }

// Días desde 1970-01-01 (algoritmo de H. Hinnant, calendario gregoriano)
static int32_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

uint32_t utcEpoch() {
  if (!gps.date.isValid() || !gps.time.isValid() || gps.date.year() < 2025 || gps.time.age() > 2000) return 0;
  uint32_t t = (uint32_t)daysFromCivil(gps.date.year(), gps.date.month(), gps.date.day()) * 86400UL +
               gps.time.hour() * 3600UL + gps.time.minute() * 60UL + gps.time.second();
  return t + gps.time.age() / 1000;
}

}  // namespace Gps
