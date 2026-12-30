// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// nRF52: LittleFS (donde el Bluetooth guarda los emparejados, desde su propia tarea) y nuestras
// páginas sueltas comparten el búfer de escritura del núcleo. Se usa el cerrojo de LittleFS para
// que no se pisen.
#pragma once
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>

struct FlashLock {
  FlashLock() { InternalFS._lockFS(); }
  ~FlashLock() { InternalFS._unlockFS(); }
  FlashLock(const FlashLock&) = delete;
};
