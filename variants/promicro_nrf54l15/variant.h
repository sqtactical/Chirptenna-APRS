#pragma once

/*
 * PM-nRF54L15: Pro Micro nRF52840 drop-in with an Ebyte E73 (nRF54L15) module.
 * https://github.com/sqtactical/PM-nRF54L15
 *
 * The header follows the nrf52_promicro_diy_tcxo pinout, so the same carrier boards and radio
 * modules fit. Two boards exist, with a different USB chip and a few different internal pins:
 * PM_NRF54L15_CH32V203 and PM_NRF54L15_STM32C071.
 * PM_NRF54L15_E80 (rev G) adds to the first one an Ebyte E80 LR2021 module soldered underneath, on the same pins.
 *
 * Arduino pin = physical GPIO: P0.n = n, P1.n = 32 + n, P2.n = 64 + n.
 *
 * | Pro Micro | Function   | nRF54L15 | | Pro Micro | Function | nRF54L15 (CH32 / STM32) |
 * | --------- | ---------- | -------- | | --------- | -------- | ----------------------- |
 * | 006       | Serial2 RX | P1.05    | | 031       | VBAT ADC | P1.13 / P1.14           |
 * | 008       | Serial2 TX | P1.06    | | 029       | BUSY     | P1.12 / P1.13           |
 * | 017       | RXEN       | P2.03    | | 002       | MISO     | P2.04                   |
 * | 020       | GPS_TX     | P1.07    | | 115       | MOSI     | P2.02                   |
 * | 022       | GPS_RX     | P1.08    | | 113       | CS       | P1.10                   |
 * | 024       | GPS_EN     | P2.08    | | 111       | SCK      | P2.01                   |
 * | 100       | BUTTON     | P0.01    | | 010       | DIO1/IRQ | P1.09                   |
 * | 011       | SCL        | P0.04    | | 009       | RESET    | P2.07                   |
 * | 104       | SDA        | P0.03    | |           |          |                         |
 * | 106       | Free pin   | P0.00    | |           |          |                         |
 */

#if defined(PM_NRF54L15_CH32V203) == defined(PM_NRF54L15_STM32C071)
#error "Define exactly one of PM_NRF54L15_CH32V203 or PM_NRF54L15_STM32C071"
#endif

#define VARIANT_MCK (128000000ul)
#define USE_LFRC // XL1/XL2 are not on the module pads and the board has no 32 kHz crystal

#include "WVariant.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PINS_COUNT (96)
#define NUM_DIGITAL_PINS (96)
#define NUM_ANALOG_INPUTS (8)
#define NUM_ANALOG_OUTPUTS (0)
#define ADC_RESOLUTION 14

// User LED P2.00 (active high)
#define PIN_LED1 (64 + 0)
#define LED_BUILTIN PIN_LED1
#define LED_STATE_ON 1

// Pin 100, button to GND. The core only has GPIO interrupts on P1, so ButtonThread polls this one
#define PIN_BUTTON1 (0 + 1) // P0.01
#define BUTTON_NEED_PULLUP

// Serial1 (console and phone API): USB chip on UARTE20
#ifdef PM_NRF54L15_CH32V203
#define PIN_SERIAL1_TX (32 + 4)  // P1.04
#define PIN_SERIAL1_RX (32 + 14) // P1.14
#else
#define PIN_SERIAL1_TX (32 + 12) // P1.12
#define PIN_SERIAL1_RX (32 + 11) // P1.11
#endif
#define SERIAL1_UARTE NRF_UARTE20
#define SERIAL1_IRQN SERIAL20_IRQn
#define SERIAL1_IRQ_HANDLER SERIAL20_IRQHandler

// Serial2 (serial module): pins 006 / 008 on UARTE21
#define PIN_SERIAL2_RX (32 + 5) // P1.05
#define PIN_SERIAL2_TX (32 + 6) // P1.06
#define SERIAL2_UARTE NRF_UARTE21
#define SERIAL2_IRQN SERIAL21_IRQn
#define SERIAL2_IRQ_HANDLER SERIAL21_IRQHandler

// Wire (TWIM30, the instance that reaches P0)
#define WIRE_INTERFACES_COUNT 1
#define PIN_WIRE_SDA (0 + 3) // P0.03
#define PIN_WIRE_SCL (0 + 4) // P0.04
#define WIRE_TWIM NRF_TWIM30
#define WIRE_TWIS NRF_TWIS30
#define WIRE_IRQN SERIAL30_IRQn
#define WIRE_IRQ_HANDLER SERIAL30_IRQHandler

// SPI (SPIM00, dedicated P2 pins)
#define SPI_INTERFACES_COUNT 1
#define PIN_SPI_MISO (64 + 4) // P2.04
#define PIN_SPI_MOSI (64 + 2) // P2.02
#define PIN_SPI_SCK (64 + 1)  // P2.01
static const uint8_t SS = (32 + 10);
static const uint8_t MOSI = PIN_SPI_MOSI;
static const uint8_t MISO = PIN_SPI_MISO;
static const uint8_t SCK = PIN_SPI_SCK;

#ifdef __cplusplus
}
#endif

// GPS on its own UARTE22: Serial1 is the console here (no USB peripheral), see variant.cpp
#define GPS_TX_PIN (32 + 7) // P1.07 - data from the MCU
#define GPS_RX_PIN (32 + 8) // P1.08 - data from the GNSS
#define PIN_GPS_EN (64 + 8) // P2.08
#define GPS_UBLOX
#define GPS_SERIAL_PORT SerialGPS
#ifdef __cplusplus
class Uart;
extern Uart SerialGPS;
#endif

// Battery. The ADC range is the platform default, 0..3.6 V
#define BATTERY_SENSE_RESOLUTION_BITS 12
#ifdef PM_NRF54L15_CH32V203
#define BATTERY_PIN (32 + 13) // P1.13
#ifdef PM_NRF54L15_E80
#define ADC_MULTIPLIER 2.0 // on-board 1:2 divider
#else
#define ADC_MULTIPLIER 1.73 // pin 031, divider on the carrier board: as nrf52_promicro_diy_tcxo
#endif
#else
#define BATTERY_PIN (32 + 4) // P1.04, on-board 1:2 divider
#define ADC_MULTIPLIER 2.0
#endif

// Radio: the driver is picked at boot, as in nrf52_promicro_diy_tcxo. Rev G only has the LR2021
#define USE_LR2021
#ifndef PM_NRF54L15_E80
#define USE_LLCC68
#define USE_SX1262
#define USE_SX1268
#define USE_RF95
#define USE_LR1121
#endif

#define LORA_SCK PIN_SPI_SCK
#define LORA_MISO PIN_SPI_MISO
#define LORA_MOSI PIN_SPI_MOSI
#define LORA_CS (32 + 10)   // P1.10
#define LORA_IRQ (32 + 9)   // P1.09
#define LORA_RESET (64 + 7) // P2.07
#ifndef PM_NRF54L15_E80
#define LORA_RXEN (64 + 3) // P2.03
#endif
#ifdef PM_NRF54L15_CH32V203
#define LORA_BUSY (32 + 12) // P1.12
#else
#define LORA_BUSY (32 + 13) // P1.13
#endif

#ifndef PM_NRF54L15_E80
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
#endif // PM_NRF54L15_E80

// LR2021, PA table in pa_table.h
#define LR2021_IRQ_PIN LORA_IRQ
#define LR2021_NRESET_PIN LORA_RESET
#define LR2021_BUSY_PIN LORA_BUSY
#define LR2021_SPI_NSS_PIN LORA_CS
#ifdef PM_NRF54L15_E80
#define LR2021_DIO3_TCXO_VOLTAGE 2.2 // as Ebyte's demo
#else
#define LR2021_DIO3_TCXO_VOLTAGE 1.8
#endif
#define LR2021_DIO_AS_RF_SWITCH
#define LR2021_IRQ_DIO_NUM 9
#define LR2021_CUSTOM_PA_TABLE
