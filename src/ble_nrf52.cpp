// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth LE en nRF52840 (Adafruit Bluefruit)
#include "platform.h"
#if defined(CHIRP_NRF52)
#include "ble_link.h"
#include <bluefruit.h>

namespace Ble {

static BLEUart bleuart;
// UUID en orden de bytes de BLE (al revés)
static const uint8_t KTS_SERVICE[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,
                                        0xc9, 0x46, 0x2a, 0xba, 0x01, 0x00, 0x00, 0x00};
static const uint8_t KTS_TX[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,  // app -> TNC
                                   0xc9, 0x46, 0x2a, 0xba, 0x02, 0x00, 0x00, 0x00};
static const uint8_t KTS_RX[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,  // TNC -> app
                                   0xc9, 0x46, 0x2a, 0xba, 0x03, 0x00, 0x00, 0x00};
static BLEService kissSvc(KTS_SERVICE);
static BLECharacteristic kissTx(KTS_TX), kissRx(KTS_RX);
static bool started = false, kissOn = false;
// Lo que escribe la app llega en la tarea BLE: se guarda aquí y se lee en el bucle
static uint8_t kissIn[1024];
static volatile uint16_t kissHead = 0, kissTail = 0;

static void onKissWrite(uint16_t, BLECharacteristic*, uint8_t* data, uint16_t len) {
  for (uint16_t i = 0; i < len; ++i) {
    uint16_t next = (kissHead + 1) % sizeof(kissIn);
    if (next == kissTail) break;  // lleno: se pierde el resto (la app reenviará)
    kissIn[kissHead] = data[i];
    kissHead = next;
  }
}

void begin(const char* name, bool kiss) {
  kissOn = kiss;
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);
  Bluefruit.begin();
  Bluefruit.setTxPower(4);
  Bluefruit.setName(name);
  bleuart.begin();
  if (kiss) {
    kissSvc.begin();
    kissTx.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
    kissTx.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
    kissTx.setMaxLen(244);
    kissTx.setWriteCallback(onKissWrite);
    kissTx.begin();
    kissRx.setProperties(CHR_PROPS_NOTIFY | CHR_PROPS_READ);
    kissRx.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
    kissRx.setMaxLen(244);
    kissRx.begin();
  }
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  // Solo cabe un UUID de 128 bits en el anuncio: el de KISS, que es por el que buscan las
  // apps. La web encuentra el equipo por el nombre y pide el NUS como servicio opcional.
  if (kiss) Bluefruit.Advertising.addService(kissSvc);
  else Bluefruit.Advertising.addService(bleuart);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(160, 800);  // 100 ms .. 500 ms
  Bluefruit.Advertising.setFastTimeout(30);
  Bluefruit.Advertising.start(0);
  started = true;
}

void stop() {
  if (!started) return;
  Bluefruit.Advertising.restartOnDisconnect(false);
  Bluefruit.Advertising.stop();
  for (uint16_t h = 0; h < BLE_MAX_CONNECTION; ++h)
    if (Bluefruit.connected(h)) Bluefruit.disconnect(h);
  delay(200);
}

bool connected() { return started && Bluefruit.connected(); }
bool uartReady() { return connected() && bleuart.notifyEnabled(); }
void uartWrite(const uint8_t* data, size_t len) { bleuart.write(data, len); }
int uartRead() { return started && bleuart.available() ? bleuart.read() : -1; }

bool kissReady() { return kissOn && connected() && kissRx.notifyEnabled(); }
void kissWrite(const uint8_t* data, size_t len) {
  // notify() recorta a maxLen (244) antes de trocear según el MTU: los trozos, aquí
  for (size_t i = 0; i < len; i += 244) kissRx.notify(data + i, min((size_t)244, len - i));
}
int kissRead() {
  if (kissTail == kissHead) return -1;
  uint8_t b = kissIn[kissTail];
  kissTail = (kissTail + 1) % sizeof(kissIn);
  return b;
}

}  // namespace Ble
#endif
