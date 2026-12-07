// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include "aprs.h"

namespace Digi {
// Devuelve true y el paquete reescrito si este nodo debe repetir `in`.
bool process(const Aprs::Packet& in, const String& myCall, Aprs::Packet& out);
// Igual, pero para un SOS: si las reglas normales no lo repetirían (digi sólo fill-in, sin
// saltos libres o sin path), lo repite igualmente una vez metiendo "MICALL*" tras los saltos
// usados. No alarga el path: los saltos que queden son los que pidió quien lo envió.
bool processSos(const Aprs::Packet& in, const String& myCall, Aprs::Packet& out);
// Control de duplicados (también se alimenta con lo que transmitimos)
bool isDupe(uint32_t hash, uint32_t windowMs);
void remember(uint32_t hash);
}
