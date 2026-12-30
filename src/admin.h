// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Administración por radio: qué hace cada orden y los cambios a prueba. La firma y la sesión
// están en admin_link.h; las claves, en vault.h.
//
// Regla: por radio no se puede hacer nada que deje al nodo sin contestar para siempre. Lo que
// podría acabar así (potencia, modo, radio...) va a prueba: no se guarda hasta el «ok» y se
// deshace solo, también si el equipo se reinicia.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace Admin {
void begin();
void tick();
// Mensaje para nosotros, oído por radio. true si era de la administración (y no es un mensaje normal)
bool onMessage(const String& from, const String& text, const String& path, float rssi, float snr);

// ---- cambios a prueba
bool trialActive();
void trialCancel();  // vuelve a lo de antes ya (hay un cambio hecho a mano en el equipo)
// Corta la sesión que haya abierta en este nodo y deshace lo que dejó a prueba: se ha quitado o
// cambiado un administrador, se ha apagado la administración o hay claves nuevas
void closeNode();
// Lo guardado, no lo que está a prueba: con hold(true) cfg tiene los valores de antes; con
// hold(false), otra vez los de prueba. Lo usa ConfigStore al escribir o enseñar la configuración.
void hold(bool on);

// ---- como administrador (órdenes de la app: comms.cpp)
bool open(const String& node, const String& path, const char*& why);
bool order(const String& text, const char*& why);
void close();
// Escuchar un rato con otros valores de radio, para buscar un nodo que se quedó en ellos
bool tune(const String& radio, const char*& why);
void stateJson(JsonObject o);

// Compartido con las preguntas sin sesión (query.cpp): solo leen
String statusText(size_t max);
String heardText(size_t max, bool withSignal);
String pingText(const String& path, float rssi, float snr);
}
