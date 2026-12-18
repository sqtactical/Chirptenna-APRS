// Chirptenna LoRa APRS — tracker / digipeater / solo RX / iGate para nRF52840 y ESP32
// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "lang.h"
#include "platform.h"
#if defined(CHIRP_NRF52)
#include <Adafruit_TinyUSB.h>
#endif
#include <Arduino.h>
#include <Wire.h>

#include "app.h"
#include "aprs.h"
#include "board.h"
#include "comms.h"
#include "config.h"
#include "display.h"
#include "net.h"
#include "pmu.h"
#include "peripherals.h"
#include "radio.h"

static void powerUpPeripherals() {
#if defined(PIN_POWER_EN)
  pinMode(PIN_POWER_EN, OUTPUT);  // T-Echo: alimenta e-ink, GPS, radio y sensores
  digitalWrite(PIN_POWER_EN, HIGH);
#endif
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
#if defined(CHIRP_ESP32) && defined(I2C_SDA)
  Wire.begin(I2C_SDA, I2C_SCL);  // en ESP32 los pines I2C los fija la variante
#else
  Wire.begin();
#endif
  Pmu::begin();  // T-Beam: alimenta radio, GPS y OLED antes de usarlos
  Display::begin();
  Sensors::begin();
  Battery::begin();
  Gps::begin();

  if (!Radio::begin()) {
    Display::flash(TR("ERROR RADIO", "RADIO ERROR"), TR("chip no detectado", "chip not found"), 10000);
  }
  Comms::begin();
  Net::begin();  // WiFi e iGate (solo ESP32)
  App::begin();
  Comms::log(String(CHIRP_NAME_LONG " ") + CHIRP_FW_VERSION + TR(" en ", " on ") + CHIRP_BOARD_NAME + ", radio " +
             Radio::chipName());
}

void loop() {
  Comms::poll();
  Net::poll();
  Gps::poll();
  App::loop();
  delay(2);  // cede a FreeRTOS (en el nRF52, bajo consumo en reposo)
}
