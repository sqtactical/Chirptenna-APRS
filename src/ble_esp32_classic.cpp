// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Bluetooth en el ESP32 original (no S3/C3): Bluedroid, que hace a la vez Bluetooth LE (los
// mismos servicios que en nRF52 y S3: la web y BLE-KISS) y Bluetooth clásico con el perfil
// SPP, el puerto serie por Bluetooth que usan el APRSdroid oficial y casi cualquier app de APRS
// de Android. Por SPP solo va KISS. NimBLE no sirve aquí: solo hace LE.
#include "platform.h"
#if defined(CHIRP_ESP32) && defined(CHIRP_BT_CLASSIC)
#include "ble_flow.h"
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
static bool screenCode = false;
static volatile bool isOpen = false;
static volatile uint32_t code = 0, connectedAt = 0;
static volatile bool evCode = false, evDone = false, evFail = false, authed = false;
static uint8_t peer[6];
static volatile uint16_t connId = 0;

// Lo que escriben la web o la app llega en la tarea de Bluedroid y se lee en el bucle principal
static BleFlow::Ring<4608> uartIn;
static BleFlow::Ring<1024> kissIn;
static BleFlow::Sender uartTx('\n'), kissTxq(0xC0);

template <class R>
class WriteTo : public BLECharacteristicCallbacks {
 public:
  explicit WriteTo(R& r) : ring(r) {}
  void onWrite(BLECharacteristic* c) override {
    std::string v = c->getValue();
    ring.put((const uint8_t*)v.data(), v.size());
  }

 private:
  R& ring;
};

// La conexión se sigue aquí, con los avisos de Bluedroid, y no con BLEServer: sus listas las toca
// otra tarea mientras el bucle las lee (con mala suerte, un reinicio al desconectarse el móvil).
static volatile bool up = false, advOn = false, inFlight = false;
static volatile uint16_t mtu = 23;
static volatile uint32_t session = 0, sentAt = 0;
static volatile esp_gatt_if_t gattsIf = ESP_GATT_IF_NONE;
static BLE2902 *nusCcc = nullptr, *kissCcc = nullptr;

static void onGatts(esp_gatts_cb_event_t ev, esp_gatt_if_t gif, esp_ble_gatts_cb_param_t* p) {
  switch (ev) {
    case ESP_GATTS_CONNECT_EVT:
      connId = p->connect.conn_id;
      gattsIf = gif;
      memcpy(peer, p->connect.remote_bda, 6);
      mtu = 23;
      authed = inFlight = advOn = false;
      // Bluedroid no lo borra al desconectar: se mandaba antes de que el móvil lo pidiera
      nusCcc->setNotifications(false);
      if (kissCcc) kissCcc->setNotifications(false);
      connectedAt = millis() | 1;
      session = session + 1;
      up = true;
      break;
    case ESP_GATTS_DISCONNECT_EVT:
      if (p->disconnect.conn_id != connId) break;
      up = authed = inFlight = false;
      BLEDevice::startAdvertising();
      break;
    case ESP_GATTS_MTU_EVT:
      if (p->mtu.conn_id == connId) mtu = p->mtu.mtu;
      break;
    case ESP_GATTS_WRITE_EVT:
      // Todo lo que se puede escribir exige cifrado con código: si ha llegado, está emparejado
      authed = true;
      break;
    case ESP_GATTS_CONF_EVT:
      inFlight = false;  // el aviso ya está en la cola de salida
      break;
    default: break;
  }
}

static void onGap(esp_gap_ble_cb_event_t ev, esp_ble_gap_cb_param_t* p) {
  if (ev == ESP_GAP_BLE_ADV_START_COMPLETE_EVT) advOn = p->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS;
  else if (ev == ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT) advOn = false;
}

class SecurityCb : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() override { return esp_random() % 1000000; }  // no lee códigos
  void onPassKeyNotify(uint32_t c) override {
    code = c;
    evCode = true;
  }
  bool onSecurityRequest() override { return true; }
  bool onConfirmPIN(uint32_t) override { return false; }  // sin código no vale
  void onAuthenticationComplete(esp_ble_auth_cmpl_t a) override {
    // auth_mode: con código (MITM), no un emparejamiento «sin más»
    authed = a.success && (a.auth_mode & ESP_LE_AUTH_REQ_MITM);
    if (authed) {
      evDone = true;
    } else {
      evFail = true;
      esp_ble_gap_disconnect(a.bd_addr);
    }
  }
};

void window(bool open, uint32_t pin) {
  isOpen = open;
  if (screenCode) return;  // el código lo pone el chip, al azar
  uint32_t p = pin % 1000000;
  esp_ble_gap_set_security_param(ESP_BLE_SM_SET_STATIC_PASSKEY, &p, sizeof(p));
}

// Bluetooth clásico (SPP, solo KISS). El perfil de Arduino acepta también conexiones sin
// emparejar: se cortan aquí. Emparejar es sin PIN, pero solo mientras se aceptan móviles nuevos.
static void onSpp(esp_spp_cb_event_t ev, esp_spp_cb_param_t* p) {
  if (ev != ESP_SPP_SRV_OPEN_EVT || p->srv_open.status != ESP_SPP_SUCCESS) return;
  static esp_bd_addr_t list[16];
  int n = 16;
  bool known = false;
  if (esp_bt_gap_get_bond_device_list(&n, list) == ESP_OK)
    for (int i = 0; i < n; ++i) known |= !memcmp(list[i], p->srv_open.rem_bda, 6);
  if (!known) esp_spp_disconnect(p->srv_open.handle);
}

void begin(const char* name, bool kiss, bool onScreen) {
  kissOn = kiss;
  screenCode = onScreen;
  BLEDevice::init(name);
  BLEDevice::setPower(ESP_PWR_LVL_P9);
  BLEDevice::setMTU(247);
  BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);  // pide emparejar nada más conectar
  BLEDevice::setSecurityCallbacks(new SecurityCb());
  static BLESecurity sec;
  sec.setCapability(ESP_IO_CAP_OUT);
  sec.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
  sec.setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  sec.setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  window(false, esp_random());
  BLEDevice::setCustomGattsHandler(onGatts);
  BLEDevice::setCustomGapHandler(onGap);
  nusCcc = new BLE2902();
  server = BLEDevice::createServer();

  BLEService* nus = server->createService(NUS_SVC);
  nusTx = nus->createCharacteristic(NUS_TX, BLECharacteristic::PROPERTY_NOTIFY);
  nusTx->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
  nusCcc->setAccessPermissions(ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE_ENC_MITM);
  nusTx->addDescriptor(nusCcc);
  BLECharacteristic* rx =
      nus->createCharacteristic(NUS_RX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rx->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);
  rx->setCallbacks(new WriteTo<decltype(uartIn)>(uartIn));
  nus->start();

  if (kiss) {
    BLEService* ks = server->createService(KISS_SVC);
    BLECharacteristic* kt =
        ks->createCharacteristic(KISS_TX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    kt->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);
    kt->setCallbacks(new WriteTo<decltype(kissIn)>(kissIn));
    kissRx = ks->createCharacteristic(KISS_RX, BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
    kissRx->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
    kissCcc = new BLE2902();
    kissCcc->setAccessPermissions(ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE_ENC_MITM);
    kissRx->addDescriptor(kissCcc);
    ks->start();
  }

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  // Como en nRF52: en el anuncio, el UUID de KISS (el que buscan las apps); el nombre va en
  // la respuesta al escaneo y la web pide el NUS como servicio opcional.
  adv->addServiceUUID(kiss ? KISS_SVC : NUS_SVC);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();

  // Bluetooth clásico (SPP) con el mismo nombre, solo para KISS
  if (kiss) {
    spp.enableSSP();
    spp.onConfirmRequest([](uint32_t) { spp.confirmReply(isOpen); });
    spp.register_callback(onSpp);
    sppOn = spp.begin(name);
  }
}

static bool bleConnected() { return up && authed; }
void poll() {
  static uint32_t advTry = 0;
  if (up) {
    advTry = millis();
    if (!authed && millis() - connectedAt > 60000) {
      connectedAt = millis();
      esp_ble_gap_disconnect(peer);
    }
  } else if (advOn) {
    advTry = millis();
  } else if (millis() - advTry > 5000) {  // no ha vuelto a anunciarse: nadie lo encontraría
    advTry = millis();
    BLEDevice::startAdvertising();
  }
}
void forget() {
  if (up) esp_ble_gap_disconnect(peer);
  static esp_ble_bond_dev_t le[16];
  int n = 16;
  if (esp_ble_get_bond_device_list(&n, le) == ESP_OK)
    for (int i = 0; i < n; ++i) esp_ble_remove_bond_device(le[i].bd_addr);
  static esp_bd_addr_t bt[16];
  n = 16;
  if (esp_bt_gap_get_bond_device_list(&n, bt) == ESP_OK)
    for (int i = 0; i < n; ++i) esp_bt_gap_remove_bond_device(bt[i]);
}
PairEvent pairEvent(uint32_t& c) {
  if (evFail) { evFail = false; return PairEvent::Failed; }
  if (evDone) { evDone = false; return PairEvent::Done; }
  if (evCode) { evCode = false; c = code; return PairEvent::Code; }
  return PairEvent::None;
}
static bool sppConnected() { return sppOn && spp.hasClient(); }

bool connected() { return bleConnected() || sppConnected(); }

// Un aviso cada vez: hasta que Bluedroid no dice que lo ha puesto en la cola no se le da otro. Con
// más de tres esperando, los tira.
static void notifyAll(BleFlow::Sender& tx, uint32_t& seen, BLECharacteristic* c, const uint8_t* data, size_t len) {
  using BleFlow::Put;
  const uint32_t s = session;
  if (seen != s) {
    seen = s;
    tx.reset();
  }
  const uint16_t h = c->getHandle();
  tx.send(data, len, mtu > 23 ? min(mtu - 3, 244) : 20,
          [&](const uint8_t* p, size_t n) {
            if (!bleConnected() || session != s) return Put::Gone;
            if (inFlight && millis() - sentAt < 300) return Put::Busy;
            sentAt = millis();
            inFlight = true;
            if (esp_ble_gatts_send_indicate(gattsIf, connId, h, n, (uint8_t*)p, false) == ESP_OK) return Put::Ok;
            inFlight = false;  // cola llena
            return Put::Busy;
          },
          [] { return (uint32_t)millis(); }, [] { delay(2); });
}

bool uartReady() { return bleConnected() && nusCcc->getNotifications(); }
void uartWrite(const uint8_t* data, size_t len) {
  static uint32_t seen = 0;
  notifyAll(uartTx, seen, nusTx, data, len);
}
int uartRead() { return uartIn.get(); }

static bool bleKiss() { return bleConnected() && kissCcc && kissCcc->getNotifications(); }
// KISS: por BLE-KISS y por SPP a la vez; lo que llegue por cualquiera de los dos
bool kissReady() { return kissOn && (bleKiss() || sppConnected()); }
void kissWrite(const uint8_t* data, size_t len) {
  static uint32_t seen = 0;
  if (bleKiss()) notifyAll(kissTxq, seen, kissRx, data, len);
  if (sppConnected()) spp.write(data, len);
}
int kissRead() {
  int b = kissIn.get();
  if (b >= 0) return b;
  return sppConnected() ? spp.read() : -1;
}

}  // namespace Ble
#endif
