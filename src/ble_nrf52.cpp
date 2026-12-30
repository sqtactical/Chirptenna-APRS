// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth LE en nRF52840 (Adafruit Bluefruit)
#include "platform.h"
#if defined(CHIRP_NRF52)
#include "ble_flow.h"
#include "ble_link.h"
#include <bluefruit.h>

namespace Ble {

static const uint8_t NUS_SERVICE[16] = {0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                                        0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e};
static const uint8_t NUS_RX[16] = {0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,  // web -> equipo
                                   0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e};
static const uint8_t NUS_TX[16] = {0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,  // equipo -> web
                                   0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e};
// UUID en orden de bytes de BLE (al revés)
static const uint8_t KTS_SERVICE[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,
                                        0xc9, 0x46, 0x2a, 0xba, 0x01, 0x00, 0x00, 0x00};
static const uint8_t KTS_TX[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,  // app -> TNC
                                   0xc9, 0x46, 0x2a, 0xba, 0x02, 0x00, 0x00, 0x00};
static const uint8_t KTS_RX[16] = {0xbb, 0x68, 0x1f, 0x96, 0xb0, 0x01, 0x49, 0xae,  // TNC -> app
                                   0xc9, 0x46, 0x2a, 0xba, 0x03, 0x00, 0x00, 0x00};
// El UART va aquí y no con BLEUart, que deja sus características abiertas a cualquiera
static BLEService nusSvc(NUS_SERVICE), kissSvc(KTS_SERVICE);
static BLECharacteristic nusRx(NUS_RX), nusTx(NUS_TX), kissTx(KTS_TX), kissRx(KTS_RX);
static bool started = false, kissOn = false;
// Lo que escribe la app llega en la tarea BLE y se lee en el bucle
static BleFlow::Ring<4608> uartIn;
static BleFlow::Ring<2048> kissIn;
static BleFlow::Sender uartTx('\n'), kissTxq(0xC0);
static volatile uint32_t session = 0;

static char pinText[7] = "000000";
static bool screenCode = false;
static volatile uint32_t code = 0, connectedAt = 0;
static volatile bool evCode = false, evDone = false, evFail = false;

static void onKissWrite(uint16_t, BLECharacteristic*, uint8_t* data, uint16_t len) { kissIn.put(data, len); }
static void onUartWrite(uint16_t, BLECharacteristic*, uint8_t* data, uint16_t len) { uartIn.put(data, len); }

static void onConnect(uint16_t h) {
  connectedAt = millis() | 1;
  session = session + 1;
  // Se pide ya: si no, unos móviles preguntan el PIN al primer intento y otros solo fallan
  BLEConnection* c = Bluefruit.Connection(h);
  if (c) c->requestPairing();
}

static bool onPasskey(uint16_t, uint8_t const key[6], bool) {
  uint32_t v = 0;
  for (int i = 0; i < 6; ++i) v = v * 10 + (key[i] - '0');
  code = v;
  evCode = true;
  return true;
}

static void onPaired(uint16_t h, uint8_t status) {
  if (status == BLE_GAP_SEC_STATUS_SUCCESS) {
    evDone = true;
  } else {
    evFail = true;
    Bluefruit.disconnect(h);
  }
}

void window(bool, uint32_t pin) {
  if (screenCode) return;  // aquí el código lo pone el chip, al azar y uno por emparejamiento
  snprintf(pinText, sizeof(pinText), "%06lu", (unsigned long)(pin % 1000000));
  Bluefruit.Security.setPIN(pinText);
}

void begin(const char* name, bool kiss, bool onScreen) {
  screenCode = onScreen;
  kissOn = kiss;
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);
  Bluefruit.begin();
  Bluefruit.setTxPower(4);
  Bluefruit.setName(name);
  Bluefruit.Security.setIOCaps(true, false, false);  // enseña un código, no lee ninguno
  Bluefruit.Security.setPairPasskeyCallback(onPasskey);
  Bluefruit.Security.setPairCompleteCallback(onPaired);
  Bluefruit.Security.setMITM(true);
  window(false, random(1000000));  // hasta el primer window()
  Bluefruit.Periph.setConnectCallback(onConnect);
  // De serie propone cortar a los 2 s sin oírse: basta con alejarse o taparlo un momento
  Bluefruit.Periph.setConnSupervisionTimeoutMS(6000);
  nusSvc.begin();
  nusTx.setProperties(CHR_PROPS_NOTIFY);
  nusTx.setPermission(SECMODE_ENC_WITH_MITM, SECMODE_NO_ACCESS);  // vale también para suscribirse
  nusTx.setMaxLen(244);
  nusTx.begin();
  nusRx.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
  nusRx.setPermission(SECMODE_NO_ACCESS, SECMODE_ENC_WITH_MITM);
  nusRx.setMaxLen(244);
  nusRx.setWriteCallback(onUartWrite);
  nusRx.begin();
  if (kiss) {
    kissSvc.begin();
    kissTx.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
    kissTx.setPermission(SECMODE_NO_ACCESS, SECMODE_ENC_WITH_MITM);
    kissTx.setMaxLen(244);
    kissTx.setWriteCallback(onKissWrite);
    kissTx.begin();
    kissRx.setProperties(CHR_PROPS_NOTIFY | CHR_PROPS_READ);
    kissRx.setPermission(SECMODE_ENC_WITH_MITM, SECMODE_NO_ACCESS);
    kissRx.setMaxLen(244);
    kissRx.begin();
  }
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  // Solo cabe un UUID de 128 bits en el anuncio: el de KISS, que es por el que buscan las
  // apps. La web encuentra el equipo por el nombre y pide el NUS como servicio opcional.
  if (kiss) Bluefruit.Advertising.addService(kissSvc);
  else Bluefruit.Advertising.addService(nusSvc);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(160, 800);  // 100 ms .. 500 ms
  Bluefruit.Advertising.setFastTimeout(30);
  Bluefruit.Advertising.start(0);
  started = true;
}

void stop() {
  if (!started) return;
  started = false;
  Bluefruit.Advertising.restartOnDisconnect(false);
  Bluefruit.Advertising.stop();
  for (uint16_t h = 0; h < BLE_MAX_CONNECTION; ++h)
    if (Bluefruit.connected(h)) Bluefruit.disconnect(h);
  delay(200);
}

static BLEConnection* link() {
  return started && Bluefruit.connected() ? Bluefruit.Connection(Bluefruit.connHandle()) : nullptr;
}
bool connected() {
  BLEConnection* c = link();
  return c && c->secured();
}
void poll() {
  BLEConnection* c = link();
  if (c && !c->secured() && millis() - connectedAt > 60000) c->disconnect();
  static uint32_t advTry = 0;
  if (c || !started || Bluefruit.Advertising.isRunning()) {
    advTry = millis();
  } else if (millis() - advTry > 5000) {  // no ha vuelto a anunciarse: nadie lo encontraría
    advTry = millis();
    Bluefruit.Advertising.start(0);
  }
}
void forget() {
  BLEConnection* c = link();
  if (c) c->disconnect();
  Bluefruit.Periph.clearBonds();
}
PairEvent pairEvent(uint32_t& c) {
  if (evFail) { evFail = false; return PairEvent::Failed; }
  if (evDone) { evDone = false; return PairEvent::Done; }
  if (evCode) { evCode = false; c = code; return PairEvent::Code; }
  return PairEvent::None;
}

// Un aviso por trozo (notify() recorta a maxLen y, si no hay hueco en 100 ms, deja el resto sin mandar)
static void notifyAll(BleFlow::Sender& tx, uint32_t& seen, BLECharacteristic& ch, const uint8_t* data, size_t len) {
  using BleFlow::Put;
  const uint32_t s = session;
  if (seen != s) {
    seen = s;
    tx.reset();
  }
  BLEConnection* c = link();
  if (!c) return;
  const uint16_t mtu = c->getMtu();
  tx.send(data, len, mtu > 23 ? min(mtu - 3, 244) : 20,
          [&](const uint8_t* p, size_t n) {
            if (!connected() || session != s) return Put::Gone;
            return ch.notify(p, n) ? Put::Ok : Put::Busy;
          },
          [] { return (uint32_t)millis(); }, [] { delay(2); });
}
bool uartReady() { return connected() && nusTx.notifyEnabled(); }
void uartWrite(const uint8_t* data, size_t len) {
  static uint32_t seen = 0;
  notifyAll(uartTx, seen, nusTx, data, len);
}
int uartRead() { return uartIn.get(); }

bool kissReady() { return kissOn && connected() && kissRx.notifyEnabled(); }
void kissWrite(const uint8_t* data, size_t len) {
  static uint32_t seen = 0;
  notifyAll(kissTxq, seen, kissRx, data, len);
}
int kissRead() { return kissIn.get(); }

}  // namespace Ble
#endif
