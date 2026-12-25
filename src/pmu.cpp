// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Gestor de energía AXP192 / AXP2101 de las T-Beam: sin él encendido no tienen alimentación
// ni la radio ni el GPS. Raíles como en Meshtastic (Power.cpp, GPL-3.0): ver CREDITOS.md
#include "pmu.h"
#include "board.h"

#if defined(CHIRP_ESP32) && (defined(HAS_AXP192) || defined(HAS_AXP2101))
#include <Wire.h>
#include <XPowersLib.h>

namespace Pmu {

static XPowersLibInterface* pmu = nullptr;
static uint8_t gpsRail = 0;

void begin() {
#if defined(PMU_USE_WIRE1)
  TwoWire& bus = Wire1;
  const int sda = I2C_SDA1, scl = I2C_SCL1;
#else
  TwoWire& bus = Wire;
  const int sda = I2C_SDA, scl = I2C_SCL;
#endif
  // Las T-Beam 1.2 llevan AXP2101 aunque la variante diga AXP192: se prueban los dos
  auto* a2101 = new XPowersAXP2101(bus, sda, scl, AXP2101_SLAVE_ADDRESS);
  if (a2101->init()) {
    pmu = a2101;
    // LED azul (el de carga del AXP): sin configurarlo se queda siempre encendido; así solo
    // luce mientras carga, como en el firmware de LilyGO
    pmu->setChargingLedMode(XPOWERS_CHG_LED_CTRL_CHG);
    // Todos los LDO de periféricos a 3,3 V: radio, GPS, sensores, OLED y tarjeta SD
    // (en la T-Beam 1.2 la radio va en ALDO2 y el GPS en ALDO3; en la S3 Supreme, en ALDO3 y ALDO4)
    const uint8_t chans[] = {XPOWERS_ALDO1, XPOWERS_ALDO2, XPOWERS_ALDO3, XPOWERS_ALDO4, XPOWERS_BLDO1};
    for (uint8_t c : chans) {
      pmu->setPowerChannelVoltage(c, 3300);
      pmu->enablePowerOutput(c);
    }
    pmu->setPowerChannelVoltage(XPOWERS_VBACKUP, 3300);  // pila del reloj del GPS
    pmu->enablePowerOutput(XPOWERS_VBACKUP);
    a2101->enableBattVoltageMeasure();
    a2101->enableBattDetection();
    // Sin NTC en el conector: si el AXP2101 mide el pin TS cree que la batería está fuera de
    // temperatura y no la carga (Meshtastic también lo desactiva)
    a2101->disableTSPinMeasure();
#if defined(PMU_USE_WIRE1)
    gpsRail = XPOWERS_ALDO4;  // T-Beam S3 Supreme
#else
    gpsRail = XPOWERS_ALDO3;  // T-Beam 1.2
#endif
    return;
  }
  delete a2101;
  auto* a192 = new XPowersAXP192(bus, sda, scl, AXP192_SLAVE_ADDRESS);
  if (a192->init()) {
    pmu = a192;
    pmu->setChargingLedMode(XPOWERS_CHG_LED_CTRL_CHG);  // LED de carga: solo cargando
    // T-Beam 1.0/1.1: LDO2 radio, LDO3 GPS, DCDC1 OLED
    const uint8_t chans[] = {XPOWERS_LDO2, XPOWERS_LDO3, XPOWERS_DCDC1};
    for (uint8_t c : chans) {
      pmu->setPowerChannelVoltage(c, 3300);
      pmu->enablePowerOutput(c);
    }
    a192->enableBattVoltageMeasure();
    a192->enableBattDetection();
    gpsRail = XPOWERS_LDO3;
    return;
  }
  delete a192;
}

bool present() { return pmu != nullptr; }

// Como en Meshtastic (GPS.cpp): el GPS del T-Beam se apaga cortando su raíl del AXP. La pila
// de respaldo (VBACKUP) sigue cargada, así que al volver a encenderlo fija en caliente.
bool setGps(bool on) {
  if (!pmu || !gpsRail) return false;
  if (on) pmu->enablePowerOutput(gpsRail);
  else pmu->disablePowerOutput(gpsRail);
  return true;
}

bool shutdown() {
  if (!pmu) return false;
  pmu->shutdown();
  return true;
}

bool usbPowered() { return pmu && pmu->isVbusIn(); }

float battVolts() {
  if (!pmu || !pmu->isBatteryConnect()) return 0;
  return pmu->getBattVoltage() / 1000.0f;
}

}  // namespace Pmu

#else

namespace Pmu {
void begin() {}
bool present() { return false; }
bool setGps(bool) { return false; }
bool shutdown() { return false; }
bool usbPowered() { return false; }
float battVolts() { return 0; }
}  // namespace Pmu

#endif
