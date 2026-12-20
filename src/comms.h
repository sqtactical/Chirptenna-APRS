// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "aprs.h"

// Protocolo de configuración: una línea JSON por mensaje, igual por USB (Web Serial)
// y por BLE (Nordic UART Service, Web Bluetooth). En ESP32, también por WiFi (WebSocket).
//   -> {"cmd":"hello"} | {"cmd":"get"} | {"cmd":"set","config":{...}} | {"cmd":"status"}
//      {"cmd":"mode","mode":"digi"|"tracker"|"tracker_digi","tx":true}
//      {"cmd":"beacon"} | {"cmd":"msg","to":"EA1ABC-7","text":"hola"} | {"cmd":"raw","tnc2":"..."}
//      {"cmd":"reboot"} | {"cmd":"dfu"} | {"cmd":"factory"}
//   <- {"evt":"hello"|"config"|"status"|"rx"|"tx"|"log"|"ok"|"error", ...}
namespace Comms {
void begin();
void poll();
void emitRx(const String& tnc2, float rssi, float snr);
void emitTx(const String& tnc2, const char* kind);
void emitStatus();
void statusJson(JsonObject o);  // lo mismo que emitStatus, para la API HTTP
// Trama KISS que llega de una app (BLE, USB o TCP): se transmite por radio
void kissFrameIn(const uint8_t* f, size_t len, const char* via);
void log(const String& msg);
// Una línea JSON que llega por otra vía (WebSocket en net.cpp)
void jsonLine(const String& line);
bool bleConnected();
// TNC KISS por BLE y USB: cada paquete oído va también a la app (si hay una suscrita, o
// si el USB está en KISS). En KISS el USB no habla JSON: una línea JSON lo devuelve a JSON.
void kissRxPacket(const Aprs::Packet& p);
}
