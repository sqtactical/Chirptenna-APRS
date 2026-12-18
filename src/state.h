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

// Último SOS oído (Mic-E "Emergency" o estado ">EMERGENCY"). Se queda hasta reiniciar
// como una página más; `alert` = pantalla parpadeando hasta que se pulse el botón.
struct SosHeard {
  bool valid = false, alert = false, hasPos = false;
  char call[12] = "";
  double lat = 0, lon = 0;
  float distKm = -1, bearing = -1;  // desde nuestra posición al recibirlo (<0 desconocido)
  float rssi = 0;
  uint32_t ms = 0;      // última vez que se oyó
  uint32_t alertMs = 0; // cuándo empezó el aviso
  uint32_t ackMs = 0;   // cuándo se dio por visto
};

// Mensaje APRS recibido para nosotros (sólo en RAM: se pierden al reiniciar)
struct InMsg {
  char from[10];
  char text[68];   // APRS: 67 caracteres como mucho
  char id[6];      // número de mensaje ("" si no lo lleva)
  uint32_t ms;
  bool unread;
};

// Mensaje enviado desde el equipo (para la conversación en las pantallas con teclado)
enum : uint8_t { OUT_SENDING, OUT_ACKED, OUT_REJECTED, OUT_LOST };
struct OutMsg {
  char to[10];
  char text[68];
  uint32_t ms;
  uint8_t state;  // OUT_*
};

struct Status {
  InMsg msgs[4];   // el más reciente, el primero
  uint8_t msgN = 0;
  OutMsg sent[4];  // el más reciente, el primero
  uint8_t sentN = 0;
  uint32_t rx = 0, tx = 0, digi = 0, dupes = 0, gpsSkipped = 0;
  char lastDigi[12] = "";   // último indicativo repetido
  uint32_t lastDigiMs = 0;
  String lastRx;
  float lastRssi = 0, lastSnr = 0;
  Heard heard[6];
  uint8_t heardN = 0;
  uint32_t lastBeaconMs = 0;
  uint32_t beaconSentMs = 0;  // la última baliza que salió de verdad (lastBeaconMs marca también reintentos)
  String lastTx;
  SosHeard sosRx;
  // Batería baja (protección con histéresis activada): sin TX salvo el SOS propio
  bool lowBat = false;
};

extern Status st;
