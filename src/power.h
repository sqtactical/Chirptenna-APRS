// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Apagado manteniendo pulsado el botón.
#pragma once

namespace Power {
// Deja la pantalla con el aviso de apagado, duerme la radio, corta el GPS y los raíles de
// periféricos y apaga la placa: con AXP (T-Beam) de verdad, se enciende con PWR; si no,
// deep sleep (ESP32) o System OFF (nRF52), y arranca de cero al pulsar el botón o reset.
// wakePin: el botón (-1 si no hay).
[[noreturn]] void off(int wakePin, bool activeLow);
}
