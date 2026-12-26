#pragma once

/*
 * PM-nRF54L15 rev E and rev F: Pro Micro nRF52840 drop-in with an nRF54LM20A and native USB.
 * https://github.com/sqtactical/PM-nRF54L15
 *
 * The header follows the nrf52_promicro_diy_tcxo pinout. Two boards exist, with different internal pins:
 * PM_NRF54LM20A_MODULE (rev E, Minew ME54BS13 module) and PM_NRF54LM20A_CHIP (rev F, bare QFN52 chip).
 * The versions without a charger and the MaxMicro ones have the same pins as their base board.
 *
 * Arduino pin = physical GPIO: P0.n = n, P1.n = 32 + n, P2.n = 64 + n, P3.n = 96 + n.
 *
 * | Pin | Function   | rev E / rev F | | Pin | Function | rev E / rev F |
 * | --- | ---------- | ------------- | | --- | -------- | ------------- |
 * | 006 | Serial2 RX | P1.16 / P1.05 | | 031 | VBAT ADC | P1.30 / P1.03 |
 * | 008 | Serial2 TX | P1.17 / P1.04 | | 029 | BUSY     | P1.04 / P1.31 |
 * | 017 | RXEN       | P2.00 / P1.02 | | 002 | MISO     | P2.04 / P2.04 |
 * | 020 | GPS_TX     | P1.19 / P1.07 | | 115 | MOSI     | P2.02 / P2.02 |
 * | 022 | GPS_RX     | P1.18 / P1.08 | | 113 | CS       | P1.00 / P1.30 |
 * | 024 | GPS_EN     | P1.26 / P1.09 | | 111 | SCK      | P2.01 / P2.01 |
 * | 100 | BUTTON     | P1.23 / P0.06 | | 010 | DIO1/IRQ | P1.06 / P1.29 |
 * | 011 | SCL        | P0.07 / P0.07 | | 009 | RESET    | P0.01 / P2.03 |
 * | 104 | SDA        | P0.08 / P0.08 | | 106 | Free pin | P1.15 / P0.04 |
 *
 * Serial peripherals are port bound: SERIAL00 -> P2, SERIAL2x -> P1, SERIAL30 -> P0. P2 has no pin interrupts.
 */

#if defined(PM_NRF54LM20A_MODULE) == defined(PM_NRF54LM20A_CHIP)
#error "Define exactly one of PM_NRF54LM20A_MODULE or PM_NRF54LM20A_CHIP"
#endif

#define VARIANT_MCK (128000000ul)
#define USE_LFXO // 32.768 kHz crystal: inside the module on rev E, Y2 on rev F

#include "WVariant.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PINS_COUNT (109)
#define NUM_DIGITAL_PINS (109)
#define NUM_ANALOG_INPUTS (8)
#define NUM_ANALOG_OUTPUTS (0)
#define ADC_RESOLUTION 14

#ifdef PM_NRF54LM20A_MODULE
#define PIN_LED1 (64 + 8) // P2.08
#define PIN_BUTTON1 (32 + 23) // P1.23
#define PIN_SERIAL2_RX (32 + 16) // P1.16
#define PIN_SERIAL2_TX (32 + 17) // P1.17
#define GPS_TX_PIN (32 + 19) // P1.19
#define GPS_RX_PIN (32 + 18) // P1.18
#define PIN_GPS_EN (32 + 26) // P1.26
#define BATTERY_PIN (32 + 29) // P1.29
#define LORA_CS (32 + 0) // P1.00
#define LORA_IRQ (32 + 6) // P1.06
#define LORA_BUSY (32 + 4) // P1.04
#define LORA_RESET (0 + 1) // P0.01
#define LORA_RXEN (64 + 0) // P2.00
#else
#define PIN_LED1 (0 + 3) // P0.03
#define PIN_BUTTON1 (0 + 6) // P0.06
#define PIN_SERIAL2_RX (32 + 5) // P1.05
#define PIN_SERIAL2_TX (32 + 4) // P1.04
#define GPS_TX_PIN (32 + 7) // P1.07
#define GPS_RX_PIN (32 + 8) // P1.08
#define PIN_GPS_EN (32 + 9) // P1.09
#define BATTERY_PIN (32 + 0) // P1.00
#define LORA_CS (32 + 30) // P1.30
#define LORA_IRQ (32 + 29) // P1.29
#define LORA_BUSY (32 + 31) // P1.31
#define LORA_RESET (64 + 3) // P2.03
#define LORA_RXEN (32 + 2) // P1.02
#endif

// User LED (active high)
#define LED_BUILTIN PIN_LED1
#define LED_STATE_ON 1

// Pin 100, button to GND
#define BUTTON_NEED_PULLUP

// Serial (console and phone API) is USB CDC, so the UARTs are free: Serial1 is the GPS, as in nrf52_promicro_diy_tcxo
#define PIN_SERIAL1_RX GPS_RX_PIN
#define PIN_SERIAL1_TX GPS_TX_PIN
#define SERIAL1_UARTE NRF_UARTE20
#define SERIAL1_IRQN SERIAL20_IRQn
#define SERIAL1_IRQ_HANDLER SERIAL20_IRQHandler

// Serial2 (serial module): pins 006 / 008
#define SERIAL2_UARTE NRF_UARTE21
#define SERIAL2_IRQN SERIAL21_IRQn
#define SERIAL2_IRQ_HANDLER SERIAL21_IRQHandler

// Wire (TWIM30, the instance that reaches P0)
#define WIRE_INTERFACES_COUNT 1
#define PIN_WIRE_SDA (0 + 8) // P0.08
#define PIN_WIRE_SCL (0 + 7) // P0.07
#define WIRE_TWIM NRF_TWIM30
#define WIRE_TWIS NRF_TWIS30
#define WIRE_IRQN SERIAL30_IRQn
#define WIRE_IRQ_HANDLER SERIAL30_IRQHandler

// SPI (SPIM00, dedicated P2 pins)
#define SPI_INTERFACES_COUNT 1
#define SPI_SPIM NRF_SPIM00
#define PIN_SPI_MISO (64 + 4) // P2.04
#define PIN_SPI_MOSI (64 + 2) // P2.02
#define PIN_SPI_SCK (64 + 1)  // P2.01
static const uint8_t SS = LORA_CS;
static const uint8_t MOSI = PIN_SPI_MOSI;
static const uint8_t MISO = PIN_SPI_MISO;
static const uint8_t SCK = PIN_SPI_SCK;

#ifdef __cplusplus
}
#endif

#define GPS_UBLOX

// Battery: on-board 1:2 divider. Pin 031 is left for carrier boards that bring their own.
// The ADC range is the platform default, 0..3.6 V
#define BATTERY_SENSE_RESOLUTION_BITS 12
#define ADC_MULTIPLIER 2.0

// Radio: the driver is picked at boot, as in nrf52_promicro_diy_tcxo
#define USE_LLCC68
#define USE_SX1262
#define USE_SX1268
#define USE_RF95
#define USE_LR1121
#define USE_LR2021

#define LORA_SCK PIN_SPI_SCK
#define LORA_MISO PIN_SPI_MISO
#define LORA_MOSI PIN_SPI_MOSI

// RFM95/SX127x
#define LORA_DIO0 LORA_BUSY
#define LORA_DIO1 LORA_IRQ
#define RF95_RXEN LORA_RXEN
#define RF95_TXEN RADIOLIB_NC

// SX126x. E22 modules need DIO2 wired to TXEN
#define SX126X_CS LORA_CS
#define SX126X_DIO1 LORA_IRQ
#define SX126X_BUSY LORA_BUSY
#define SX126X_RESET LORA_RESET
#define SX126X_RXEN LORA_RXEN
#define SX126X_TXEN RADIOLIB_NC
#define SX126X_DIO2_AS_RF_SWITCH
#define SX126X_DIO3_TCXO_VOLTAGE 1.8
#define TCXO_OPTIONAL // try both TCXO and XTAL modules

// LR1121, RF switch table in rfswitch.h
#define LR1121_IRQ_PIN LORA_IRQ
#define LR1121_NRESET_PIN LORA_RESET
#define LR1121_BUSY_PIN LORA_BUSY
#define LR1121_SPI_NSS_PIN LORA_CS
#define LR1121_SPI_SCK_PIN LORA_SCK
#define LR1121_SPI_MOSI_PIN LORA_MOSI
#define LR1121_SPI_MISO_PIN LORA_MISO
#define LR11X0_DIO3_TCXO_VOLTAGE 1.8
#define LR11X0_DIO_AS_RF_SWITCH

// LR2021, PA table in pa_table.h
#define LR2021_IRQ_PIN LORA_IRQ
#define LR2021_NRESET_PIN LORA_RESET
#define LR2021_BUSY_PIN LORA_BUSY
#define LR2021_SPI_NSS_PIN LORA_CS
#define LR2021_DIO3_TCXO_VOLTAGE 1.8
#define LR2021_DIO_AS_RF_SWITCH
#define LR2021_IRQ_DIO_NUM 9
#define LR2021_CUSTOM_PA_TABLE
