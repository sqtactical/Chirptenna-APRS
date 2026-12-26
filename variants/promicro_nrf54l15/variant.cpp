#include "variant.h"
#include "Arduino.h"
#include "nrf.h"
#include "nrf_gpio.h"

// Arduino pin = physical GPIO: P0.n = n, P1.n = 32 + n, P2.n = 64 + n
const uint32_t g_ADigitalPinMap[] = {
    0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
    24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
    48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71,
    72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95};

static_assert(sizeof(g_ADigitalPinMap) / sizeof(g_ADigitalPinMap[0]) == PINS_COUNT, "pin map size");

// Third UART, for the GPS. The core only instantiates Serial1 and Serial2
Uart SerialGPS(NRF_UARTE22, SERIAL22_IRQn, GPS_RX_PIN, GPS_TX_PIN);

extern "C" void SERIAL22_IRQHandler()
{
    SerialGPS.IrqHandler();
}

void initVariant()
{
    pinMode(PIN_LED1, OUTPUT);
    ledOff(PIN_LED1);
}

void variant_shutdown()
{
    // Wake up from System OFF with the user button
    nrf_gpio_cfg_sense_input(g_ADigitalPinMap[PIN_BUTTON1], NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);
}
