// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "platform.h"

#if defined(CHIRP_ESP32)
#include "pmu.h"
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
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

Wake wakeCause() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_TIMER: return Wake::LowBatTimer;
    case ESP_SLEEP_WAKEUP_EXT0: return Wake::Button;
    default: return Wake::Cold;
  }
}

bool startedByHand() {
  esp_reset_reason_t r = esp_reset_reason();
  return r == ESP_RST_POWERON || r == ESP_RST_EXT || wakeCause() == Wake::Button;
}

// Más que el envío más largo posible (SF12 con el ancho más estrecho: dos minutos y medio)
void watchdog() {
  esp_task_wdt_init(240, true);
  enableLoopWDT();  // el núcleo avisa en cada vuelta de loop()
}
void feed() { esp_task_wdt_reset(); }

bool canWakeByPin(int pin) { return pin >= 0 && esp_sleep_is_valid_wakeup_gpio((gpio_num_t)pin); }

bool usbPowered() { return Pmu::usbPowered(); }  // solo lo sabe el AXP de las T-Beam

void sleepFor(uint32_t secs, int pin, bool activeLow) {
  esp_sleep_enable_timer_wakeup(secs * 1000000ULL);
  powerOff(pin, activeLow);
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

// La causa pasa de un arranque al siguiente en GPREGRET2 (el bootloader usa el GPREGRET)
void rebootAs(Wake cause) {
  uint8_t sd = 0, v = 0xB0 | (uint8_t)cause;
  sd_softdevice_is_enabled(&sd);
  if (sd) {
    sd_power_gpregret_clr(1, 0xFF);
    sd_power_gpregret_set(1, v);
  } else {
    NRF_POWER->GPREGRET2 = v;
  }
  reboot();
}

Wake wakeCause() {
  static int cause = -1;  // se lee una vez, antes de arrancar el Bluetooth, y se borra
  if (cause < 0) {
    uint8_t v = NRF_POWER->GPREGRET2;
    NRF_POWER->GPREGRET2 = 0;
    cause = v == (0xB0 | (uint8_t)Wake::LowBatTimer) || v == (0xB0 | (uint8_t)Wake::Button) ? v & 0x0F : 0;
  }
  return (Wake)cause;
}

bool startedByHand() {
  const uint32_t SOFT = POWER_RESETREAS_SREQ_Msk | POWER_RESETREAS_DOG_Msk | POWER_RESETREAS_LOCKUP_Msk;
  return !(readResetReason() & SOFT) || wakeCause() == Wake::Button;
}

// Una vez en marcha no se puede parar ni cambiar, tampoco en el bootloader: 5 minutos, para no
// cortar una actualización. Se para solo en System OFF
void watchdog() {
  if (NRF_WDT->RUNSTATUS) return;
  NRF_WDT->CONFIG = (WDT_CONFIG_SLEEP_Run << WDT_CONFIG_SLEEP_Pos) | (WDT_CONFIG_HALT_Pause << WDT_CONFIG_HALT_Pos);
  NRF_WDT->CRV = 300UL * 32768 - 1;
  NRF_WDT->RREN = WDT_RREN_RR0_Msk;
  NRF_WDT->TASKS_START = 1;
}
void feed() { NRF_WDT->RR[0] = WDT_RR_RR_Reload; }

bool canWakeByPin(int pin) { return pin >= 0; }

bool usbPowered() { return NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk; }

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
