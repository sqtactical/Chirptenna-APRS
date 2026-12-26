// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "board.h"
#include "comms.h"
#include "config.h"
#include "lang.h"
#include "peripherals.h"
#include "pmu.h"
#include <TinyGPSPlus.h>
#include <Wire.h>

#if !defined(GPS_RX_PIN) && defined(PIN_SERIAL1_RX)
#define GPS_RX_PIN PIN_SERIAL1_RX
#define GPS_TX_PIN PIN_SERIAL1_TX
#endif

namespace Gps {

static TinyGPSPlus gps;
static bool on = false;
static bool seenNmea = false;

// La velocidad de la configuración viene a 9600, pero hay placas con el GPS a otra (Heltec
// Wireless Tracker, 115200; T-LoRa Pager, 38400). Mientras no llegue nada legible se alterna
// entre la configurada y la de la placa.
static const uint32_t BAUD_TRY_MS = 3000;
static uint32_t baudNow = 0, baudSince = 0;
static uint32_t cfgBaud() { return cfg.gps.baud ? cfg.gps.baud : GPS_BAUDRATE; }

#if defined(USE_XL9555) && defined(EXPANDS_GPS_EN)
// T-LoRa Pager: el GPS se alimenta desde una salida del expansor XL9555 (I2C 0x20), que
// main.cpp deja encendida al arrancar. Se cambia sólo ese bit del registro de salida.
static void expanderGps(bool p) {
  const uint8_t ADDR = 0x20;
  const uint8_t reg = EXPANDS_GPS_EN < 8 ? 0x02 : 0x03;
  const uint8_t bit = 1u << (EXPANDS_GPS_EN & 7);
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(ADDR, (uint8_t)1) != 1) return;
  uint8_t v = Wire.read();
  v = p ? (v | bit) : (v & ~bit);
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}
#endif

void setPower(bool p) {
  if (p && !on) baudSince = millis();
  on = p;
  Pmu::setGps(p);  // T-Beam: el GPS cuelga de un raíl del AXP
#if defined(USE_XL9555) && defined(EXPANDS_GPS_EN)
  expanderGps(p);
#endif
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
  baudNow = cfgBaud();
#if defined(CHIRP_ESP32)
  Serial1.begin(baudNow, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
#else
  Serial1.setPins(GPS_RX_PIN, GPS_TX_PIN);
  Serial1.begin(baudNow);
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
    if (gps.encode(c) && !seenNmea) {  // frase NMEA entera y con su suma bien
      seenNmea = true;
      if (baudNow != cfgBaud()) Comms::log(String(TR("GPS detectado a ", "GPS detected at ")) + baudNow + TR(" baudios", " baud"));
    }
  }
  if (seenNmea || !on || millis() - baudSince < BAUD_TRY_MS) return;
  baudSince = millis();
  uint32_t next = baudNow == cfgBaud() ? GPS_BAUDRATE : cfgBaud();
  if (next == baudNow) return;
  baudNow = next;
#if defined(CHIRP_ESP32)
  Serial1.updateBaudRate(baudNow);
#else
  Serial1.end();
  Serial1.begin(baudNow);
#endif
#endif
}

bool powered() { return on; }

// ¿Puede la placa cortar de verdad la alimentación del GPS? (MOSFET o standby)
bool canSwitch() {
#if defined(PIN_GPS_EN) || defined(PIN_GPS_STANDBY) || (defined(USE_XL9555) && defined(EXPANDS_GPS_EN))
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
