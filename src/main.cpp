// Chirptenna LoRa APRS — tracker / digipeater / solo RX para nRF52840
// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "lang.h"
#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <Wire.h>

#include "app.h"
#include "aprs.h"
#include "board.h"
#include "comms.h"
#include "config.h"
#include "display.h"
#include "peripherals.h"
#include "radio.h"

static void powerUpPeripherals() {
#if defined(PIN_3V3_EN)
  pinMode(PIN_3V3_EN, OUTPUT);
  digitalWrite(PIN_3V3_EN, HIGH);
#endif
#if defined(VEXT_ENABLE)
#ifndef VEXT_ON_VALUE
#define VEXT_ON_VALUE HIGH
#endif
  pinMode(VEXT_ENABLE, OUTPUT);
  digitalWrite(VEXT_ENABLE, VEXT_ON_VALUE);
#endif
  delay(20);
}

void setup() {
  Serial.begin(115200);
  powerUpPeripherals();

  ConfigStore::begin();
  Wire.begin();
  Display::begin();
  Sensors::begin();
  Battery::begin();
  Gps::begin();

  if (!Radio::begin()) {
    Display::flash(TR("ERROR RADIO", "RADIO ERROR"), TR("chip no detectado", "chip not found"), 10000);
  }
  Comms::begin();
  App::begin();
  Comms::log(String(CHIRP_NAME_LONG " ") + CHIRP_FW_VERSION + TR(" en ", " on ") + CHIRP_BOARD_NAME + ", radio " +
             Radio::chipName());
}

void loop() {
  Comms::poll();
  Gps::poll();
  App::loop();
  delay(2);  // cede a FreeRTOS: el nRF52 entra en bajo consumo en idle
}
