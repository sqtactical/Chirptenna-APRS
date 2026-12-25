// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>

// Interfaz en OLED 128x64 (0,96"). Pensada para leerse bien: barra de estado con
// iconos, un dato grande por página y como mucho 3-4 líneas de texto 6x10.
//
// Botón (igual que Meshtastic):
//   corta  = siguiente página (en el menú: siguiente opción)
//   doble  = baliza ahora
//   larga  = abrir menú (en el menú: elegir opción); en la página Mensajes abre el lector
//            (en el lector: corta = siguiente mensaje, larga = volver)
namespace Display {
void begin();
bool present();
bool eink();              // pantalla e-ink (Wireless Paper, T-Echo): sin avisos de quita y pon
void update();            // llamar en cada loop(): redibuja al instante tras una pulsación, si no a 1 Hz
void wake();              // enciende y reinicia el temporizador de apagado
void flash(const String& title, const String& line, uint16_t ms = 2500);  // aviso con marco
void pressCount(uint8_t n);  // multipulsación en curso: n>=2 muestra qué va a hacer; 0 lo quita
// Botón mantenido para apagar: s>0 segundos que faltan, 0 «suelta para apagar», -1 nada
void powerHold(int8_t s);
void off(const char* line, const char* title = nullptr);  // último aviso antes de apagar (la e-ink lo conserva)

void onShortPress();
void onDoublePress();
void onLongPress();
// Placas con teclado (T-Deck, Pager): una tecla ('\n' Intro, '\b' borrar) y la bola o rueda
void onKey(char c);
void onNav(int8_t dx, int8_t dy);
bool menuOpen();          // con el menú abierto la pulsación corta no espera a la doble

void sosCountdown(int8_t secondsLeft);  // >0: pantalla SOS parpadeando; 0: quitarla
void sosResult(bool ok);                 // "SOS ENVIADO" parpadeando 5 s
void sosRxAlert();  // SOS de otra estación (st.sosRx): pantalla parpadeando hasta pulsar
void sosRxAck();    // visto: deja de parpadear y enseña su página (que se queda en la rotación)

void onRx(const String& call, float distKm);  // aviso breve en la parte inferior

// Mensaje nuevo en st.msgs[0]: aviso a pantalla completa (si cfg.msg.popup) hasta pulsar
void onMessage();
bool msgPopupDismiss();  // si el aviso estaba abierto lo cierra (leído) y devuelve true
}
