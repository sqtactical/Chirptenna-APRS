// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Preguntas de cualquiera, sin sesión ni firma: ?APRSS (estado), ?APRSD (oídas en directo) y
// ?PING? (con qué señal te oye). Son de APRS, así que se pueden hacer desde cualquier equipo.
// Aquí solo se lee y se contesta: este camino no toca la administración ni la configuración.
#pragma once
#include <Arduino.h>

namespace Query {
// true si el texto era una de esas preguntas (se conteste o no)
bool onMessage(const String& from, const String& text, const String& path, float rssi, float snr);
}
