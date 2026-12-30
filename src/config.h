// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "blocklist.h"
#include "lang.h"

enum class OpMode : uint8_t { Tracker = 0, Digi = 1, TrackerDigi = 2 };

struct Config {
  char callsign[10] = "NOCALL";
  uint8_t ssid = 7;
  OpMode mode = OpMode::Tracker;
  bool txEnabled = false;  // false = sólo RX (por defecto hasta poner indicativo)

  struct {
    float freq = 433.775f;
    float bw = 125.0f;
    uint8_t sf = 12;
    uint8_t cr = 5;
    int8_t power = 17;
    uint16_t preamble = 8;
    uint8_t sync = 0x12;
    bool boostedRx = true;
    // SX1280 con amplificador externo (E28-2G4M27S): limita el chip a 1 dBm. Marcado por
    // defecto: si el módulo no lo lleva sólo se pierde potencia; al revés, se funde el PA.
    bool pa24 = true;
  } radio;

  char path[32] = "WIDE1-1";

  struct {
    char table = '/';
    char symbol = '[';
    char comment[48] = "Chirptenna APRS";
    bool smart = true;
    uint16_t interval = 120;   // s, si smart=false
    uint16_t slowRate = 900;   // s
    uint16_t fastRate = 60;    // s
    uint8_t lowSpeed = 5;      // km/h
    uint8_t highSpeed = 90;    // km/h
    uint8_t turnMin = 25;      // grados
    uint16_t turnSlope = 240;  // grados*km/h
    // Por perfil, según la velocidad (andando < bikeKmh <= bici < carKmh <= coche, como el
    // símbolo automático): sin moverse esa distancia desde la última baliza no sale ninguna por
    // velocidad ni por giro, solo la lenta (el ruido del GPS a cubierto no basta). 0 = sin mínimo.
    uint16_t minDistWalk = 40;  // m
    uint16_t minDistBike = 75;  // m
    uint16_t minDistCar = 100;  // m
    uint16_t turnTimeWalk = 10; // s mínimos entre balizas por giro
    uint16_t turnTimeBike = 15; // s
    uint16_t turnTimeCar = 20;  // s
    uint8_t minSats = 4;        // con menos, la velocidad y el rumbo no cuentan (0 = sin mínimo)
    bool compressed = true;
    bool altitude = true;
    bool battery = true;
    bool sensors = true;
    // Símbolo automático según la velocidad (el SSID no cambia nunca)
    bool autoSymbol = false;
    char symWalk[3] = "/[";    // persona
    char symBike[3] = "/b";    // bicicleta
    char symCar[3] = "/>";     // coche
    uint8_t bikeKmh = 7;       // a partir de aquí, bici
    uint8_t carKmh = 30;       // a partir de aquí, coche
  } tracker;

  struct {
    char table = 'L';
    char symbol = '#';
    char comment[48] = "Chirptenna APRS Digi";
    uint16_t interval = 1800;  // s
    double lat = 0, lon = 0;
    int32_t alt = 0;           // m
    bool useGps = false;       // tomar la posición del GPS en vez de la fija
    bool wide1 = true;         // fill-in WIDE1-1
    bool wideN = false;        // WIDE2-N, etc.
    uint8_t maxHops = 2;
    uint16_t dupeSec = 30;
    uint16_t delayMs = 400;
    char alias[10] = "";
    bool wx = true;            // baliza meteo si hay sensor
    // Telemetría APRS estándar (T# + PARM/UNIT/EQNS/BITS): batería, temperatura, paquetes
    // oídos y repetidos, uso del canal. aprs.fi la dibuja en gráficas.
    bool telem = false;
    uint16_t telemInterval = 1800;  // s (mínimo 600)
    char block[BlockList::SIZE] = "";  // lista negra: no se repiten (blocklist.h)
    // En marcha. Parado ni repite ni baliza, pero sigue contestando a la administración por radio
    bool on = true;
  } digi;
  struct { bool on = true; } query;  // contestar a ?APRSS, ?APRSD y ?PING? (query.h)

  struct {
    uint8_t mode = 1;          // 0=sin GPS 1=encendido (apagable) 2=ahorro 3=siempre encendido
    uint32_t baud = 9600;
    uint16_t fixTimeout = 120; // s: en ahorro, si no fija en este tiempo se omite la baliza
  } gps;

  struct {
    float multiplier = 0;      // 0 = el de la variante
    // Protección de batería baja, con histéresis (para solar): por debajo de lowV deja de
    // transmitir y no vuelve hasta pasar de resumeV; en modo digi apaga además el GPS y los
    // sensores, y en los de tracker pone el GPS en ahorro. El SOS sale igualmente.
    // steps = 2: por debajo de sleepV se duerme todo hasta pasar de resumeV. De fábrica 1,
    // porque dormido no puede atender a un vigilante (watchdog) externo.
    bool lowCut = false;
    float lowV = 3.4f;
    float resumeV = 3.6f;
    uint8_t steps = 1;
    float sleepV = 3.2f;
  } battery;
  struct {
    uint8_t type = 0;          // 0=auto 1=ssd1306 2=sh1106 3=ninguna
    uint16_t timeout = 60;     // s, 0 = siempre encendida
    bool flip = false;
    uint8_t contrast = 255;    // brillo OLED 0-255
    int16_t tz = 60;           // zona horaria en minutos respecto a UTC (hora en las e-ink)
    bool dst = true;           // horario de verano europeo (último domingo de marzo a octubre)
  } display;
  struct {
    bool enabled = true;
    bool kiss = true;          // TNC KISS por BLE (spec BLE-KISS: aprs.fi, PocketPacket...)
  } ble;
  // SOS sin indicativo: en una emergencia cualquiera puede pedir ayuda con lo que tenga
  // (RR UIT 4.9). Sólo el SOS transmite; el origen es "SOS" + 3 cifras hex del chip.
  struct { bool noCall = true; } sos;
  // TNC KISS por USB al arrancar (APRSdroid por cable OTG). Si llega un comando JSON por USB
  // (la web), ese puerto vuelve a JSON hasta reiniciar; un FEND (0xC0) lo pasa a KISS.
  struct { bool kiss = false; } usb;
  // Mensajes recibidos: aviso en pantalla al llegar (la página y el acuse van siempre).
  // quick: respuestas predefinidas para contestar desde el equipo ("" = hueco libre).
  static const uint8_t QUICK_N = 6, QUICK_LEN = 41;
  struct {
    bool popup = true;
    // Sin tildes: en APRS lo seguro es ASCII (algunos equipos no muestran UTF-8)
    char quick[QUICK_N][QUICK_LEN] = {"OK", TR("Recibido", "Copy"), TR("Voy de camino", "On my way"),
                                      TR("Llego en 10 min", "There in 10 min"), TR("Estoy bien", "I'm OK"),
                                      TR("Necesito ayuda", "Need help")};
  } msg;
  // ---- Red (solo ESP32; en nRF52 se guardan pero no hacen nada) ----
  struct {
    bool enabled = false;
    char ssid[33] = "";
    char pass[65] = "";
  } wifi;
  // iGate APRS-IS bidireccional, en cualquier modo. Sube lo oído por radio y baja a radio los
  // mensajes para estaciones oídas por radio en los últimos 30 min (como un iGate normal).
  struct {
    bool enabled = false;
    char server[48] = "rotate.aprs2.net";
    uint16_t port = 14580;
    int32_t passcode = -1;     // -1 = sin validar: solo recibe, no sube nada
    char filter[64] = "";      // filtro de servidor (p. ej. "m/20"); vacío = solo mensajes
    bool rfToIs = true;        // RF -> APRS-IS
    bool isToRf = true;        // APRS-IS -> RF (mensajes para estaciones oídas por radio)
    // Baliza del iGate a APRS-IS, solo si el equipo no baliza ya por radio (solo RX)
    bool beacon = true;
    uint16_t beaconSec = 1200;
    char comment[48] = "Chirptenna APRS iGate";
  } igate;
  // Inyección desde la red: TNC KISS por TCP (puerto 8001) y API HTTP (puerto 80)
  struct {
    // Sin clave (KISS no la tiene): cualquiera de tu red puede transmitir con tu indicativo
    bool kissTcp = false;
    bool http = true;
    char apiKey[33] = "";      // vacía, el equipo crea una al azar (Net::ensureKey)
  } net;
};

extern Config cfg;

namespace ConfigStore {
bool begin();          // monta la memoria interna (LittleFS) y carga
bool save();           // fichero y, cuando está entero, la copia de seguridad (backup.h)
bool restored();       // al arrancar el fichero no valía y se ha usado la copia
void factoryReset();
// Borra toda la memoria interna (configuración y emparejamientos Bluetooth), como un
// nrf52 erase pero sin tocar el firmware ni el bootloader. Se conservan las claves y el PIN
// (vault.h). En ESP32 borra también la NVS (emparejamientos de NimBLE), menos las claves.
void eraseAll();
// secrets = false: la contraseña del WiFi y la clave de la API salen como "********" (lo que
// se manda a la web); al guardar van completas. Al recibir "********" no se cambian.
void toJson(JsonObject o, bool secrets = true);
// Mezcla parcial: sólo cambia las claves presentes. Devuelve true si cambió radio.
bool fromJson(JsonObjectConst o);
// La última fromJson traía una frecuencia, ancho, SF o CR imposibles: se han quedado los de antes
bool radioRejected();
const char* modeName(OpMode m);
bool parseMode(const char* s, OpMode& m);
String myCall();       // "EA1ABC-7"
bool canTransmit();    // indicativo válido + txEnabled
}
