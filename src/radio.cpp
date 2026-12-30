// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Arranque del LR2021/LR11x0/SX128x adaptado de Jentastic (AGPL-3.0): ver CREDITOS.md
#include "radio.h"
#include "airtime.h"
#include "aprs.h"
#include "board.h"
#include "platform.h"
#include "config.h"
#include "comms.h"
#include "lang.h"
#include <RadioLib.h>
#include <SPI.h>

#if (defined(USE_LR1121) || defined(USE_LR2021)) && __has_include("rfswitch.h")
#include "rfswitch.h"  // tabla de conmutación RF de la variante Meshtastic
#define CHIRP_HAS_VARIANT_RFSWITCH 1
#endif

// Lo de cada chip (arranque, potencias por banda, conmutadores RF y cambio de banda)
// sigue a Jentastic (src/mesh/*Interface.cpp), que usa este mismo RadioLib.

namespace Radio {

static PhysicalLayer* phy = nullptr;
static const char* chip = "none";
static int8_t maxPwr = 20;
static volatile bool irqFlag = false;
enum class Kind { None, SX126x, SX127x, LR11x0, LR2021, SX128x };
static Kind kind = Kind::None;

// ---------------------------------------------------------------- bandas
// Sub-GHz (433/868/915) y 2,4 GHz. Cada chip dice qué bandas tiene y su potencia
// máxima en cada una. Si la frecuencia configurada no es de una banda del chip, la
// radio escucha en su banda por defecto y no transmite (bandOk() == false).
static uint8_t chipBands = 0;
// Límites del chip en cada banda (los mínimos son los de RadioLib: admiten dBm negativos)
static int8_t minSub = -9, maxSub = 22, min2g4 = -18, max2g4 = 13;
static int8_t minPwr = -9;
static bool bandIsOk = false;
static bool chipOn2g4 = false;  // banda programada ahora en el chip
static bool isSx1280 = false;
static bool useDefaults = false;  // los ajustes guardados no valen: a la escucha con los de fábrica
static uint8_t errors = 0;        // envíos fallidos seguidos

struct Params {
  float f, bw;
  uint8_t sf, cr;
};

static Params eff() {
  auto& c = cfg.radio;
  Params p{c.freq, c.bw, c.sf, c.cr};
  bool want2g4 = c.freq > 1000.0f;
  bandIsOk = chipBands & (want2g4 ? BAND_2G4 : BAND_SUB);
  if (useDefaults) bandIsOk = false;
  if (!bandIsOk)
    p = (chipBands & BAND_SUB) ? Params{433.775f, 125.0f, 12, 5} : Params{2427.0f, 812.5f, 12, 5};
  bool is2g4 = p.f > 1000.0f;
  // Anchos de 2,4 GHz: 203,125 / 406,25 / 812,5 en los tres chips y 1625 sólo en el SX1280.
  // 203 se admite pero no es el preset: sin TCXO (20 ppm son ±48 kHz) puede salirse de la
  // tolerancia. Un ancho que el chip no tenga pasa a 812,5, como el LORA_24 de Meshtastic.
  if (is2g4) {
    auto is = [&](float v) { return fabsf(p.bw - v) < 0.01f; };
    bool ok = is(203.125f) || is(406.25f) || is(812.5f) || (isSx1280 && is(1625.0f));
    if (!ok) p.bw = 812.5f;
  }
  if (!is2g4 && p.bw > 510.0f) p.bw = 125.0f;
  // SX1280 con amplificador (E28-2G4M27S y similares): el chip no puede pasar de
  // SX128X_PA_MAX_POWER o se funde el PA. Va marcado por defecto (cfg.radio.pa24).
  if (isSx1280) max2g4 = cfg.radio.pa24 ? SX128X_PA_MAX_POWER : SX128X_MAX_POWER;
  maxPwr = is2g4 ? max2g4 : maxSub;
  minPwr = is2g4 ? min2g4 : minSub;
  return p;
}

#if defined(USE_SX1262) || defined(USE_SX1268) || defined(USE_LLCC68)
static SX126x* sx126x = nullptr;
#endif
#if defined(USE_RF95)
static SX1276* sx127x = nullptr;
#endif
#if defined(USE_LR1121)
static LR1121* lr11 = nullptr;
#endif
#if defined(USE_LR2021)
static LR2021* lr20 = nullptr;
#endif
#if defined(USE_SX1280)
static SX1280* sx128x = nullptr;
#endif

static void CHIRP_ISR onIrq() { irqFlag = true; }

static void spiBegin() {
#if defined(CHIRP_ESP32)
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI);  // en ESP32 los pines van en begin()
#else
#if defined(LORA_SCK) && defined(LORA_MISO) && defined(LORA_MOSI)
  SPI.setPins(LORA_MISO, LORA_SCK, LORA_MOSI);
#endif
  SPI.begin();
#endif
}

static int8_t clampPower(int8_t p) {
  if (p > maxPwr) p = maxPwr;
  if (p < minPwr) p = minPwr;
  return p;
}

static void fail() {
  chip = "none";
  chipBands = 0;
  isSx1280 = false;
}

// ---------------------------------------------------------------- SX126x
#if defined(USE_SX1262) || defined(USE_SX1268) || defined(USE_LLCC68)
static int beginSX126x(SX126x* r, float tcxo) {
  auto& c = cfg.radio;
  Params p = eff();
  int st = RADIOLIB_ERR_UNKNOWN;
#if defined(USE_SX1262)
  if (!strcmp(chip, "SX1262"))
    st = static_cast<SX1262*>(r)->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power),
                                        c.preamble, tcxo);
#endif
#if defined(USE_SX1268)
  if (!strcmp(chip, "SX1268"))
    st = static_cast<SX1268*>(r)->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power),
                                        c.preamble, tcxo);
#endif
#if defined(USE_LLCC68)
  if (!strcmp(chip, "LLCC68"))
    st = static_cast<LLCC68*>(r)->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power),
                                        c.preamble, tcxo);
#endif
  return st;
}

static bool trySX126x(const char* name) {
  Module* m = new Module(SX126X_CS, SX126X_DIO1, SX126X_RESET, SX126X_BUSY, SPI);
  SX126x* r = nullptr;
#if defined(USE_SX1262)
  if (!strcmp(name, "SX1262")) r = new SX1262(m);
#endif
#if defined(USE_SX1268)
  if (!strcmp(name, "SX1268")) r = new SX1268(m);
#endif
#if defined(USE_LLCC68)
  if (!strcmp(name, "LLCC68")) r = new LLCC68(m);
#endif
  if (!r) return false;
  chip = name;
  chipBands = BAND_SUB;
  minSub = -9;  // SX1262/SX1268/LLCC68
  maxSub = SX126X_MAX_POWER;
  int st = beginSX126x(r, SX126X_DIO3_TCXO_VOLTAGE);
#if defined(TCXO_OPTIONAL)
  if (st == RADIOLIB_ERR_SPI_CMD_FAILED || st == RADIOLIB_ERR_SPI_CMD_INVALID)
    st = beginSX126x(r, 0);  // módulo sin TCXO (cristal)
#endif
  if (st != RADIOLIB_ERR_NONE) {
    delete r;
    fail();
    return false;
  }
#if defined(SX126X_DIO2_AS_RF_SWITCH)
  r->setDio2AsRfSwitch(true);
#endif
#if defined(SX126X_RXEN) || defined(SX126X_TXEN)
#ifndef SX126X_RXEN
#define SX126X_RXEN RADIOLIB_NC
#endif
#ifndef SX126X_TXEN
#define SX126X_TXEN RADIOLIB_NC
#endif
  r->setRfSwitchPins(SX126X_RXEN, SX126X_TXEN);
#endif
  r->setCurrentLimit(140);
  r->setRxBoostedGainMode(cfg.radio.boostedRx);
  r->setCRC(true);
  sx126x = r;
  phy = r;
  kind = Kind::SX126x;
  chipOn2g4 = false;
  return true;
}
#endif

// ---------------------------------------------------------------- SX127x
#if defined(USE_RF95)
static bool trySX127x() {
  auto& c = cfg.radio;
  SX1276* r = new SX1276(new Module(LORA_CS, LORA_DIO0, LORA_RESET, LORA_DIO1, SPI));
  chipBands = BAND_SUB;
  minSub = 2;  // salida PA_BOOST (la que usan los módulos RFM95)
  maxSub = RF95_MAX_POWER;
  Params p = eff();
  int st = r->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power), c.preamble);
  if (st != RADIOLIB_ERR_NONE) {
    delete r;
    fail();
    return false;
  }
  r->setCurrentLimit(120);
  r->setCRC(true);
  chip = "SX127x";
  sx127x = r;
  phy = r;
  kind = Kind::SX127x;
  chipOn2g4 = false;
  return true;
}
#endif

// ---------------------------------------------------------------- LR1121
#if defined(USE_LR1121)
// Si la variante es LR2021 (Jentastic), su rfswitch.h es para el LR2021: el LR1121
// usa entonces la tabla por defecto.
#if defined(CHIRP_HAS_VARIANT_RFSWITCH) && !defined(LR2021_DIO_AS_RF_SWITCH)
#define LR11_DIO_PINS rfswitch_dio_pins
#define LR11_TABLE rfswitch_table
#else
// Tabla por defecto (la de los módulos LR1121 más comunes, DIO5/DIO6)
static const uint32_t lr11DefaultPins[] = {RADIOLIB_LR11X0_DIO5, RADIOLIB_LR11X0_DIO6,
                                           RADIOLIB_NC, RADIOLIB_NC, RADIOLIB_NC};
static const Module::RfSwitchMode_t lr11DefaultTable[] = {
    {LR11x0::MODE_STBY, {LOW, LOW}},   {LR11x0::MODE_RX, {HIGH, LOW}},
    {LR11x0::MODE_TX, {HIGH, HIGH}},   {LR11x0::MODE_TX_HP, {LOW, HIGH}},
    {LR11x0::MODE_TX_HF, {LOW, LOW}},  {LR11x0::MODE_GNSS, {LOW, LOW}},
    {LR11x0::MODE_WIFI, {LOW, LOW}},   END_OF_MODE_TABLE,
};
#define LR11_DIO_PINS lr11DefaultPins
#define LR11_TABLE lr11DefaultTable
#endif

// Conmutadores externos de banda (pines de placa), como LR11x0Interface de Jentastic
static void lr11FrontEnd(bool hf) {
#ifdef LR11X0_RF_SWITCH_SUBGHZ
  pinMode(LR11X0_RF_SWITCH_SUBGHZ, OUTPUT);
  digitalWrite(LR11X0_RF_SWITCH_SUBGHZ, hf ? LOW : HIGH);
#endif
#ifdef LR11X0_RF_SWITCH_2_4GHZ
  pinMode(LR11X0_RF_SWITCH_2_4GHZ, OUTPUT);
  digitalWrite(LR11X0_RF_SWITCH_2_4GHZ, hf ? HIGH : LOW);
#endif
  (void)hf;
}

static int lr11Power(LR1121* r, bool hf) {
  int8_t p = clampPower(cfg.radio.power);
#ifdef LR11X0_FORCE_HP_PA
  // Placas cuya antena sub-GHz sólo cuelga del PA de alta potencia (límite inferior -9 dBm)
  if (!hf) return r->setOutputPower(p < -9 ? (int8_t)-9 : p, true);
#endif
  (void)hf;
  return r->setOutputPower(p);
}

static int beginLR1121(LR1121* r) {
  auto& c = cfg.radio;
  Params p = eff();
  bool hf = p.f > 1000.0f;
  lr11FrontEnd(hf);
  delay(10);  // estabilización del TCXO
  int st = r->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power), c.preamble,
                    LR11X0_DIO3_TCXO_VOLTAGE);
  if (st != RADIOLIB_ERR_NONE) return st;
  r->setCRC(2);
  lr11Power(r, hf);
  chipOn2g4 = hf;
  return st;
}

static bool tryLR1121() {
  LR1121* r = new LR1121(
      new Module(LR1121_SPI_NSS_PIN, LR1121_IRQ_PIN, LR1121_NRESET_PIN, LR1121_BUSY_PIN, SPI));
  r->setRfSwitchTable(LR11_DIO_PINS, LR11_TABLE);
  chipBands = BAND_SUB | BAND_2G4;
#ifdef LR11X0_FORCE_HP_PA
  minSub = -9;   // sólo el PA de alta potencia
#else
  minSub = -17;  // el de baja potencia llega a -17 dBm
#endif
  maxSub = LR1110_MAX_POWER;
  min2g4 = -18;
  max2g4 = LR1120_MAX_POWER;
  if (beginLR1121(r) != RADIOLIB_ERR_NONE) {
    delete r;
    fail();
    return false;
  }
  chip = "LR1121";
  lr11 = r;
  phy = r;
  kind = Kind::LR11x0;
  return true;
}
#endif

// ---------------------------------------------------------------- LR2021
#if defined(USE_LR2021)
// Secuencia de arranque copiada de Jentastic (src/mesh/LR20x0Interface.cpp), que es
// donde el LR2021 está probado en hardware: IRQ por DIO configurable, TCXO con
// reintento, XOSC en standby, CRC de 2 bytes, tabla RF por DIO, ganancia RX boost,
// conmutadores de banda y begin() completo al pasar de sub-GHz a 2,4 GHz o al revés.
#if defined(LR2021_DIO3_TCXO_VOLTAGE)
static float lr20Tcxo = LR2021_DIO3_TCXO_VOLTAGE;
#elif defined(TCXO_OPTIONAL)
static float lr20Tcxo = 1.6f;
#else
static float lr20Tcxo = 0;
#endif

static void lr20FrontEnd(bool hf) {
#ifdef LR2021_RF_SWITCH_SUBGHZ
  pinMode(LR2021_RF_SWITCH_SUBGHZ, OUTPUT);
  digitalWrite(LR2021_RF_SWITCH_SUBGHZ, hf ? LOW : HIGH);
#endif
#ifdef LR2021_RF_SWITCH_2_4GHZ
  pinMode(LR2021_RF_SWITCH_2_4GHZ, OUTPUT);
  digitalWrite(LR2021_RF_SWITCH_2_4GHZ, hf ? HIGH : LOW);
#endif
  (void)hf;
}

static int beginLR2021(LR2021* r) {
  auto& c = cfg.radio;
  Params p = eff();
  bool hf = p.f > 1000.0f;
  lr20FrontEnd(hf);
  delay(10);  // estabilización del TCXO tras el arranque
  int st = r->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power), c.preamble, lr20Tcxo);
  if (st == RADIOLIB_ERR_SPI_CMD_FAILED) {
    delay(100);
    st = r->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power), c.preamble, lr20Tcxo);
  }
#if defined(TCXO_OPTIONAL)
  if (st != RADIOLIB_ERR_NONE && st != RADIOLIB_ERR_CHIP_NOT_FOUND && lr20Tcxo > 0) {
    lr20Tcxo = 0;  // módulo con cristal
    st = r->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power), c.preamble, lr20Tcxo);
  }
#endif
  if (st != RADIOLIB_ERR_NONE) return st;
  if (lr20Tcxo > 0) r->setStandbyXOSC(true);
  r->setCRC(2);
#if defined(LR2021_DIO_AS_RF_SWITCH) && defined(CHIRP_HAS_VARIANT_RFSWITCH)
  // Las variantes de Jentastic exponen la tabla como lr20x0_rfswitch_*
  r->setRfSwitchTable(lr20x0_rfswitch_dio_pins, lr20x0_rfswitch_table);
#endif
  r->setRxBoostedGainMode(cfg.radio.boostedRx ? LR2021_RX_GAIN_BOOST_LEVEL : 0);
  chipOn2g4 = hf;
  return st;
}

static bool tryLR2021() {
  LR2021* r = new LR2021(
      new Module(LR2021_SPI_NSS_PIN, LR2021_IRQ_PIN, LR2021_NRESET_PIN, LR2021_BUSY_PIN, SPI));
#ifdef LR2021_IRQ_DIO_NUM
  r->irqDioNum = LR2021_IRQ_DIO_NUM;  // p.ej. NiceRF saca la IRQ por DIO9
#endif
  chipBands = BAND_SUB | BAND_2G4;
  minSub = -9;
  maxSub = LR2021_MAX_POWER;
  min2g4 = -19;
  max2g4 = LR2021_MAX_POWER_HF;
  if (beginLR2021(r) != RADIOLIB_ERR_NONE) {
    delete r;
    fail();
    return false;
  }
  chip = "LR2021";
  lr20 = r;
  phy = r;
  kind = Kind::LR2021;
  return true;
}
#endif

// ---------------------------------------------------------------- SX1280
#if defined(USE_SX1280)
// Como SX128xInterface de Jentastic: RXEN/TXEN a LOW antes de arrancar, CRC de 2 bytes,
// 13 dBm de máximo salvo que la placa diga otra cosa (SX128X_MAX_POWER).
static bool trySX1280() {
#if defined(SX128X_RXEN)
  pinMode(SX128X_RXEN, OUTPUT);
  digitalWrite(SX128X_RXEN, LOW);
#endif
#if defined(SX128X_TXEN)
  pinMode(SX128X_TXEN, OUTPUT);
  digitalWrite(SX128X_TXEN, LOW);
#endif
  auto& c = cfg.radio;
  SX1280* r = new SX1280(new Module(SX128X_CS, SX128X_DIO1, SX128X_RESET, SX128X_BUSY, SPI));
  chipBands = BAND_2G4;
  min2g4 = -18;
  isSx1280 = true;  // eff() fija el máximo: 1 dBm con PA externo, 13 sin él
  Params p = eff();
  int st = r->begin(p.f, p.bw, p.sf, p.cr, c.sync, clampPower(c.power), c.preamble);
  if (st != RADIOLIB_ERR_NONE) {
    delete r;
    fail();
    return false;
  }
#if defined(SX128X_RXEN) || defined(SX128X_TXEN)
#ifndef SX128X_RXEN
#define SX128X_RXEN RADIOLIB_NC
#endif
#ifndef SX128X_TXEN
#define SX128X_TXEN RADIOLIB_NC
#endif
  r->setRfSwitchPins(SX128X_RXEN, SX128X_TXEN);  // p.ej. TXEN en P1.06 del Pro Micro
#endif
  r->setCRC(2);
  chip = "SX1280";
  sx128x = r;
  phy = r;
  kind = Kind::SX128x;
  chipOn2g4 = true;
  return true;
}
#endif

static RxWatch watch;
static const RadioLibIrqFlags_t IRQ_STAGES =
    (1UL << RADIOLIB_IRQ_PREAMBLE_DETECTED) | (1UL << RADIOLIB_IRQ_HEADER_VALID) | (1UL << RADIOLIB_IRQ_HEADER_ERR);

static void startRx() {
  if (!phy) return;
  irqFlag = false;
  watch.reset();
  // Como startReceive() sin argumentos, pero apuntando además el preámbulo (ver receiving()).
  // El pin de interrupción sigue saltando solo con el paquete completo.
  const RadioLibIrqFlags_t flags = RADIOLIB_IRQ_RX_DEFAULT_FLAGS | (1UL << RADIOLIB_IRQ_PREAMBLE_DETECTED);
  switch (kind) {
    case Kind::SX126x: phy->startReceive(RADIOLIB_SX126X_RX_TIMEOUT_INF, flags); break;
    case Kind::LR11x0: phy->startReceive(RADIOLIB_LR11X0_RX_TIMEOUT_INF, flags); break;
    case Kind::LR2021: phy->startReceive(RADIOLIB_LR2021_RX_TIMEOUT_INF, flags); break;
    case Kind::SX128x: phy->startReceive(RADIOLIB_SX128X_RX_TIMEOUT_INF, flags); break;
    default: phy->startReceive(); break;  // el SX127x no tiene aviso de preámbulo en LoRa
  }
}

static float symbolMs() { return (float)(1UL << cfg.radio.sf) / cfg.radio.bw; }

uint32_t backoffMs(bool urgent) {
  return 10 + (uint32_t)((urgent ? 5 + random(15) : 10 + random(50)) * symbolMs());
}

bool receiving() {
  if (!phy) return false;
  if (irqFlag) return true;  // completo y sin leer: transmitir ahora lo borraría
  uint8_t s = RxWatch::IDLE;
#if defined(USE_RF95)
  if (kind == Kind::SX127x) {
    // Estado del receptor en este instante: bit 3 cabecera válida, bit 1 enganchado a una señal
    uint8_t m = sx127x->getModemStatus();
    s = (m & 0x08) ? RxWatch::HEADER : (m & 0x02) ? RxWatch::PREAMBLE : RxWatch::IDLE;
  } else
#endif
  {
    uint32_t f = phy->getIrqFlags();
    auto has = [&](RadioLibIrqType_t t) { return (f & phy->getIrqMapped(1UL << t)) != 0; };
    if (has(RADIOLIB_IRQ_RX_DONE)) return true;
    if (has(RADIOLIB_IRQ_HEADER_ERR)) phy->clearIrq(IRQ_STAGES);  // cabecera rota: no llegará
    else if (has(RADIOLIB_IRQ_HEADER_VALID)) s = RxWatch::HEADER;
    else if (has(RADIOLIB_IRQ_PREAMBLE_DETECTED)) s = RxWatch::PREAMBLE;
  }
  // Del preámbulo a la cabecera: lo que queda de preámbulo, los 8 símbolos de la cabecera y margen
  uint32_t preMs = 20 + (uint32_t)((cfg.radio.preamble + 20) * symbolMs());
  bool rx = watch.step(s, millis(), preMs, 50 + Airtime::loraMs(255));
  // Aviso caducado: se borra para poder ver el siguiente (en el SX127x se borra solo)
  if (watch.stale && kind != Kind::SX127x) phy->clearIrq(IRQ_STAGES);
  return rx;
}

// Prueba los chips compilados para esta placa y se queda con el primero que responde
static bool findChip() {
  bool ok = false;
#if defined(USE_LR2021)
  if (!ok) ok = tryLR2021();
#endif
#if defined(USE_LR1121)
  if (!ok) ok = tryLR1121();
#endif
  // El SX127x va antes que los SX126x: buscar un SX126x en una placa que no lo tiene puede
  // tardar decenas de segundos (RadioLib espera hasta 1 s al pin BUSY en cada uno de sus 10
  // intentos), mientras que el SX127x no tiene BUSY y se descarta en unos 100 ms.
  // T-Beam: las hay con SX1276 y con SX1262.
#if defined(USE_RF95)
  if (!ok) ok = trySX127x();
#endif
#if defined(USE_SX1262)
  if (!ok) ok = trySX126x("SX1262");
#endif
#if defined(USE_SX1268)
  if (!ok) ok = trySX126x("SX1268");
#endif
#if defined(USE_LLCC68)
  if (!ok) ok = trySX126x("LLCC68");
#endif
#if defined(USE_SX1280)
  if (!ok) ok = trySX1280();
#endif
  return ok;
}

bool begin() {
#if defined(SX126X_POWER_EN)
  pinMode(SX126X_POWER_EN, OUTPUT);
  digitalWrite(SX126X_POWER_EN, HIGH);
  delay(10);
#endif
#if defined(LR2021_POWER_EN)
  pinMode(LR2021_POWER_EN, OUTPUT);
  digitalWrite(LR2021_POWER_EN, HIGH);
  delay(10);
#endif
  // Amplificador externo (FEM) de la Heltec V4, como en Meshtastic: alimentación, chip
  // activado, PA completo (GC1109, V4.2) y recepción con LNA (KCT8103L, V4.3). El cambio
  // TX/RX lo hace el DIO2 del SX1262.
#if defined(LORA_PA_POWER)
  pinMode(LORA_PA_POWER, OUTPUT);
  digitalWrite(LORA_PA_POWER, HIGH);
  delay(1);
#endif
#if defined(LORA_GC1109_PA_EN)
  pinMode(LORA_GC1109_PA_EN, OUTPUT);
  digitalWrite(LORA_GC1109_PA_EN, HIGH);
#endif
#if defined(LORA_GC1109_PA_TX_EN)
  pinMode(LORA_GC1109_PA_TX_EN, OUTPUT);
  digitalWrite(LORA_GC1109_PA_TX_EN, HIGH);
#endif
#if defined(LORA_KCT8103L_PA_CTX)
  pinMode(LORA_KCT8103L_PA_CTX, OUTPUT);
  digitalWrite(LORA_KCT8103L_PA_CTX, LOW);
#endif
  spiBegin();
  static bool first = true;
  if (first && ConfigStore::radioRejected()) useDefaults = true;  // lo guardado no valía
  first = false;
  bool ok = findChip();
  if (!ok && !useDefaults) {
    // ¿No está, o no admite lo configurado? Con los valores de fábrica se sabe
    useDefaults = true;
    ok = findChip();
    if (!ok) useDefaults = false;
  }
  if (!ok) return false;
  phy->setPacketReceivedAction(onIrq);
  errors = 0;
  startRx();
  return true;
}
bool rejected() { return useDefaults; }

void keepAlive() {
  static const uint16_t WAIT_MIN[] = {1, 5, 30, 360};
  static uint32_t at = 0;
  static uint8_t tries = 0;
  if (phy && errors < 3) {
    at = millis();
    return;
  }
  if (millis() - at < WAIT_MIN[tries] * 60000UL) return;
  if (tries < 3) tries++;
  phy = nullptr;
  kind = Kind::None;
  Platform::feed();
  bool ok = begin();
  Platform::feed();
  at = millis();
  errors = 0;
  Comms::log(ok ? TR("Radio arrancada otra vez", "Radio restarted") : TR("La radio sigue sin responder", "Radio still not responding"));
}

bool reconfigure() {
  if (!phy) return false;
  useDefaults = false;
  auto& c = cfg.radio;
  Params p = eff();
  bool to2g4 = p.f > 1000.0f;
  phy->standby();
  int st = RADIOLIB_ERR_NONE;

  // Cambio de banda en un chip de doble banda: begin() completo, como Jentastic
  // (en el LR2021 el cambio en vivo de potencia entre bandas devuelve -706).
  if (to2g4 != chipOn2g4) {
    switch (kind) {
#if defined(USE_LR1121)
      case Kind::LR11x0: st = beginLR1121(lr11); break;
#endif
#if defined(USE_LR2021)
      case Kind::LR2021: st = beginLR2021(lr20); break;
#endif
      default: break;
    }
    startRx();
    return st == RADIOLIB_ERR_NONE;
  }

  st |= phy->setFrequency(p.f);
  switch (kind) {
#if defined(USE_SX1262) || defined(USE_SX1268) || defined(USE_LLCC68)
    case Kind::SX126x:
      st |= sx126x->setBandwidth(p.bw);
      st |= sx126x->setSpreadingFactor(p.sf);
      st |= sx126x->setCodingRate(p.cr);
      st |= sx126x->setSyncWord(c.sync);
      st |= sx126x->setPreambleLength(c.preamble);
      sx126x->setRxBoostedGainMode(c.boostedRx);
      break;
#endif
#if defined(USE_RF95)
    case Kind::SX127x:
      st |= sx127x->setBandwidth(p.bw);
      st |= sx127x->setSpreadingFactor(p.sf);
      st |= sx127x->setCodingRate(p.cr);
      st |= sx127x->setSyncWord(c.sync);
      st |= sx127x->setPreambleLength(c.preamble);
      break;
#endif
#if defined(USE_LR1121)
    case Kind::LR11x0:
      // A 2,4 GHz el LR1121 usa la tabla de anchos altos y hay que decírselo (Jentastic igual)
      st |= lr11->setBandwidth(p.bw, to2g4);
      st |= lr11->setSpreadingFactor(p.sf);
      st |= lr11->setCodingRate(p.cr);
      st |= lr11->setSyncWord(c.sync);
      st |= lr11->setPreambleLength(c.preamble);
      break;
#endif
#if defined(USE_LR2021)
    case Kind::LR2021:
      st |= lr20->setBandwidth(p.bw);
      st |= lr20->setSpreadingFactor(p.sf);
      st |= lr20->setCodingRate(p.cr);
      st |= lr20->setSyncWord(c.sync);
      st |= lr20->setPreambleLength(c.preamble);
      lr20->setRxBoostedGainMode(c.boostedRx ? LR2021_RX_GAIN_BOOST_LEVEL : 0);
      break;
#endif
#if defined(USE_SX1280)
    case Kind::SX128x:
      st |= sx128x->setBandwidth(p.bw);
      st |= sx128x->setSpreadingFactor(p.sf);
      st |= sx128x->setCodingRate(p.cr);
      st |= sx128x->setSyncWord(c.sync);
      st |= sx128x->setPreambleLength(c.preamble);
      break;
#endif
    default: break;
  }
  // La potencia al final: depende de la banda ya programada
#if defined(USE_LR1121)
  if (kind == Kind::LR11x0)
    st |= lr11Power(lr11, to2g4);
  else
#endif
    st |= phy->setOutputPower(clampPower(c.power));
  startRx();
  return st == RADIOLIB_ERR_NONE;
}

const char* chipName() { return chip; }
bool ready() { return phy != nullptr; }
uint8_t bands() { return chipBands; }
bool bandOk() { return phy != nullptr && bandIsOk; }
int8_t maxPower() { return maxPwr; }
int8_t minPower() { return minPwr; }
int8_t maxPowerSub() { return maxSub; }
int8_t minPowerSub() { return minSub; }
int8_t maxPower2g4() { return isSx1280 ? SX128X_MAX_POWER : max2g4; }  // sin contar el PA
int8_t minPower2g4() { return min2g4; }
bool sx1280() { return isSx1280; }

void sleep() {
  if (phy) phy->sleep();
  auto off = [](int pin, int level) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, level);
    Platform::holdPin(pin);
  };
  (void)off;
  // NSS en alto: que el chip no se despierte con el pin al aire
#if defined(SX126X_CS)
  off(SX126X_CS, HIGH);
#endif
#if defined(LORA_CS)
  off(LORA_CS, HIGH);
#endif
#if defined(LORA_GC1109_PA_TX_EN)
  off(LORA_GC1109_PA_TX_EN, LOW);
#endif
#if defined(LORA_GC1109_PA_EN)
  off(LORA_GC1109_PA_EN, LOW);
#endif
#if defined(LORA_PA_POWER)
  off(LORA_PA_POWER, LOW);
#endif
#if defined(SX126X_POWER_EN)
  off(SX126X_POWER_EN, LOW);
#endif
#if defined(LR2021_POWER_EN)
  off(LR2021_POWER_EN, LOW);
#endif
}

Tx send(const String& payload, TxWait::Act act) {
  if (!phy || !bandIsOk) return Tx::Error;  // nunca en una banda distinta de la configurada
  // Escucha antes de hablar. Primero sin tocar la radio, porque la escucha (CAD) corta lo que
  // se esté recibiendo; solo si no entra nada se hace, para oír lo que acaba de empezar.
  if (act != TxWait::Act::Now && receiving()) return Tx::Busy;
  if (act == TxWait::Act::Listen) {
    int cad = phy->scanChannel();
    if (cad == RADIOLIB_LORA_DETECTED || cad == RADIOLIB_PREAMBLE_DETECTED) {
      startRx();  // a recibirlo
      return Tx::Busy;
    }
  }
  String frame = String(LORA_APRS_PREFIX) + payload;
  uint32_t t0 = millis();
  int st = phy->transmit((uint8_t*)frame.c_str(), frame.length());
  if (st == RADIOLIB_ERR_NONE) errors = 0;
  else if (errors < 255) errors++;
  if (st == RADIOLIB_ERR_NONE) Airtime::addTx(millis() - t0);  // transmit() espera al final del envío
  startRx();
  return st == RADIOLIB_ERR_NONE ? Tx::Sent : Tx::Error;
}

bool receive(String& out, float& rssi, float& snr) {
  if (!phy) return false;
  if (!irqFlag) {
    // Se mira a menudo, aunque no haya nada que enviar, para saber cuándo empezó cada aviso
    static uint32_t last = 0;
    if (millis() - last >= 20) {
      last = millis();
      receiving();
    }
    return false;
  }
  irqFlag = false;
  size_t len = phy->getPacketLength();
  if (len == 0 || len > 255) {
    startRx();
    return false;
  }
  Airtime::addRx(Airtime::loraMs(len));  // ocupó el canal aunque luego falle el CRC
  uint8_t buf[256];
  int st = phy->readData(buf, len);
  rssi = phy->getRSSI();
  snr = phy->getSNR();
  startRx();
  if (st != RADIOLIB_ERR_NONE) return false;
  out = "";
  out.reserve(len);
  for (size_t i = 0; i < len; ++i) out += (char)buf[i];
  return true;
}

}  // namespace Radio
