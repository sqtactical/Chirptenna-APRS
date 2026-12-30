# Créditos y licencias

Chirptenna APRS existe gracias al trabajo de otros proyectos libres de radioafición. Aquí se detalla,
proyecto por proyecto, **qué se ha tomado, de dónde y con qué licencia**, para que quede claro qué es
trabajo propio y qué es de otros. Si eres autor de alguno de estos proyectos y ves algo mal atribuido o
que falte, abre un *issue* y se corrige.

Chirptenna APRS se distribuye bajo **AGPL-3.0-or-later** ([LICENSE](LICENSE)). Es compatible con todo lo
que incluye: la GPL-3.0 permite combinarse con la AGPL-3.0 (sección 13 de ambas) y el resto son licencias
permisivas (MIT, BSD) o LGPL.

## Código de terceros incluido o adaptado

| Proyecto | Licencia | Qué se usa | Dónde |
|---|---|---|---|
| [Meshtastic](https://github.com/meshtastic/firmware) | GPL-3.0 | `variant.h`, `variant.cpp` y `rfswitch.h` de cada placa, **sin modificar** (se descargan al compilar, de un commit fijo); definiciones de placa `boards/*.json` | `tools/fetch_meshtastic_variant.py` → `variants/`, `boards/` (no se guardan en el repo) |
| Meshtastic | GPL-3.0 | Lógica de lectura de batería y curva OCV LiPo por defecto; nombres de las macros de placa (`PIN_GPS_EN`, `BATTERY_PIN`, `ADC_MULTIPLIER`, `USE_SX1262`…) | `src/battery.cpp`, `src/board.h` |
| [Jentastic](https://github.com/derpyspike/jentastic) | AGPL-3.0 | Variantes de las placas con LR2021 (`rak3401_lr2021`, `nrf52_promicro_diy_nicerf_lr2021`), sin modificar | `variants/` (descargadas al compilar) |
| Jentastic | AGPL-3.0 | Script del parche DIO7 de RadioLib para el PA de 2,4 GHz del NiceRF LR2021, copiado con un cambio: si la placa lo necesita y no se puede poner, no se compila | `tools/apply_radiolib_dio7_paen.py` |
| Jentastic | AGPL-3.0 | Secuencia de arranque del LR2021 (IRQ por DIO, TCXO con reintento, XOSC en standby, tabla RF, ganancia RX), conmutadores de banda del LR11x0, ajustes del SX1280 (RXEN/TXEN, CRC) y potencias máximas por banda, **adaptados** de `src/mesh/LR20x0Interface.cpp`, `LR11x0Interface.cpp` y `SX128xInterface.cpp` | `src/radio.cpp`, `src/board.h` |
| Jentastic | AGPL-3.0 | Commit fijado de RadioLib (`5878f990`) | `platformio.ini` |

Los ficheros con código de otros lo dicen en su cabecera (`SPDX-License-Identifier` y una línea con el
origen). El código de Meshtastic y Jentastic sigue siendo de sus autores.

## Proyectos que han servido de inspiración (sin copiar código)

| Proyecto | Licencia | Qué se ha tomado |
|---|---|---|
| [LoRa APRS Tracker](https://github.com/richonguzman/LoRa_APRS_Tracker) e [iGate](https://github.com/richonguzman/LoRa_APRS_iGate), de Ricardo Guzmán (CA2RXU) | GPL-3.0 | La referencia de lo que debe hacer un tracker/digi LoRa APRS para ser compatible con la red existente: formato de trama con el prefijo `<\xff\x01` (heredado de lora-aprs de OE5BPA), digipeater *fill-in*, SmartBeaconing, mensajes y telemetría en el comentario, y la idea de manejar el equipo con pulsaciones del botón |
| [APRS LoRa+](https://github.com/EA7JRS/APRS-LoRa-Plus), de EA7JRS (basado a su vez en el de CA2RXU) | GPL-3.0 | Ideas de funciones y de manejo para un tracker portátil de campo (SOTA/POTA, emergencias) y su guía rápida como referencia de uso |
| Meshtastic y Jentastic | GPL-3.0 / AGPL-3.0 | Además del código de arriba: el mismo pinout para poder reutilizar las placas, el manejo del botón y del GPS (modo ahorro, MOSFET), detección del chip de radio al arrancar y el ajuste de 2,4 GHz de LORA_24 (812,5 kHz) |

Chirptenna APRS está **escrito desde cero para nRF52840**: de estos proyectos no se ha copiado código,
sino comportamiento y compatibilidad. Las funciones comunes a todos (SmartBeaconing, Mic-E, el formato
APRS) vienen de especificaciones públicas:

- **APRS**: *APRS Protocol Reference* 1.0.1 y sus addenda (posición, mensajes, Mic-E y su código de
  emergencia, telemetría, meteo).
- **SmartBeaconing™**: algoritmo de Tony Arnerich (KD7TA) y Steve Bragg (KA9MVA), HamHUD.
- **Tocall**: registro [aprsorg/aprs-deviceid](https://github.com/aprsorg/aprs-deviceid).

## Bibliotecas (se descargan al compilar y van dentro del firmware)

| Biblioteca | Licencia |
|---|---|
| [RadioLib](https://github.com/jgromes/RadioLib) (Jan Gromeš) | MIT |
| [U8g2](https://github.com/olikraus/u8g2) (Oliver Kraus) | BSD-2-Clause; fuentes con su propia licencia libre (Helvetica de X11/Adobe, 6x10 de dominio público) |
| [TinyGPSPlus](https://github.com/mikalhart/TinyGPSPlus) (Mikal Hart) | LGPL-2.1 |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) (Benoît Blanchon) | MIT |
| Adafruit Unified Sensor, BME280, BMP280, BME680, BusIO, GFX y SSD1306 | BSD (Unified Sensor, Apache-2.0; BusIO, MIT) |
| [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (h2zero, sobre Apache Mynewt NimBLE), en las ESP32-S3 | Apache-2.0 |
| [XPowersLib](https://github.com/lewisxhe/XPowersLib) (Lewis He), en las ESP32 | MIT |
| [GxEPD2](https://github.com/meshtastic/GxEPD2) (Jean-Marc Zingg; copia de Meshtastic), en las placas e-ink | GPL-3.0 |
| [Arduino-ESP32](https://github.com/espressif/arduino-esp32) (Espressif) | LGPL-2.1 y Apache-2.0 según el componente |
| [Adafruit nRF52 Arduino](https://github.com/adafruit/Adafruit_nRF52_Arduino) (núcleo, Bluefruit, LittleFS, TinyUSB) | LGPL-2.1 / BSD / MIT según el componente |
| [uf2conv](https://github.com/microsoft/uf2) (Microsoft), solo en la CI para generar los `.uf2` | MIT |

## Bibliotecas de la web y de la app

| Biblioteca | Licencia |
|---|---|
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) 10.5.2, copia en `docs/vendor/esp-web-tools` | Apache-2.0 |
| [Leaflet](https://leafletjs.com) 1.9.4 (Volodymyr Agafonkin), el mapa de la app | BSD-2-Clause |
| [Capacitor](https://capacitorjs.com) y sus plugins [bluetooth-le](https://github.com/capacitor-community/bluetooth-le) y [foreground-service](https://github.com/capawesome-team/capacitor-plugins), en el APK | MIT |

## Firmwares precompilados

Los `.uf2` de [`firmware/`](firmware/) y de las *releases* se compilan a partir de este repositorio y
de las versiones fijadas de arriba, así que su código fuente completo es el de este repositorio más el
de esas bibliotecas y variantes (como exigen la GPL y la AGPL).

## Pruebas

Gracias a **EA5WA** y **EA5KGJ** por ayudar a probar Chirptenna APRS.

## Logo y nombre

El grillo y la marca «Chirptenna» son de la familia de proyectos Chirptenna (sqtactical).
