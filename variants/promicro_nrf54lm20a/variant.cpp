#include "variant.h"
#include "Arduino.h"
#include "nrf.h"
#include "nrf_gpio.h"

// Arduino pin = physical GPIO: P0.n = n, P1.n = 32 + n, P2.n = 64 + n, P3.n = 96 + n
const uint32_t g_ADigitalPinMap[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
    40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59,
    60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
    80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99,
    100, 101, 102, 103, 104, 105, 106, 107, 108};

static_assert(sizeof(g_ADigitalPinMap) / sizeof(g_ADigitalPinMap[0]) == PINS_COUNT, "pin map size");

// Two's complement 9-bit SLOPE field of the FICR crystal trims
static int32_t trimSlope(uint32_t trim)
{
    int32_t slope = trim & 0x1FF;
    return slope > 255 ? slope - 512 : slope;
}

// The core leaves the crystal load capacitors at their reset value. Neither board has external ones, so set the
// internal ones with the equations of the datasheet (OSCILLATORS). C_INT is per pin, about twice the crystal's CL:
// 15 pF for an 8 pF HFXO crystal and 17 pF for a 9 pF LFXO one, as Nordic does on the nRF54LM20-DK.
// A constructor, because the core starts the LFXO in init(), before initVariant().
__attribute__((constructor)) static void setCrystalLoad()
{
    const uint32_t hf = NRF_FICR->XOSC32MTRIM;
    if (hf != 0xFFFFFFFF) {
        // INTCAP = ((C - 5.5) * (SLOPE + 791) + OFFSET * 4) / 256, C = 15 pF
        const int32_t cap = (19 * (trimSlope(hf) + 791) / 2 + (int32_t)((hf >> 16) & 0x3FF) * 4) / 256;
        NRF_OSCILLATORS->XOSC32M.CONFIG.INTCAP = constrain(cap, 1, 63);
    }
#ifdef PM_NRF54LM20A_CHIP
    // The module maker does not state the load of its 32 kHz crystal, so rev E keeps the reset value here
    const uint32_t lf = NRF_FICR->XOSC32KTRIM;
    if (lf != 0xFFFFFFFF) {
        // INTCAP = round((2 * C - 12) * (SLOPE + 392) / 512 + OFFSET / 64), C = 17 pF
        const int32_t cap = (22 * (trimSlope(lf) + 392) + (int32_t)((lf >> 16) & 0x3FF) * 8 + 256) / 512;
        NRF_OSCILLATORS->XOSC32KI.INTCAP = constrain(cap, 1, 31);
    }
#endif
}

void initVariant()
{
#ifdef PM_NRF54LM20A_CHIP
    // RXEN is on P1.02, an NFC antenna pin out of reset
    NRF_NFCT->PADCONFIG = NFCT_PADCONFIG_ENABLE_Disabled << NFCT_PADCONFIG_ENABLE_Pos;
#endif

    pinMode(PIN_LED1, OUTPUT);
    ledOff(PIN_LED1);

    // As in the nRF54LM20-DK variant: the core routes these on the peripheral but may leave the pads unconfigured
    pinMode(PIN_SERIAL1_TX, OUTPUT);
    digitalWrite(PIN_SERIAL1_TX, HIGH);
    pinMode(PIN_SERIAL1_RX, INPUT);
    pinMode(PIN_SPI_MISO, INPUT);
}

void variant_shutdown()
{
    // Wake up from System OFF with the user button
    nrf_gpio_cfg_sense_input(g_ADigitalPinMap[PIN_BUTTON1], NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);
}
