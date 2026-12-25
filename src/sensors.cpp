// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Autodetección de BME280 / BMP280 / BME680 en I2C (0x76 / 0x77)
#include "peripherals.h"
#include <Adafruit_BME280.h>
#include <Adafruit_BME680.h>
#include <Adafruit_BMP280.h>
#include <Wire.h>

namespace Sensors {

enum class Kind { None, BME280, BMP280, BME680 };
static Kind kind = Kind::None;
static Adafruit_BME280 bme280;
static Adafruit_BMP280 bmp280(&Wire);
static Adafruit_BME680 bme680(&Wire);
static float t = NAN, h = NAN, p = NAN;
static bool asleep = false;

static int chipId(uint8_t addr) {
  Wire.beginTransmission(addr);
  Wire.write(0xD0);
  if (Wire.endTransmission() != 0) return -1;
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

void begin() {
  const uint8_t addrs[] = {0x76, 0x77};
  for (uint8_t a : addrs) {
    int id = chipId(a);
    if (id == 0x60 && bme280.begin(a, &Wire)) { kind = Kind::BME280; break; }
    if ((id == 0x58 || id == 0x56 || id == 0x57) && bmp280.begin(a, id)) {
      kind = Kind::BMP280;
      break;
    }
    if (id == 0x61 && bme680.begin(a)) {
      bme680.setTemperatureOversampling(BME680_OS_8X);
      bme680.setHumidityOversampling(BME680_OS_2X);
      bme680.setPressureOversampling(BME680_OS_4X);
      bme680.setGasHeater(0, 0);  // sin calentador: ahorra energía
      kind = Kind::BME680;
      break;
    }
  }
  update();
}

// Historial de presión: una muestra cada 10 min, 3 h (19 muestras)
static float hist[19];
static uint8_t histN = 0, histIdx = 0;
static uint32_t lastHistMs = 0;

static void recordPressure() {
  if (isnan(p)) return;
  if (histN && millis() - lastHistMs < 600000UL) return;
  lastHistMs = millis();
  hist[histIdx] = p;
  histIdx = (histIdx + 1) % 19;
  if (histN < 19) histN++;
}

float pressureTrend3h() {
  if (histN < 2) return NAN;
  uint8_t oldest = histN < 19 ? 0 : histIdx;
  return p - hist[oldest];
}

// El BME680 ya duerme solo entre medidas; los otros dos miden sin parar mientras no se les pare
void sleep(bool on) {
  if (on == asleep) return;
  asleep = on;
  if (kind == Kind::BME280) bme280.setSampling(on ? Adafruit_BME280::MODE_SLEEP : Adafruit_BME280::MODE_NORMAL);
  if (kind == Kind::BMP280) bmp280.setSampling(on ? Adafruit_BMP280::MODE_SLEEP : Adafruit_BMP280::MODE_NORMAL);
  t = h = p = NAN;
}

void update() {
  if (asleep) return;
  switch (kind) {
    case Kind::BME280:
      t = bme280.readTemperature();
      h = bme280.readHumidity();
      p = bme280.readPressure() / 100.0f;
      break;
    case Kind::BMP280:
      t = bmp280.readTemperature();
      p = bmp280.readPressure() / 100.0f;
      break;
    case Kind::BME680:
      if (bme680.performReading()) {
        t = bme680.temperature;
        h = bme680.humidity;
        p = bme680.pressure / 100.0f;
      }
      break;
    default: break;
  }
  recordPressure();
}

const char* name() {
  switch (kind) {
    case Kind::BME280: return "BME280";
    case Kind::BMP280: return "BMP280";
    case Kind::BME680: return "BME680";
    default: return "none";
  }
}
bool hasTemp() { return kind != Kind::None && !isnan(t); }
bool hasHum() { return (kind == Kind::BME280 || kind == Kind::BME680) && !isnan(h); }
bool hasPress() { return kind != Kind::None && !isnan(p); }
float tempC() { return t; }
float hum() { return h; }
float hPa() { return p; }

}  // namespace Sensors
