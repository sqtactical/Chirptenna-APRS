// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>

// Prefijo estándar de LoRa APRS (CA2RXU / OE5BPA): '<' 0xFF 0x01
#define LORA_APRS_PREFIX "<\xff\x01"
// Destino (tocall). APZ = experimental; pide uno propio en
// https://github.com/aprsorg/aprs-deviceid para la versión final.
#define CHIRP_TOCALL "APZCHT"

// Nombre del producto: largo en web/README/arranque, corto en BLE, USB y balizas
#define CHIRP_NAME_LONG "Chirptenna LoRa APRS"
#define CHIRP_NAME_SHORT "Chirptenna APRS"

namespace Aprs {

struct Packet {
  String src, dest, path, info;
  bool valid = false;
};

bool parse(const String& raw, Packet& p);  // acepta con o sin prefijo LoRa
String toTnc2(const Packet& p);

String compressedPosition(double lat, double lon, char table, char sym,
                          int courseDeg, float speedKmh, bool withCourse);
String uncompressedPosition(double lat, double lon, char table, char sym);
String weather(double lat, double lon, bool hasT, float tC, bool hasH, float hum,
               bool hasP, float hPa);
String message(const String& to, const String& text, uint16_t id);

bool decodePosition(const String& info, double& lat, double& lon);
double distanceKm(double lat1, double lon1, double lat2, double lon2);
float bearingDeg(double lat1, double lon1, double lat2, double lon2);  // 0..360, 0 = norte
bool callsignValid(const char* call);
uint32_t dupeHash(const Packet& p);

}  // namespace Aprs
