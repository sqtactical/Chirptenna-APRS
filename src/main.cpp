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

#include "admin.h"
#include "app.h"
#include "aprs.h"
#include "board.h"
#include "comms.h"
#include "config.h"
#include "display.h"
#include "keys.h"
#include "net.h"
#include "pmu.h"
#include "peripherals.h"
#include "power.h"
#include "radio.h"
#include "vault.h"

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
#if defined(KB_POWERON)
  pinMode(KB_POWERON, OUTPUT);  // T-Deck: alimenta radio, pantalla y teclado
  digitalWrite(KB_POWERON, HIGH);
#endif
  delay(20);
}

#if defined(USE_XL9555)
// T-LoRa Pager: un expansor de E/S (XL9555, I2C 0x20) da corriente a la radio, el GPS, el
// teclado... Todo encendido como en la librería de LilyGO, menos el amplificador de audio.
static void expanderPowerUp() {
  const uint8_t ADDR = 0x20;
  const uint8_t on[] = {EXPANDS_DRV_EN, EXPANDS_KB_RST, EXPANDS_LORA_EN, EXPANDS_GPS_EN, EXPANDS_NFC_EN,
                        EXPANDS_GPS_RST, EXPANDS_KB_EN, EXPANDS_GPIO_EN, EXPANDS_SD_EN};
  uint16_t mask = 0;
  for (uint8_t p : on) mask |= 1u << p;
  auto wr = [&](uint8_t reg, uint8_t v) {
    Wire.beginTransmission(ADDR);
    Wire.write(reg);
    Wire.write(v);
    Wire.endTransmission();
  };
  wr(0x02, mask & 0xFF);  // salidas a 1
  wr(0x03, mask >> 8);
  wr(0x06, ~mask & 0xFF);  // y como salidas (0); el resto, entradas
  wr(0x07, ~mask >> 8);
  delay(50);
}
#endif

// Tiempos del arranque (ms desde el inicio de setup) para el log: así se ve qué paso tarda
static uint32_t t0;
static String bootTimes;
static void mark(const char* what) {
  if (bootTimes.length()) bootTimes += ", ";
  bootTimes += what;
  bootTimes += ' ';
  bootTimes += millis() - t0;
}

void setup() {
  t0 = millis();
#if defined(CHIRP_ESP32)
  // La configuración llega de la web en una sola línea de unos 2 KB. Con los 256 bytes de serie
  // se perdía parte si el equipo estaba dibujando la pantalla o transmitiendo.
  Serial.setRxBufferSize(4096);
#endif
  Serial.begin(115200);
  Platform::releasePins();  // ESP32 tras apagar con el botón: pines retenidos en el deep sleep
  powerUpPeripherals();

  ConfigStore::begin();
  Vault::begin();
  Platform::watchdog();
#if defined(CHIRP_ESP32) && defined(I2C_SDA)
  Wire.begin(I2C_SDA, I2C_SCL);  // en ESP32 los pines I2C los fija la variante
#else
  Wire.begin();
#endif
#if defined(USE_XL9555)
  expanderPowerUp();
#endif
  mark("config");
  Pmu::begin();  // T-Beam: alimenta radio, GPS y OLED antes de usarlos
  mark("pmu");
  Power::bootCheck();  // batería baja: vuelve a dormir sin encender nada más
  Display::begin();
  mark(TR("pantalla", "display"));
  Keys::begin();
  Sensors::begin();
  Battery::begin();
  Gps::begin();
  mark(TR("sensores/GPS", "sensors/GPS"));

  bool radioOk = Radio::begin();
  mark("radio");
  if (!radioOk) {
    Display::flash(TR("ERROR RADIO", "RADIO ERROR"), TR("chip no detectado", "chip not found"), 10000);
  } else if (Radio::rejected()) {
    Display::flash(TR("ERROR RADIO", "RADIO ERROR"), TR("Ajustes no válidos: solo RX", "Bad settings: RX only"), 10000);
  }
  Comms::begin();
  Net::begin();  // WiFi e iGate (solo ESP32)
  Vault::ready();
  Net::ensureKey();  // sin clave de WiFi no entra nadie: se crea una
  Admin::begin();
  App::begin();
  mark("BT/WiFi");
  Comms::log(String(CHIRP_NAME_LONG " ") + CHIRP_FW_VERSION + TR(" en ", " on ") + CHIRP_BOARD_NAME + ", radio " +
             Radio::chipName());
  if (Radio::rejected())
    Comms::log(TR("Ajustes de radio no validos: escucha con los de fabrica y no transmite", "Invalid radio settings: listening on the defaults, no TX"));
  if (ConfigStore::restored())
    Comms::log(TR("Configuracion danada: recuperada de la copia de seguridad", "Settings damaged: restored from the backup copy"));
  if (Vault::damaged())
    Comms::log(TR("Claves danadas: administracion por radio apagada", "Keys damaged: radio administration off"));
  if (Platform::wakeCause() == Platform::Wake::LowBatTimer)
    Comms::log(TR("Bateria recuperada: despierto otra vez", "Battery recovered: awake again"));
  Comms::log(String(TR("Arranque (ms): ", "Boot (ms): ")) + bootTimes);
}

void loop() {
  Platform::feed();
  Comms::poll();
  Net::poll();
  Gps::poll();
  App::loop();
  Keys::poll();
  delay(2);  // cede a FreeRTOS (en el nRF52, bajo consumo en reposo)
}
