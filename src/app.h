// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>
#include "aprs.h"
#include "config.h"

namespace App {
void begin();
void loop();
void setMode(OpMode m, bool persist = true);   // cambio al vuelo
void cycleMode();                              // Tracker -> Digi -> Tracker+Digi -> Solo RX
bool beaconNow();
bool sendMessage(const String& to, const String& text);
bool sendRaw(const String& tnc2);
// Mensaje sin número ni reintentos (administración y preguntas), por el camino que se diga
bool sendService(const char* to, const char* text, const char* path, const char* kind);
bool canReply();         // puede transmitir ahora (indicativo, TX, batería y radio)
bool txWaiting();        // algo propio espera a que el canal quede libre
bool onConfigChanged(bool radioChanged);  // false: la radio no admite esos ajustes
String sosCall();        // origen de nuestro SOS (con o sin indicativo)
void toggleGps();        // 3 pulsaciones: GPS on/off (solo si está activado en la config)
void sosArm();           // 5 pulsaciones: cuenta atrás de 5 s y baliza de emergencia Mic-E
int secondsToBeacon();   // -1 si no hay baliza prevista (RX, sin GPS)
bool position(double& lat, double& lon, float& altM);  // GPS o posición fija
void onIsPacket(const Aprs::Packet& p);  // mensaje llegado por APRS-IS (iGate)
}
