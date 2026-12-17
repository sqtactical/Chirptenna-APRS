// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "platform.h"

#if defined(CHIRP_ESP32)
#include <esp_system.h>
#include <soc/rtc_cntl_reg.h>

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

}  // namespace Platform

#endif
