// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "platform.h"

#if defined(CHIRP_ESP32)
#include "pmu.h"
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

Wake wakeCause() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_TIMER: return Wake::LowBatTimer;
    case ESP_SLEEP_WAKEUP_EXT0: return Wake::Button;
    default: return Wake::Cold;
  }
}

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

#else  // nRF52840 y nRF54L

namespace Platform {

// Registros que sobreviven a un reinicio: el 0 es del bootloader, el 1 nuestro
#if defined(CHIRP_NRF54)
#define CHIRP_RETAIN(n) NRF_POWER->GPREGRET[n]
#else
#define CHIRP_RETAIN(n) (*((n) ? &NRF_POWER->GPREGRET2 : &NRF_POWER->GPREGRET))
#endif
static void retain(int n, uint8_t v) {
  uint8_t sd = 0;
  sd_softdevice_is_enabled(&sd);
  if (sd) {
    sd_power_gpregret_clr(n, 0xFF);
    sd_power_gpregret_set(n, v);
  } else {
    CHIRP_RETAIN(n) = v;
  }
}

uint32_t chipId() { return NRF_FICR->DEVICEADDR[0]; }
float cpuTempC() { return readCPUTemperature(); }

void reboot() {
  NVIC_SystemReset();
  while (true) {}
}

void enterBootloader(bool serial) {
#if defined(CHIRP_NRF54) && !defined(CHIRP_NRF54_USB)
  (void)serial;
  enterSerialDfu();  // el nRF54L15 no tiene USB: el bootloader solo va por el puerto serie
#else
  if (serial) enterSerialDfu();
  else enterUf2Dfu();
#endif
  while (true) {}
}

// La causa pasa de un arranque al siguiente en GPREGRET2 (el bootloader usa el GPREGRET)
void rebootAs(Wake cause) {
  retain(1, 0xB0 | (uint8_t)cause);
  reboot();
}

Wake wakeCause() {
  static int cause = -1;  // se lee una vez, antes de arrancar el Bluetooth, y se borra
  if (cause < 0) {
    uint8_t v = CHIRP_RETAIN(1);
    CHIRP_RETAIN(1) = 0;
    cause = v == (0xB0 | (uint8_t)Wake::LowBatTimer) || v == (0xB0 | (uint8_t)Wake::Button) ? v & 0x0F : 0;
  }
  return (Wake)cause;
}

bool canWakeByPin(int pin) { return pin >= 0; }

#if defined(CHIRP_NRF54_USB)
// Estado del VREGUSB, que Nordic no documenta: bit 2 = hay VBUS. Lo leen así TinyUSB y Zephyr
bool usbPowered() { return *(volatile uint32_t const*)((uintptr_t)NRF_VREGUSB + 0x400) & (1UL << 2); }
#elif defined(CHIRP_NRF54)
bool usbPowered() { return false; }  // sin USB propio: no puede saberlo
#else
bool usbPowered() { return NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk; }
#endif

void holdPin(int) {}  // en System OFF los pines conservan su estado
void releasePins() {}

void powerOff(int pin, bool activeLow) {
  // System OFF: se despierta (reiniciando) con el botón o con el reset
#if defined(CHIRP_NRF54)
  // El botón que lo enciende es también el del modo DFU: 0x6D le dice al bootloader que siga
  retain(0, 0x6D);
  if (pin >= 0) systemOff(pin, activeLow ? 0 : 1);
  NRF_REGULATORS->SYSTEMOFF = REGULATORS_SYSTEMOFF_SYSTEMOFF_Enter;
#else
  if (pin >= 0) systemOff(pin, activeLow ? 0 : 1);
  uint8_t sd = 0;
  sd_softdevice_is_enabled(&sd);
  if (sd) sd_power_system_off();
  NRF_POWER->SYSTEMOFF = 1;
#endif
  while (true) {}
}

}  // namespace Platform

#endif
