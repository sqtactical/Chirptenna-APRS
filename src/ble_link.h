// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth LE: el mismo servicio en nRF52 (Bluefruit), ESP32-S3 (NimBLE) y ESP32 original
// (Bluedroid, que añade KISS por Bluetooth clásico SPP: ble_esp32_classic.cpp).
//  - Nordic UART (NUS): la web, una línea JSON por mensaje.
//  - BLE-KISS (github.com/hessu/aprs-specs, BLE-KISS-API.md): aprs.fi, PocketPacket...
//    servicio 00000001-ba2a-46c9-ae49-01b0961f68bb, 0002 app -> TNC, 0003 TNC -> app.
#pragma once
#include <Arduino.h>
#include "platform.h"

namespace Ble {
#if defined(CHIRP_NRF52)
void stop();  // corta la conexión y deja de anunciarse (para dormir)
#endif
// kiss: anuncia y atiende también el servicio BLE-KISS. Nada se lee ni se escribe sin emparejar.
// onScreen: un código distinto en cada emparejamiento, que se enseña en la pantalla; si no, pin
// (lo que se diga en window()).
void begin(const char* name, bool kiss, bool onScreen);
// ¿Se aceptan móviles nuevos? Cerrado, pin debe ser uno al azar: el Bluetooth no deja negarse a
// emparejar, pero nadie lo acertará. Los ya emparejados entran siempre.
void window(bool open, uint32_t pin);
void forget();              // olvida todos los móviles emparejados
bool connected();           // conectado y emparejado
void poll();                // corta a quien se conecta y no se empareja
// Lo que ha pasado desde la última llamada (llega en la tarea del Bluetooth)
enum class PairEvent : uint8_t { None, Code, Done, Failed };
PairEvent pairEvent(uint32_t& code);
// NUS (la web)
bool uartReady();  // hay alguien suscrito
void uartWrite(const uint8_t* data, size_t len);
int uartRead();    // -1 si no hay nada
// BLE-KISS
bool kissReady();
void kissWrite(const uint8_t* data, size_t len);
int kissRead();    // bytes que escribió la app, -1 si no hay nada
}
