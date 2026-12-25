// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>

namespace Gps {
void begin();
void poll();
void setPower(bool on);
bool powered();
bool canSwitch();  // la placa tiene PIN_GPS_EN / PIN_GPS_STANDBY
// cfg.gps.mode: 0 sin GPS, 1 encendido (apagable con 3 pulsaciones), 2 ahorro,
// 3 siempre encendido (nunca se corta; también 1 y 2 si la placa no puede cortarlo)
bool hasFix();
double lat();
double lon();
float altM();
float speedKmh();
float course();
uint8_t sats();
uint32_t fixAgeMs();
// Hora UTC del GPS en segundos desde 1970; 0 si aún no la tiene
uint32_t utcEpoch();
bool present();  // ¿ha llegado alguna sentencia NMEA?
}

namespace Battery {
void begin();
void update();       // llamar cada pocos segundos
float fresh();       // lectura nueva, sin el suavizado
float volts();       // 0 si no hay medida
int percent();       // -1 si no hay medida
}

namespace Sensors {
void begin();
void update();
void sleep(bool on);  // dormido no mide, y hasTemp() y compañía dan false
const char* name();  // "BME280", "BMP280", "BME680" o "none"
bool hasTemp();
bool hasHum();
bool hasPress();
float tempC();
float hum();
float hPa();
float pressureTrend3h();  // hPa de cambio en ~3 h; NAN si aún no hay datos
}
