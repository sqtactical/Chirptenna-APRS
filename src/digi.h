#pragma once
#include "aprs.h"

namespace Digi {
// Devuelve true y el paquete reescrito si este nodo debe repetir `in`.
bool process(const Aprs::Packet& in, const String& myCall, Aprs::Packet& out);
// Control de duplicados (también se alimenta con lo que transmitimos)
bool isDupe(uint32_t hash, uint32_t windowMs);
void remember(uint32_t hash);
}
