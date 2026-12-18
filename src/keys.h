// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Teclado y bola/rueda de las placas que los llevan (LilyGO T-Deck y T-LoRa Pager). Lo que se
// pulsa va a Display::onKey() (letras, '\n' Intro, '\b' borrar) y Display::onNav() (bola o rueda).
#pragma once
#include <Arduino.h>

#if defined(T_DECK) || defined(T_LORA_PAGER)
#define CHIRP_KEYBOARD 1
#endif

namespace Keys {
void begin();
void poll();
}
