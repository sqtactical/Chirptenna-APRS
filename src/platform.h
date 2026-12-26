// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lo que cambia entre nRF52840, nRF54L y ESP32: identificador del chip, reinicio, bootloader y
// borrado de la memoria. El resto del firmware es común.
#pragma once
#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32)
#define CHIRP_ESP32 1
#define CHIRP_ARCH "esp32"
#define CHIRP_ISR IRAM_ATTR  // las interrupciones del ESP32 deben estar en IRAM
#else
#define CHIRP_NRF52 1  // también en el nRF54: mismo núcleo de Adafruit y casi todo el código
#if defined(ARDUINO_ARCH_NRF54)
#define CHIRP_NRF54 1
#if defined(USE_TINYUSB)
#define CHIRP_NRF54_USB 1  // nRF54LM20A: con USB propio, como el nRF52840. El nRF54L15 no tiene
#endif
#define CHIRP_ARCH "nrf54"
#else
#define CHIRP_ARCH "nrf52"
#endif
#define CHIRP_ISR
#endif

namespace Platform {
uint32_t chipId();         // único por placa (nombre Bluetooth, origen del SOS sin indicativo)
float cpuTempC();          // temperatura del chip (telemetría sin sensor)
[[noreturn]] void reboot();
// serial: bootloader por puerto serie (la web lo graba sola); si no, unidad USB del .uf2.
// En ESP32 la web graba con esptool: los S3/C3 entran en modo descarga y el resto reinicia
// (el chip USB-serie de la placa ya lo pone en modo descarga desde el PC).
[[noreturn]] void enterBootloader(bool serial);
// Apagado: ESP32 deep sleep, nRF52 System OFF. Lo despierta el botón (wakePin, -1 ninguno;
// en ESP32 solo si es un pin RTC) o el reset, y arranca de cero.
[[noreturn]] void powerOff(int wakePin, bool activeLow);
// Por qué ha arrancado: encendido o reset normal, la batería se ha recuperado (o toca mirarla)
// tras dormirse por batería baja, o el botón
enum class Wake : uint8_t { Cold, LowBatTimer, Button };
Wake wakeCause();
bool canWakeByPin(int pin);  // ¿puede despertarlo ese pin?
bool usbPowered();           // hay USB conectado; false también si la placa no lo sabe
#if defined(CHIRP_ESP32)
// Como powerOff, pero se despierta solo a los `secs` segundos (Wake::LowBatTimer)
[[noreturn]] void sleepFor(uint32_t secs, int wakePin, bool activeLow);
#else
[[noreturn]] void rebootAs(Wake cause);  // reinicia recordando la causa
#endif
void holdPin(int pin);  // ESP32: el pin conserva su nivel durante el deep sleep
void releasePins();     // al arrancar: suelta los pines retenidos
}
