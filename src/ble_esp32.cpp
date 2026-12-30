// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth LE en ESP32 (NimBLE-Arduino), con los mismos servicios que en nRF52
#include "platform.h"
#if defined(CHIRP_ESP32)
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

// Lo que escriben la web o la app llega en la tarea de NimBLE: se guarda en un anillo y se
// lee en el bucle principal
struct Ring {
  uint8_t buf[1024];
  volatile uint16_t head = 0, tail = 0;
  void put(const uint8_t* d, size_t n) {
    for (size_t i = 0; i < n; ++i) {
      uint16_t next = (head + 1) % sizeof(buf);
      if (next == tail) return;  // lleno: se pierde el resto
      buf[head] = d[i];
      head = next;
    }
  }
  int get() {
    if (tail == head) return -1;
    uint8_t b = buf[tail];
    tail = (tail + 1) % sizeof(buf);
    return b;
  }
};
static Ring uartIn, kissIn;

class WriteTo : public NimBLECharacteristicCallbacks {
 public:
  explicit WriteTo(Ring& r) : ring(r) {}
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    ring.put((const uint8_t*)v.data(), v.size());
  }

 private:
  Ring& ring;
};

static bool screenCode = false;
static volatile bool isOpen = false;
static volatile uint32_t pinNow = 0, code = 0, connectedAt = 0;
static volatile bool evCode = false, evDone = false, evFail = false;

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, ble_gap_conn_desc* d) override {
    connectedAt = millis() | 1;
    NimBLEDevice::startSecurity(d->conn_handle);  // el móvil pregunta el PIN nada más conectar
  }
  void onDisconnect(NimBLEServer*) override { NimBLEDevice::startAdvertising(); }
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
  rx->setCallbacks(new WriteTo(uartIn));
  nus->start();

  if (kiss) {
    NimBLEService* ks = server->createService(KISS_SVC);
    NimBLECharacteristic* kt = ks->createCharacteristic(KISS_TX, WR);
    kt->setCallbacks(new WriteTo(kissIn));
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

static bool linked() { return server && server->getConnectedCount() > 0; }
bool connected() {
  if (!linked()) return false;
  NimBLEConnInfo i = server->getPeerInfo(0);
  return i.isEncrypted() && i.isAuthenticated();
}
void poll() {
  if (linked() && !connected() && millis() - connectedAt > 60000) {
    connectedAt = millis();
    server->disconnect(server->getPeerInfo(0).getConnHandle());
  }
}
void forget() {
  if (linked()) server->disconnect(server->getPeerInfo(0).getConnHandle());
  NimBLEDevice::deleteAllBonds();
}
PairEvent pairEvent(uint32_t& c) {
  if (evFail) { evFail = false; return PairEvent::Failed; }
  if (evDone) { evDone = false; return PairEvent::Done; }
  if (evCode) { evCode = false; c = code; return PairEvent::Code; }
  return PairEvent::None;
}

// Trozos del tamaño del MTU negociado (menos la cabecera de 3 bytes)
static void notifyChunks(NimBLECharacteristic* c, const uint8_t* data, size_t len) {
  size_t chunk = 20;
  if (server->getConnectedCount()) {
    uint16_t mtu = server->getPeerMTU(server->getPeerInfo(0).getConnHandle());
    if (mtu > 23) chunk = mtu - 3;
  }
  for (size_t i = 0; i < len; i += chunk) {
    c->setValue(data + i, min(chunk, len - i));
    c->notify();
  }
}

bool uartReady() { return connected() && nusTx->getSubscribedCount() > 0; }
void uartWrite(const uint8_t* data, size_t len) { notifyChunks(nusTx, data, len); }
int uartRead() { return uartIn.get(); }

bool kissReady() { return kissOn && connected() && kissRx->getSubscribedCount() > 0; }
void kissWrite(const uint8_t* data, size_t len) { notifyChunks(kissRx, data, len); }
int kissRead() { return kissIn.get(); }

}  // namespace Ble
#endif
