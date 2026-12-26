// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Nombres de macros de los variant.h de Meshtastic/Jentastic: ver CREDITOS.md
// Capa de compatibilidad: traduce las macros de los variant.h de Meshtastic
// a lo que usa Chirptenna, y pone valores por defecto razonables.
#pragma once
#include <Arduino.h>
#include "platform.h"
#if defined(CHIRP_ESP32)
// En nRF52 el núcleo de Arduino ya incluye el variant.h; en ESP32 hay que hacerlo aquí
// (variants/<placa> va en la ruta de includes, lo pone tools/fetch_meshtastic_variant.py)
#include "variant.h"
#endif

#ifndef CHIRP_BOARD_NAME
#define CHIRP_BOARD_NAME "nrf52"
#endif
#ifndef CHIRP_FW_VERSION
#define CHIRP_FW_VERSION "dev"
#endif

// ---------- Radio: qué chips se intentan (Meshtastic usa USE_*) ----------
// Si la variante no declara ninguno, asumimos SX1262 (lo más común en nRF52).
#if !defined(USE_SX1262) && !defined(USE_SX1268) && !defined(USE_LLCC68) && \
    !defined(USE_RF95) && !defined(USE_LR1121) && !defined(USE_LR2021) && !defined(USE_SX1280)
#define USE_SX1262
#endif

// SX1280 (2,4 GHz): mismos nombres que Meshtastic/Jentastic. Si la variante no trae
// pines propios, usa los del SX126x (mismo zócalo en las placas DIY).
#if defined(USE_SX1280)
#ifndef SX128X_CS
#define SX128X_CS SX126X_CS
#endif
#ifndef SX128X_DIO1
#define SX128X_DIO1 SX126X_DIO1
#endif
#ifndef SX128X_BUSY
#define SX128X_BUSY SX126X_BUSY
#endif
#ifndef SX128X_RESET
#define SX128X_RESET SX126X_RESET
#endif
#if !defined(SX128X_RXEN) && defined(SX126X_RXEN)
#define SX128X_RXEN SX126X_RXEN
#endif
#endif
#ifndef SX128X_MAX_POWER
#define SX128X_MAX_POWER 13  // Jentastic, módulo sin amplificador
#endif
// Con amplificador externo (E28-2G4M27S y similares) el chip no debe pasar de 1 dBm o se
// funde el PA. Se aplica mientras cfg.radio.pa24 esté marcado (lo está por defecto).
#ifndef SX128X_PA_MAX_POWER
#define SX128X_PA_MAX_POWER 1
#endif

// Potencias máximas por banda, como Jentastic
#ifndef LR1110_MAX_POWER
#define LR1110_MAX_POWER 22  // LR1121 en sub-GHz
#endif
#ifndef LR1120_MAX_POWER
#define LR1120_MAX_POWER 13  // LR1121 a 2,4 GHz
#endif
#ifndef LR2021_MAX_POWER
#define LR2021_MAX_POWER 22
#endif
#ifndef LR2021_MAX_POWER_HF
#define LR2021_MAX_POWER_HF 12  // LR2021 a 2,4 GHz
#endif
#ifndef LR2021_RX_GAIN_BOOST_LEVEL
#define LR2021_RX_GAIN_BOOST_LEVEL 7
#endif

// ESP32 antiguos (Heltec V1/V2…): la variante no da el SPI de la radio porque es el del
// pins_arduino.h de la placa (SCK 5, MISO 19, MOSI 27, SS 18). Meshtastic hace lo mismo.
#if defined(CHIRP_ESP32)
#ifndef LORA_SCK
#define LORA_SCK SCK
#endif
#ifndef LORA_MISO
#define LORA_MISO MISO
#endif
#ifndef LORA_MOSI
#define LORA_MOSI MOSI
#endif
#if defined(USE_RF95) && !defined(LORA_CS) && !defined(RF95_NSS)
#define LORA_CS SS
#endif
#endif

// SX127x (Meshtastic: LORA_CS / LORA_DIO0 / LORA_RESET / LORA_DIO1)
#if defined(USE_RF95)
#ifndef LORA_CS
#define LORA_CS RF95_NSS
#endif
#ifndef LORA_DIO0
#define LORA_DIO0 RF95_IRQ
#endif
#ifndef LORA_RESET
#define LORA_RESET RF95_RESET
#endif
#ifndef LORA_DIO1
#define LORA_DIO1 RADIOLIB_NC
#endif
#endif

// LR2021: si la variante no trae pines propios, reutiliza los del LR1121
#if defined(USE_LR2021)
#ifndef LR2021_SPI_NSS_PIN
#define LR2021_SPI_NSS_PIN LR1121_SPI_NSS_PIN
#endif
#ifndef LR2021_IRQ_PIN
#define LR2021_IRQ_PIN LR1121_IRQ_PIN
#endif
#ifndef LR2021_NRESET_PIN
#define LR2021_NRESET_PIN LR1121_NRESET_PIN
#endif
#ifndef LR2021_BUSY_PIN
#define LR2021_BUSY_PIN LR1121_BUSY_PIN
#endif
#endif

#ifndef SX126X_DIO3_TCXO_VOLTAGE
#define SX126X_DIO3_TCXO_VOLTAGE 0
#endif
#ifndef LR11X0_DIO3_TCXO_VOLTAGE
#define LR11X0_DIO3_TCXO_VOLTAGE 1.6
#endif
#ifndef SX126X_MAX_POWER
#define SX126X_MAX_POWER 22
#endif
#ifndef RF95_MAX_POWER
#define RF95_MAX_POWER 20
#endif

// ---------- GPS ----------
// T-Beam 1W: la variante lo llama GPS_WAKEUP_PIN, pero es el GPS_EN_PIN de LilyGO (en alto,
// GPS encendido): sirve para apagarlo
#if defined(T_BEAM_1W) && defined(GPS_WAKEUP_PIN) && !defined(PIN_GPS_EN)
#define PIN_GPS_EN GPS_WAKEUP_PIN
#endif
#ifndef GPS_EN_ACTIVE
#define GPS_EN_ACTIVE HIGH
#endif
#ifndef GPS_BAUDRATE
#define GPS_BAUDRATE 9600
#endif

// Puerto serie del GPS. En el nRF54L15 el Serial1 es la consola (no tiene USB)
#ifndef GPS_SERIAL_PORT
#define GPS_SERIAL_PORT Serial1
#endif

// ---------- Batería (mismos nombres que Meshtastic) ----------
#if defined(CHIRP_NRF54)  // su ADC mide hasta 3,6 V: el modo «3.0» del núcleo no llega exacto
#ifndef AREF_VOLTAGE
#define AREF_VOLTAGE 3.6
#endif
#ifndef VBAT_AR_INTERNAL
#define VBAT_AR_INTERNAL AR_INTERNAL
#endif
#endif
#ifndef BATTERY_SENSE_RESOLUTION_BITS
#define BATTERY_SENSE_RESOLUTION_BITS 12
#endif
#ifndef AREF_VOLTAGE
#define AREF_VOLTAGE 3.0
#endif
#ifndef VBAT_AR_INTERNAL
#define VBAT_AR_INTERNAL AR_INTERNAL_3_0
#endif
#ifndef ADC_MULTIPLIER
#define ADC_MULTIPLIER 2.0
#endif

// ---------- Botón / LED ----------
#if !defined(BUTTON_PIN) && defined(PIN_BUTTON1)
#define BUTTON_PIN PIN_BUTTON1
#endif
// T-Deck: el botón es la pulsación de la bola
#if !defined(BUTTON_PIN) && defined(TB_PRESS)
#define BUTTON_PIN TB_PRESS
#endif
// Las variantes ESP32 de Meshtastic llaman LED_PIN al LED (las nRF52, PIN_LED1)
#if !defined(PIN_LED1) && defined(LED_PIN)
#define PIN_LED1 LED_PIN
#endif
// ...o LED_POWER (T-Beam 1.1: el azul del GPIO4, que se enciende en bajo: sin configurarlo se
// queda siempre encendido; Heltec, T3, Wireless Tracker...). Así se apaga al arrancar y hace
// los parpadeos del botón
#if !defined(PIN_LED1) && defined(LED_POWER)
#define PIN_LED1 LED_POWER
#endif
#if !defined(LED_STATE_ON) && defined(LED_INVERTED)
#define LED_STATE_ON LOW
#endif
#ifndef LED_STATE_ON
#define LED_STATE_ON HIGH
#endif
