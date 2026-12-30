// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>
#include "channel.h"

namespace Radio {
// Bandas que puede usar el chip detectado
enum : uint8_t { BAND_SUB = 1, BAND_2G4 = 2 };

// Prueba en orden los chips compilados para la variante (USE_*) y se queda
// con el primero que responde, igual que hace Meshtastic.
bool begin();
bool reconfigure();          // tras cambiar cfg.radio; false si el chip no lo admite
// Al arrancar los ajustes guardados no valían: escucha con los de fábrica y no transmite (bandOk)
bool rejected();
void keepAlive();            // si la radio falla, la vuelve a arrancar de vez en cuando
const char* chipName();
bool ready();
uint8_t bands();             // BAND_SUB | BAND_2G4
// false si la frecuencia configurada es de una banda que el chip no tiene: entonces
// escucha en su banda por defecto y no transmite nunca.
bool bandOk();

// Transmite y vuelve a RX (bloqueante mientras sale). Con el canal ocupado no transmite ni
// corta lo que esté entrando: devuelve Busy y hay que volver a intentarlo tras backoffMs().
enum class Tx : uint8_t { Sent, Busy, Error };
Tx send(const String& payload, TxWait::Act act = TxWait::Act::Listen);
bool receiving();            // entrando un paquete ahora mismo, o ya recibido y sin leer
uint32_t backoffMs(bool urgent = false);  // espera al azar, según lo que dura un símbolo
// true si hay paquete; lo copia en `out` (sin tocar el prefijo)
bool receive(String& out, float& rssi, float& snr);
int8_t maxPower();           // de la banda en uso (con el tope del PA del SX1280 si aplica)
int8_t minPower();           // admite dBm negativos
int8_t maxPowerSub();        // por banda, para la web
int8_t minPowerSub();
int8_t maxPower2g4();        // sin contar el tope del PA externo
int8_t minPower2g4();
bool sx1280();               // la web ofrece entonces la casilla del PA externo
void sleep();                // antes de apagar: chip dormido y amplificadores sin corriente
}
