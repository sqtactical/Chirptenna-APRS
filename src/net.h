// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Red (solo ESP32): WiFi, iGate APRS-IS bidireccional, TNC KISS por TCP (puerto 8001) y una
// API HTTP para mandar mensajes desde otras webs. Funciona en cualquier modo (tracker,
// digi, tracker+digi o solo RX). En nRF52 todo esto son funciones vacías.
//
// API HTTP (puerto 80, con CORS abierto para que la llame una web de otro sitio):
//   GET  /api/status                       estado del equipo (como {"cmd":"status"})
//   POST /api/msg   {"to":"EA1ABC-7","text":"hola"}   mensaje APRS por radio
//   POST /api/raw   {"tnc2":"EA1ABC-7>APZCHT:>hola"}  paquete tal cual por radio
// La clave va en la cabecera X-API-Key o en ?key=. Es net.apiKey; si está vacía, el equipo crea una
// al azar, que solo se ve por USB o Bluetooth. Nunca es el PIN: por la red va sin cifrar. Cinco fallos
// seguidos desde una dirección y se le rechaza todo durante un minuto.
//
// JSON por WebSocket (puerto 81, para la app por WiFi): el mismo protocolo de líneas JSON
// que por USB y BLE, en ws://<ip>:81/?key=... Va con la API HTTP: si se desactiva, también se
// cierra; y usa su misma clave. Desde un navegador, solo la web del proyecto y la app.
//
// KISS por TCP (puerto 8001) no tiene clave, porque el protocolo no la lleva: cualquiera de la red
// puede transmitir con el indicativo del equipo. De fábrica, apagado.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "aprs.h"
#include "platform.h"

namespace Net {
#if defined(CHIRP_ESP32)
constexpr bool SUPPORTED = true;
void begin();
void poll();
void ensureKey();  // crea la clave de la WiFi si no hay (o si es la misma que el PIN)
bool wifiOn();   // configurado y activado
bool wifiUp();   // conectado
bool igateOn();  // activado (y con WiFi)
bool igateUp();  // conectado y validado en APRS-IS
String ip();     // IP en la red WiFi ("" sin conexión)
// Oído por radio: al iGate (RF -> APRS-IS) y a los clientes KISS TCP
void rfPacket(const Aprs::Packet& p);
// Transmitido por nosotros por radio: también a APRS-IS (nadie más nos oye)
void ownTx(const String& tnc2);
void sendIs(const String& line);  // línea TNC2 directa a APRS-IS (si está validado)
// Trama KISS (ya codificada) de un paquete oído, para los clientes KISS TCP
void kissOut(const uint8_t* k, size_t n);
void statusJson(JsonObject o);
void jsonOut(const String& line);  // línea JSON (con '\n') a las apps conectadas por WiFi
#else
constexpr bool SUPPORTED = false;
inline void begin() {}
inline void poll() {}
inline void ensureKey() {}
inline bool wifiOn() { return false; }
inline bool wifiUp() { return false; }
inline bool igateOn() { return false; }
inline bool igateUp() { return false; }
inline String ip() { return ""; }
inline void rfPacket(const Aprs::Packet&) {}
inline void ownTx(const String&) {}
inline void sendIs(const String&) {}
inline void kissOut(const uint8_t*, size_t) {}
inline void statusJson(JsonObject) {}
inline void jsonOut(const String&) {}
#endif
}
