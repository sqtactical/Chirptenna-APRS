// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "power.h"
#include "board.h"
#include "comms.h"
#include "display.h"
#include "lang.h"
#include "peripherals.h"
#include "platform.h"
#include "pmu.h"
#include "radio.h"
#include <Wire.h>

namespace Power {

// Pin de salida a un nivel, y que lo conserve dormido (en el ESP32 los pines quedan al aire
// durante el deep sleep si no se retienen; el nRF52 los conserva en System OFF)
static void drive(int pin, int level) {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, level);
  Platform::holdPin(pin);
}

void off(int wakePin, bool activeLow) {
  Comms::log(TR("Apagando", "Powering off"));
  Display::off(Pmu::present() ? TR("Enciende con PWR", "Turn on with PWR")
                              : TR("Pulsa el botón para encender", "Press the button to turn on"));

  Radio::sleep();
  Gps::setPower(false);
#if defined(PIN_GPS_EN)
  Platform::holdPin(PIN_GPS_EN);
#endif
#if defined(PIN_GPS_STANDBY)
  Platform::holdPin(PIN_GPS_STANDBY);
#endif
#if defined(PIN_LED1)
  drive(PIN_LED1, !LED_STATE_ON);
#endif

  // Raíles de periféricos (los que main.cpp enciende al arrancar)
#if defined(VEXT_ENABLE)
#ifndef VEXT_ON_VALUE
#define VEXT_ON_VALUE HIGH
#endif
  drive(VEXT_ENABLE, !VEXT_ON_VALUE);
#endif
#if defined(PIN_3V3_EN)
  drive(PIN_3V3_EN, LOW);
#endif
#if defined(PIN_POWER_EN)
  drive(PIN_POWER_EN, LOW);
#endif
#if defined(KB_POWERON)
  drive(KB_POWERON, LOW);
#endif
#if defined(USE_XL9555)
  // T-LoRa Pager: todas las salidas del expansor a 0 (radio, GPS, teclado, SD...)
  for (uint8_t reg = 0x02; reg <= 0x03; ++reg) {
    Wire.beginTransmission(0x20);
    Wire.write(reg);
    Wire.write(0);
    Wire.endTransmission();
  }
#endif

  // T-Beam: el AXP corta toda la alimentación (también la del ESP32)
  if (Pmu::shutdown()) delay(2000);
  // Si no hay AXP, o no ha cortado (con USB algunos vuelven a encender), a dormir
  Platform::powerOff(wakePin, activeLow);
}

}  // namespace Power
