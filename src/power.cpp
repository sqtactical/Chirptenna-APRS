// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "power.h"
#include "ble_link.h"
#include "board.h"
#include "comms.h"
#include "config.h"
#include "display.h"
#include "lang.h"
#include "lowbat.h"
#include "peripherals.h"
#include "platform.h"
#include "pmu.h"
#include "radio.h"
#include <SPI.h>
#include <Wire.h>

#if defined(BUTTON_PIN)
#ifndef BUTTON_ACTIVE_LOW
#define BUTTON_ACTIVE_LOW true
#endif
static const int WAKE_PIN = BUTTON_PIN;
static const bool WAKE_LOW = BUTTON_ACTIVE_LOW;
#else
static const int WAKE_PIN = -1;
static const bool WAKE_LOW = true;
#endif

namespace Power {

// Pin de salida a un nivel, y que lo conserve dormido (en el ESP32 los pines quedan al aire
// durante el deep sleep si no se retienen; el nRF52 los conserva en System OFF)
static void drive(int pin, int level) {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, level);
  Platform::holdPin(pin);
}

// Radio dormida, GPS y raíles de periféricos cortados
static void peripheralsOff() {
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
}

void off(int wakePin, bool activeLow) {
  Comms::log(TR("Apagando", "Powering off"));
  Display::off(Pmu::present() ? TR("Enciende con PWR", "Turn on with PWR")
                              : TR("Pulsa el botón para encender", "Press the button to turn on"));
  peripheralsOff();

  // T-Beam: el AXP corta toda la alimentación (también la del ESP32)
  if (Pmu::shutdown()) delay(2000);
  // Si no hay AXP, o no ha cortado (con USB algunos vuelven a encender), a dormir
  Platform::powerOff(wakePin, activeLow);
}

static const uint32_t CHECK_SECS = 15 * 60;

void lowBatterySleep() {
  Sensors::sleep(true);
  peripheralsOff();
#if defined(CHIRP_ESP32)
  Platform::sleepFor(CHECK_SECS, Platform::canWakeByPin(WAKE_PIN) ? WAKE_PIN : -1, WAKE_LOW);
#else
  // El nRF52 no tiene temporizador en System OFF: se queda en reposo (FreeRTOS para el reloj
  // entre esperas) con todo lo demás apagado
  Ble::stop();
  // Puerto del GPS (Serial1): abierto no deja parar el reloj de alta velocidad. No con
  // Serial1.end(), que espera sin límite a unos eventos que no llegan si no se había abierto
#if defined(CHIRP_NRF54)
  NVIC_DisableIRQ(SERIAL20_IRQn);  // consola (chip USB)
  NVIC_DisableIRQ(SERIAL22_IRQn);  // GPS
  NRF_UARTE_Type* const uarts[] = {NRF_UARTE20, NRF_UARTE22};
  for (auto* u : uarts) {
    u->TASKS_DMA.RX.STOP = 1;
    u->TASKS_DMA.TX.STOP = 1;
  }
  delay(10);
  for (auto* u : uarts) u->ENABLE = UARTE_ENABLE_ENABLE_Disabled;
#else
  NVIC_DisableIRQ(UARTE0_UART0_IRQn);
  NRF_UARTE0->TASKS_STOPRX = 1;
  NRF_UARTE0->TASKS_STOPTX = 1;
  delay(10);
  NRF_UARTE0->ENABLE = UARTE_ENABLE_ENABLE_Disabled;
#endif
  Wire.end();
  SPI.end();
  if (WAKE_PIN >= 0) pinMode(WAKE_PIN, WAKE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
  while (true) {
    for (uint32_t i = 0; i < CHECK_SECS * 4; ++i) {
      delay(250);
      if (WAKE_PIN >= 0 && digitalRead(WAKE_PIN) == (WAKE_LOW ? LOW : HIGH)) Platform::rebootAs(Platform::Wake::Button);
      if (Platform::usbPowered()) Platform::rebootAs(Platform::Wake::Button);
    }
    if (Battery::fresh() >= cfg.battery.resumeV) Platform::rebootAs(Platform::Wake::LowBatTimer);
  }
#endif
}

void bootCheck() {
  Platform::Wake cause = Platform::wakeCause();
  if (!cfg.battery.lowCut || cfg.battery.steps < 2 || cause == Platform::Wake::Button || Platform::usbPowered()) return;
  bool wasAsleep = cause == Platform::Wake::LowBatTimer;
  // Sin botón que lo despierte, tras un reset se queda un minuto despierto (lo duerme el
  // control normal de la batería): si no, con un umbral mal puesto no habría forma de entrar
  if (!wasAsleep && !Platform::canWakeByPin(WAKE_PIN)) return;
  Battery::begin();
  auto low = [&](float v) { return LowBat::sleepAtBoot(v, cfg.battery.sleepV, cfg.battery.resumeV, wasAsleep); };
  if (!low(Battery::volts())) return;
  delay(100);
  if (!low(Battery::fresh())) return;
  // La radio y el GPS arrancan encendidos: hay que hablarles para poder dormirlos
  Gps::begin();
  Radio::begin();
  lowBatterySleep();
}

}  // namespace Power
