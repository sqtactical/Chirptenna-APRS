// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Gestor de energía (AXP192 / AXP2101) de las T-Beam. En el resto de placas no hace nada.
#pragma once

namespace Pmu {
void begin();        // enciende la radio, el GPS y el resto de periféricos
bool present();
bool setGps(bool on);  // corta o da corriente al raíl del GPS; false si no hay AXP
bool shutdown();       // apaga la placa (se enciende con PWR); false si no hay AXP
bool usbPowered();   // hay USB; false si no hay AXP
float battVolts();   // 0 si no hay batería
}
