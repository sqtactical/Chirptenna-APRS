// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth en el ESP32 original (no S3/C3): Bluedroid, que hace a la vez Bluetooth LE (los
// mismos servicios que en nRF52 y S3: la web y BLE-KISS) y Bluetooth clásico con el perfil
// SPP, el puerto serie por Bluetooth que usan el APRSdroid oficial y casi cualquier app de APRS
// de Android. Por SPP solo va KISS. NimBLE no sirve aquí: solo hace LE.
#include "platform.h"
#if defined(CHIRP_ESP32) && defined(CHIRP_BT_CLASSIC)
#include "ble_link.h"
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BluetoothSerial.h>

namespace Ble {

static const char* NUS_SVC = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
static const char* NUS_RX = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";  // web -> equipo
static const char* NUS_TX = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";  // equipo -> web
static const char* KISS_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb";
static const char* KISS_TX = "00000002-ba2a-46c9-ae49-01b0961f68bb";  // app -> TNC
static const char* KISS_RX = "00000003-ba2a-46c9-ae49-01b0961f68bb";  // TNC -> app

static BLEServer* server = nullptr;
static BLECharacteristic *nusTx = nullptr, *kissRx = nullptr;
static BluetoothSerial spp;
static bool kissOn = false, sppOn = false;
static volatile uint16_t connId = 0;

// Lo que escriben la web o la app llega en la tarea de Bluedroid: se guarda en un anillo y se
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

class WriteTo : public BLECharacteristicCallbacks {
 public:
  explicit WriteTo(Ring& r) : ring(r) {}
  void onWrite(BLECharacteristic* c) override {
    std::string v = c->getValue();
    ring.put((const uint8_t*)v.data(), v.size());
  }

 private:
  Ring& ring;
};

class ServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer*, esp_ble_gatts_cb_param_t* p) override { connId = p->connect.conn_id; }
  void onDisconnect(BLEServer*) override { BLEDevice::startAdvertising(); }
};

static bool subscribed(BLECharacteristic* c) {
  if (!c) return false;
  auto* d = (BLE2902*)c->getDescriptorByUUID(BLEUUID((uint16_t)0x2902));
  return d && d->getNotifications();
}

void begin(const char* name, bool kiss) {
  kissOn = kiss;
  BLEDevice::init(name);
  BLEDevice::setPower(ESP_PWR_LVL_P9);
  BLEDevice::setMTU(247);
  server = BLEDevice::createServer();
  server->setCallbacks(new ServerCb());

  BLEService* nus = server->createService(NUS_SVC);
  nusTx = nus->createCharacteristic(NUS_TX, BLECharacteristic::PROPERTY_NOTIFY);
  nusTx->addDescriptor(new BLE2902());
  BLECharacteristic* rx =
      nus->createCharacteristic(NUS_RX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rx->setCallbacks(new WriteTo(uartIn));
  nus->start();

  if (kiss) {
    BLEService* ks = server->createService(KISS_SVC);
    BLECharacteristic* kt =
        ks->createCharacteristic(KISS_TX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    kt->setCallbacks(new WriteTo(kissIn));
    kissRx = ks->createCharacteristic(KISS_RX, BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
    kissRx->addDescriptor(new BLE2902());
    ks->start();
  }

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  // Como en nRF52: en el anuncio, el UUID de KISS (el que buscan las apps); el nombre va en
  // la respuesta al escaneo y la web pide el NUS como servicio opcional.
  adv->addServiceUUID(kiss ? KISS_SVC : NUS_SVC);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();

  // Bluetooth clásico (SPP) con el mismo nombre, solo para KISS. Se empareja sin PIN.
  if (kiss) sppOn = spp.begin(name);
}

static bool bleConnected() { return server && server->getConnectedCount() > 0; }
static bool sppConnected() { return sppOn && spp.hasClient(); }

bool connected() { return bleConnected() || sppConnected(); }

// Trozos del tamaño del MTU negociado (menos la cabecera de 3 bytes)
static void notifyChunks(BLECharacteristic* c, const uint8_t* data, size_t len) {
  size_t chunk = 20;
  uint16_t mtu = server->getPeerMTU(connId);
  if (mtu > 23) chunk = mtu - 3;
  for (size_t i = 0; i < len; i += chunk) {
    c->setValue((uint8_t*)data + i, min(chunk, len - i));
    c->notify();
  }
}

bool uartReady() { return bleConnected() && subscribed(nusTx); }
void uartWrite(const uint8_t* data, size_t len) { notifyChunks(nusTx, data, len); }
int uartRead() { return uartIn.get(); }

// KISS: por BLE-KISS y por SPP a la vez; lo que llegue por cualquiera de los dos
bool kissReady() { return kissOn && ((bleConnected() && subscribed(kissRx)) || sppConnected()); }
void kissWrite(const uint8_t* data, size_t len) {
  if (bleConnected() && subscribed(kissRx)) notifyChunks(kissRx, data, len);
  if (sppConnected()) spp.write(data, len);
}
int kissRead() {
  int b = kissIn.get();
  if (b >= 0) return b;
  return sppConnected() ? spp.read() : -1;
}

}  // namespace Ble
#endif
