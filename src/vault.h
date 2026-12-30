// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lo que no puede perderse ni salir del equipo: su clave privada, el PIN del Bluetooth y las
// claves públicas de quien lo administra y de los nodos que administra. Va aparte de la
// configuración: no entra en las copias de seguridad de la web ni lo borran los valores de
// fábrica o la actualización limpia. La clave privada no se enseña nunca, por ningún camino.
#pragma once
#include <Arduino.h>
#include "vault_core.h"

namespace Vault {
static const uint32_t PIN_DEFAULT = 123456;

void begin();    // lee las dos copias (tras ConfigStore::begin)
void ready();    // con la radio del Bluetooth o el WiFi ya en marcha: azar, y claves si no las hay
bool damaged();  // hubo claves y no se leen: administración apagada hasta crear otras a mano
const VaultData& data();
const uint8_t* publicKey();
bool pinDefault();

bool setPin(uint32_t pin);
bool setCodeMode(bool onScreen);
bool setRemote(bool on);
bool addPeer(bool admin, const char* call, const uint8_t pub[32]);  // si ya está, cambia su clave
bool delPeer(bool admin, const char* call);
const VaultData::Peer* find(bool admin, const char* call);
bool newKeys();   // claves nuevas: los demás equipos dejan de reconocer a este
// Cuenta que lleva cada sesión que abre este equipo: siempre mayor que las anteriores
uint32_t nextOpen();
// ¿Es mayor que la última de ese administrador? Entonces la apunta. Una apertura grabada, no
bool freshOpen(const char* call, uint32_t count);
void rewrite();   // vuelve a guardar las dos copias (tras borrar el resto de la memoria)

void random(uint8_t* out, size_t n);  // azar bueno: generador del chip pasado por SHA-256
void fingerprint(const uint8_t pub[32], char out[15]);  // "4F2K 9QXM 7RTB"
}
