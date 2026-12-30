// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth LE en ESP32 (NimBLE-Arduino), con los mismos servicios que en nRF52
#include "platform.h"
#if defined(CHIRP_ESP32)
#include "ble_flow.h"
#include "ble_link.h"
#include <NimBLEDevice.h>

namespace Ble {

static const char* NUS_SVC = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
static const char* NUS_RX = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";  // web -> equipo
static const char* NUS_TX = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";  // equipo -> web
static const char* KISS_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb";
static const char* KISS_TX = "00000002-ba2a-46c9-ae49-01b0961f68bb";  // app -> TNC
static const char* KISS_RX = "00000003-ba2a-46c9-ae49-01b0961f68bb";  // TNC -> app

static NimBLEServer* server = nullptr;
static NimBLECharacteristic *nusTx = nullptr, *kissRx = nullptr;
static bool kissOn = false;

// Lo que escriben la web o la app llega en la tarea de NimBLE y se lee en el bucle principal
static BleFlow::Ring<4608> uartIn;
static BleFlow::Ring<1024> kissIn;
static BleFlow::Sender uartTx('\n'), kissTxq(0xC0);

template <class R>
class WriteTo : public NimBLECharacteristicCallbacks {
 public:
  explicit WriteTo(R& r) : ring(r) {}
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    ring.put((const uint8_t*)v.data(), v.size());
  }

 private:
  R& ring;
};

// La conexión se sigue aquí: las listas de NimBLEServer las toca otra tarea mientras se leen
static volatile bool up = false;
static volatile uint16_t conn = 0;
static volatile uint32_t session = 0;

static bool screenCode = false;
static volatile bool isOpen = false;
static volatile uint32_t pinNow = 0, code = 0, connectedAt = 0;
static volatile bool evCode = false, evDone = false, evFail = false;

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, ble_gap_conn_desc* d) override {
    connectedAt = millis() | 1;
    conn = d->conn_handle;
    session = session + 1;
    up = true;
    NimBLEDevice::startSecurity(d->conn_handle);  // el móvil pregunta el PIN nada más conectar
  }
  void onDisconnect(NimBLEServer*, ble_gap_conn_desc* d) override {
    if (d->conn_handle == conn) up = false;
    NimBLEDevice::startAdvertising();
  }
  // El código que se enseña: el PIN o, con código en pantalla, otro al azar cada vez
  uint32_t onPassKeyRequest() override {
    code = screenCode ? esp_random() % 1000000 : pinNow;
    evCode = true;
    return code;
  }
  void onAuthenticationComplete(ble_gap_conn_desc* d) override {
    if (d->sec_state.encrypted && d->sec_state.authenticated) {
      evDone = true;
    } else {
      evFail = true;
      server->disconnect(d->conn_handle);
    }
  }
};

void window(bool open, uint32_t pin) {
  isOpen = open;
  pinNow = pin % 1000000;
}

void begin(const char* name, bool kiss, bool onScreen) {
  screenCode = onScreen;
  window(false, esp_random());
  kissOn = kiss;
  NimBLEDevice::init(name);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setSecurityAuth(true, true, true);  // recordar, con código, conexión segura (LESC)
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  const uint32_t WR = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN;
  const uint32_t SEC = NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN;
  server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCb());

  NimBLEService* nus = server->createService(NUS_SVC);
  nusTx = nus->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY | SEC);
  NimBLECharacteristic* rx = nus->createCharacteristic(NUS_RX, WR);
  rx->setCallbacks(new WriteTo<decltype(uartIn)>(uartIn));
  nus->start();

  if (kiss) {
    NimBLEService* ks = server->createService(KISS_SVC);
    NimBLECharacteristic* kt = ks->createCharacteristic(KISS_TX, WR);
    kt->setCallbacks(new WriteTo<decltype(kissIn)>(kissIn));
    kissRx = ks->createCharacteristic(KISS_RX, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ | SEC);
    ks->start();
  }

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  // Como en nRF52: en el anuncio, el UUID de KISS (el que buscan las apps); el nombre va
  // en la respuesta al escaneo y la web pide el NUS como servicio opcional.
  adv->addServiceUUID(kiss ? KISS_SVC : NUS_SVC);
  adv->setScanResponse(true);
  adv->start();
}

bool connected() {
  ble_gap_conn_desc d;
  return up && ble_gap_conn_find(conn, &d) == 0 && d.sec_state.encrypted && d.sec_state.authenticated;
}
void poll() {
  static uint32_t advTry = 0;
  if (up) {
    advTry = millis();
    if (!connected() && millis() - connectedAt > 60000) {
      connectedAt = millis();
      server->disconnect(conn);
    }
  } else if (millis() - advTry > 5000) {
    advTry = millis();
    // Si no ha vuelto a anunciarse, nadie lo encontraría
    if (!NimBLEDevice::getAdvertising()->isAdvertising()) NimBLEDevice::startAdvertising();
  }
}
void forget() {
  if (up) server->disconnect(conn);
  NimBLEDevice::deleteAllBonds();
}
PairEvent pairEvent(uint32_t& c) {
  if (evFail) { evFail = false; return PairEvent::Failed; }
  if (evDone) { evDone = false; return PairEvent::Done; }
  if (evCode) { evCode = false; c = code; return PairEvent::Code; }
  return PairEvent::None;
}

// NimBLE se queda sin memoria para avisos con unos pocos esperando y los tira. Se le dejan libres
// algunos huecos, que también necesita para lo que llega y para emparejar.
static void notifyAll(BleFlow::Sender& tx, uint32_t& seen, NimBLECharacteristic* c, const uint8_t* data, size_t len) {
  using BleFlow::Put;
  const uint32_t s = session;
  if (seen != s) {
    seen = s;
    tx.reset();
  }
  const uint16_t h = c->getHandle(), mtu = ble_att_mtu(conn);
  tx.send(data, len, mtu > 23 ? min(mtu - 3, 244) : 20,
          [&](const uint8_t* p, size_t n) {
            if (!up || session != s) return Put::Gone;
            if (os_msys_num_free() <= 5) return Put::Busy;
            os_mbuf* om = ble_hs_mbuf_from_flat(p, n);
            if (!om) return Put::Busy;
            int rc = ble_gattc_notify_custom(conn, h, om);  // om ya no es nuestro, vaya bien o mal
            return rc == 0 ? Put::Ok : rc == BLE_HS_ENOTCONN ? Put::Gone : Put::Busy;
          },
          [] { return (uint32_t)millis(); }, [] { delay(2); });
}

bool uartReady() { return connected() && nusTx->getSubscribedCount() > 0; }
void uartWrite(const uint8_t* data, size_t len) {
  static uint32_t seen = 0;
  notifyAll(uartTx, seen, nusTx, data, len);
}
int uartRead() { return uartIn.get(); }

bool kissReady() { return kissOn && connected() && kissRx->getSubscribedCount() > 0; }
void kissWrite(const uint8_t* data, size_t len) {
  static uint32_t seen = 0;
  notifyAll(kissTxq, seen, kissRx, data, len);
}
int kissRead() { return kissIn.get(); }

}  // namespace Ble
#endif
