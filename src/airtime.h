// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
//
// Estadísticas del canal en la última hora, como las de Meshtastic: % del tiempo con el canal
// ocupado (lo que se oye más lo que se envía) y % del tiempo transmitiendo este nodo.
// Se guarda en 50 tramos de 72 s; los paquetes que la radio no llega a decodificar no cuentan.
#pragma once
#include <Arduino.h>

namespace Airtime {
static const uint8_t SLOTS = 50;          // tramos de la gráfica (1 h)
static const uint32_t SLOT_MS = 72000;

uint32_t loraMs(size_t len);  // tiempo en el aire de un paquete LoRa con la radio configurada
void addTx(uint32_t ms);
void addRx(uint32_t ms);
float channelPct();  // última hora (o desde el arranque, si hace menos)
float txPct();
// Uso del canal en el tramo i (0 = el más antiguo, SLOTS-1 = el actual); < 0 si no hay datos
float slotPct(uint8_t i);
}
