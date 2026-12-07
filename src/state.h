// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>

struct Heard {
  char call[12];
  float rssi, snr;
  float distKm;     // <0 si se desconoce
  float bearing;    // grados desde nuestra posición, <0 si se desconoce
  uint32_t ms;
  bool viaDigi;     // llegó a través de otro digi
};

struct Status {
  uint32_t rx = 0, tx = 0, digi = 0, dupes = 0, gpsSkipped = 0;
  char lastDigi[12] = "";   // último indicativo repetido
  uint32_t lastDigiMs = 0;
  String lastRx;
  float lastRssi = 0, lastSnr = 0;
  Heard heard[6];
  uint8_t heardN = 0;
  uint32_t lastBeaconMs = 0;
  String lastTx;
};

extern Status st;
