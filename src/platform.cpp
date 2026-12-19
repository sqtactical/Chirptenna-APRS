// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "platform.h"

#if defined(CHIRP_ESP32)
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/soc_caps.h>

namespace Platform {

uint32_t chipId() {
  uint64_t mac = ESP.getEfuseMac();
  return (uint32_t)(mac >> 24) ^ (uint32_t)mac;
}

float cpuTempC() { return temperatureRead(); }

void reboot() {
  ESP.restart();
  while (true) {}
}

void enterBootloader(bool) {
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3)
  // Con USB nativo no hay líneas DTR/RTS que pongan el chip en descarga: se fuerza aquí
  REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
#endif
  ESP.restart();
  while (true) {}
}

void holdPin(int pin) { gpio_hold_en((gpio_num_t)pin); }

void releasePins() {
#if CONFIG_IDF_TARGET_ESP32
  gpio_deep_sleep_hold_dis();
#endif
  for (int i = 0; i < GPIO_NUM_MAX; ++i)
    if (GPIO_IS_VALID_GPIO(i)) gpio_hold_dis((gpio_num_t)i);
}

void powerOff(int pin, bool activeLow) {
#if defined(SOC_PM_SUPPORT_EXT0_WAKEUP) || defined(SOC_PM_SUPPORT_EXT_WAKEUP)
  if (pin >= 0 && esp_sleep_is_valid_wakeup_gpio((gpio_num_t)pin)) {
    gpio_num_t g = (gpio_num_t)pin;
    // Resistencia interna hacia el lado de reposo (34-39 del ESP32 no la tienen: la llevan
    // en la placa)
    if (activeLow) {
      rtc_gpio_pullup_en(g);
      rtc_gpio_pulldown_dis(g);
    } else {
      rtc_gpio_pulldown_en(g);
      rtc_gpio_pullup_dis(g);
    }
    esp_sleep_enable_ext0_wakeup(g, activeLow ? 0 : 1);
  }
#endif
#if CONFIG_IDF_TARGET_ESP32
  gpio_deep_sleep_hold_en();  // en el ESP32 clásico la retención en deep sleep va aparte
#endif
  esp_deep_sleep_start();
  while (true) {}
}

}  // namespace Platform

#else  // nRF52840

namespace Platform {

uint32_t chipId() { return NRF_FICR->DEVICEADDR[0]; }
float cpuTempC() { return readCPUTemperature(); }

void reboot() {
  NVIC_SystemReset();
  while (true) {}
}

void enterBootloader(bool serial) {
  if (serial) enterSerialDfu();
  else enterUf2Dfu();
  while (true) {}
}

void holdPin(int) {}  // en System OFF los pines conservan su estado
void releasePins() {}

void powerOff(int pin, bool activeLow) {
  // System OFF: se despierta (reiniciando) con el botón o con el reset
  if (pin >= 0) systemOff(pin, activeLow ? 0 : 1);
  uint8_t sd = 0;
  sd_softdevice_is_enabled(&sd);
  if (sd) sd_power_system_off();
  NRF_POWER->SYSTEMOFF = 1;
  while (true) {}
}

}  // namespace Platform

#endif
