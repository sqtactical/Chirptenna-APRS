// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Segunda copia de la configuración, fuera del sistema de ficheros. En nRF52, LittleFS junta
// 32 bloques en cada página de flash: un corte de corriente mientras se reescribe puede
// llevarse el fichero nuevo, el viejo y el propio sistema de ficheros. Aquí hay siempre otra
// copia con su CRC, que se escribe solo cuando el fichero ya está entero.
#pragma once
#include <Arduino.h>

namespace Backup {
bool read(String& data);         // false si no hay copia o no pasa el CRC
bool write(const String& data);  // no toca la flash si ya es igual
void erase();
}
