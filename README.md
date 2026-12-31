<p align="center"><a href="https://sqtactical.github.io/Chirptenna-APRS/"><img src="docs/img/readme/portada.jpg" alt="Chirptenna LoRa APRS: el equipo y su app para Android" width="100%"></a></p>

<p align="center"><b>Español</b> · <a href="README.en.md">English</a></p>

<p align="center">
  <a href="https://github.com/sqtactical/Chirptenna-APRS/releases/latest"><img src="https://img.shields.io/github/v/release/sqtactical/Chirptenna-APRS?filter=v*&label=firmware&color=3f9b5a" alt="Firmware"></a>
  <a href="https://github.com/sqtactical/Chirptenna-APRS/releases"><img src="https://img.shields.io/github/v/release/sqtactical/Chirptenna-APRS?filter=app-v*&label=app%20Android&color=e0b84f" alt="App Android"></a>
  <a href="https://github.com/sqtactical/Chirptenna-APRS/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/sqtactical/Chirptenna-APRS/build.yml?branch=main&label=build" alt="Build"></a>
  <img src="https://img.shields.io/badge/nRF52840%20%C2%B7%20ESP32%20%C2%B7%20ESP32--S3-1f2a44" alt="nRF52840 · ESP32 · ESP32-S3">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-AGPL--3.0-5b6b8c" alt="AGPL-3.0"></a>
</p>

<p align="center">
  <a href="https://sqtactical.github.io/Chirptenna-APRS/"><b>Instalar y configurar</b></a> ·
  <a href="https://github.com/sqtactical/Chirptenna-APRS/releases"><b>App para Android</b></a> ·
  <a href="#novedades-de-la-030-beta"><b>Novedades 0.3.0</b></a> ·
  <a href="#manuales"><b>Manuales</b></a> ·
  <a href="#apps-compatibles"><b>Apps compatibles</b></a> ·
  <a href="#nodos-diy"><b>Nodos DIY</b></a> ·
  <a href="#compilar"><b>Compilar</b></a>
</p>

# Chirptenna LoRa APRS

Firmware LoRa APRS para **43 placas** con **nRF52840**, **ESP32** o **ESP32-S3**, con el **mismo pinout que Meshtastic**: si tu
placa funciona con Meshtastic, lo normal es que sirva. Se instala y se configura desde una web, sin instalar programas, y tiene su propia
app para Android.

- 📍 **Tracker, digipeater, los dos a la vez o solo escucha**, y se cambia al vuelo con el botón, la web o el menú.
- 💬 **Mensajes con acuse**, desde la app, la web o el teclado del T-Deck y el Pager, y respuestas rápidas con el botón.
- 🆘 **SOS con cinco pulsaciones**: baliza de emergencia que los digis Chirptenna repiten y que hace sonar las apps que la oyen.
- 🌐 **iGate en las ESP32**, a la vez que hace de tracker o de digi, con TNC por WiFi y API HTTP.
- 📱 **TNC KISS** por Bluetooth, USB y WiFi (ESP32) para aprs.fi, PocketPacket y APRSdroid.
- 🔋 **Pensado para dejarlo solo**: GPS en ahorro, protección de batería para equipos solares, telemetría y sensores meteo.
- 🛠️ **Nodos lejanos, desde la app**: consulta y ajusta un digi por radio, con órdenes en claro y firmadas.
- 🔑 **Bluetooth con PIN**, y clave propia en la WiFi.
- 🔒 **Sin indicativo no transmite**: de fábrica solo escucha.

## Novedades de la 0.3.0 (beta)

<table>
  <tr>
    <td align="center" valign="top" width="25%"><img src="manual/img/app/pin.png" alt="PIN propio" width="210"><br><b>PIN propio</b><br><sub>Se cambia al conectar</sub></td>
    <td align="center" valign="top" width="25%"><img src="manual/img/app/admin.png" alt="Administrar un nodo" width="210"><br><b>Administrar un nodo</b><br><sub>Órdenes firmadas y a prueba</sub></td>
    <td align="center" valign="top" width="25%"><img src="manual/img/app/claves.png" alt="Claves" width="210"><br><b>Claves</b><br><sub>Quién puede administrar a quién</sub></td>
    <td align="center" valign="top" width="25%"><img src="manual/img/app/telemetria.png" alt="Gráficas" width="210"><br><b>Gráficas</b><br><sub>7 días de telemetría</sub></td>
  </tr>
</table>

Es el cambio más grande hasta ahora. **Está en pruebas**: no la pongas todavía en un equipo al que no puedas llegar con
un cable USB.

**Si actualizas, lee esto antes**

| Qué cambia | Qué tienes que hacer |
|---|---|
| El Bluetooth pide un **PIN** | De fábrica es `123456`, y hasta que lo cambies no deja hacer nada más. Si el móvil no conecta, olvida el equipo en sus ajustes de Bluetooth y emparéjalo otra vez |
| Los móviles nuevos, solo durante **3 minutos** | Enciende el equipo o pulsa su botón antes de emparejar |
| Hace falta la **app 0.6.0** o posterior | Las anteriores no saben cambiar el PIN. La web ya está al día |
| La **WiFi** (ESP32) usa su propia clave, no el PIN | Conecta una vez por Bluetooth y la app la apunta sola. Otros programas que usen la API necesitan esa clave |
| El **KISS por TCP** (ESP32) viene apagado | Márcalo en la web si usas APRSdroid, Xastir o YAAC por la red |
| En las ESP32, instalar desde la web **borra los emparejamientos** | Empareja otra vez el móvil. El PIN, las claves y la configuración se conservan |

El indicativo y los ajustes se conservan. ¿PIN olvidado? Conecta por USB a la web y pon otro.

**Administrar un nodo por radio.** Desde la app, tu equipo puede consultar y ajustar un digi que esté en el monte: estado,
estaciones oídas, potencia, modo, lista negra, frecuencia…

- **En claro y firmado**: cualquiera puede leer las órdenes y solo los equipos que tú apuntes pueden darlas. No se cifra
  nada y [el formato es público](doc/admin-radio.md).
- **A prueba**: lo que podría dejar al nodo sin contestar se deshace solo a los 10 minutos (5 si es la radio) si no lo
  confirmas.
- **Apagado de fábrica**, y sin un PIN propio no se puede encender. Las claves solo se apuntan por USB o Bluetooth.

Para empezar, con los dos equipos a mano: cambia el PIN de los dos, conecta la app a tu equipo, después al nodo para añadir
tu equipo como administrador y permitir la administración, y vuelve al tuyo para añadir el nodo. **Está paso a paso, con
capturas, en los [manuales](#manuales)**, capítulo «PIN, claves y administración por radio».

## La app para Android

<table>
  <tr>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-chat.png" alt="Chat" width="210"><br><b>Chat</b><br><sub>Mensajes con acuse y canal General</sub></td>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-mapa.png" alt="Mapa" width="210"><br><b>Mapa</b><br><sub>Estaciones y recorridos</sub></td>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-oidos.png" alt="Oídos" width="210"><br><b>Oídos</b><br><sub>Señal, distancia y rumbo</sub></td>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-sos.png" alt="SOS" width="210"><br><b>SOS</b><br><sub>Aviso con sirena y posición</sub></td>
  </tr>
</table>

Se conecta por **Bluetooth** o por **WiFi** (placas ESP32) y sigue escuchando con la pantalla apagada. También funciona con
equipos de **CA2RXU** y **APRS LoRa+ (EA7JRS)**: busca los de tu red WiFi, y puede mandar balizas a mano o automáticas con el
GPS del equipo o el del móvil. Está en español y en inglés.

**[Descargar el APK](https://github.com/sqtactical/Chirptenna-APRS/releases)** (versiones «App …») · [Guía de la app](https://sqtactical.github.io/Chirptenna-APRS/app/ayuda.html) ·
[Usarla en Chrome sin instalar](https://sqtactical.github.io/Chirptenna-APRS/app/)

## En el equipo

<table>
  <tr>
    <td align="center" valign="top" width="33%"><img src="manual/img/color/tdeck-inicio.png" alt="LilyGO T-Deck" width="260"><br><b>LilyGO T-Deck</b><br><sub>Color, teclado y bola</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/color/pager-chat.png" alt="LilyGO T-LoRa Pager" width="260"><br><b>LilyGO T-LoRa Pager</b><br><sub>Conversación en el propio equipo</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/color/t114-lista.png" alt="Heltec T114" width="260"><br><b>Heltec T114</b><br><sub>Estaciones oídas</sub></td>
  </tr>
  <tr>
    <td align="center" valign="top" width="33%"><img src="manual/img/oled/inicio.png" alt="OLED 128x64" width="260"><br><b>OLED 128x64</b><br><sub>T-Beam, Heltec V3, RAK, Pro Micro…</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/eink/wp-inicio.png" alt="Heltec Wireless Paper" width="260"><br><b>Heltec Wireless Paper</b><br><sub>Tinta electrónica</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/oled/sosrx.png" alt="SOS recibido" width="260"><br><b>SOS recibido</b><br><sub>Indicativo, distancia y rumbo</sub></td>
  </tr>
</table>

<sub>Pantallas dibujadas píxel a píxel con las fuentes y la disposición del firmware y datos de ejemplo. Las pantallas a color aún no se han probado en placa.</sub>

## La web

<table>
  <tr>
    <td align="center" valign="top" width="50%"><img src="docs/img/readme/web-config.jpg" alt="Configurar" width="400"><br><b>Configurar</b><br><sub>Por USB, Bluetooth o WiFi (ESP32)</sub></td>
    <td align="center" valign="top" width="50%"><img src="manual/img/web/web-monitor.png" alt="Monitor" width="400"><br><b>Monitor</b><br><sub>Paquetes en vivo y mensajes</sub></td>
  </tr>
</table>

## Empezar

1. **Instala el firmware** desde la [web](https://sqtactical.github.io/Chirptenna-APRS/) con Chrome o Edge: elige tu placa y sigue los pasos. En nRF52 la primera vez es
   arrastrando un `.uf2`; después, las actualizaciones van desde la propia web y conservan la configuración.
2. **Pon tu indicativo** en *Configurar*, elige el modo y guarda.
3. **Conecta la app** con el PIN `123456`, cámbialo cuando te lo pida y sal a la calle.

> [!TIP]
> Cuando hay una **beta** más nueva que la versión estable, el instalador la ofrece en *Versión del firmware*. La
> configuración se conserva y puedes volver a la estable cuando quieras.
>
> Para configurar por Bluetooth desde el navegador, el equipo no puede estar conectado a la vez a la app: solo admite una
> conexión. En iPhone, Safari no tiene Bluetooth web; usa el navegador [Bluefy](https://apps.apple.com/app/id1492822055).

> [!IMPORTANT]
> Para transmitir en APRS hace falta licencia de radioaficionado. Sin indicativo válido el equipo solo escucha; lo único que
> puede salir es el SOS, y se puede desactivar.

### Manuales

| | Español | English |
|---|---|---|
| nRF52840 | [PDF](manual/manual.pdf) | [PDF](manual/manual-en.pdf) |
| ESP32 (WiFi e iGate) | [PDF](manual/manual-esp32.pdf) | [PDF](manual/manual-esp32-en.pdf) |
| App para Android | [Web](https://sqtactical.github.io/Chirptenna-APRS/app/ayuda.html) | [Web](https://sqtactical.github.io/Chirptenna-APRS/app/help.html) |

## Funciones

<details>
<summary><b>Ver todas las funciones con detalle</b> (radios, modos, GPS, pantallas, TNC, iGate, telemetría…)</summary>

| Función | Detalle |
|---|---|
| Radios | SX1262 / SX1268 / LLCC68, SX127x, LR1121, LR2021 y SX1280. Se detecta el chip al arrancar, como en Meshtastic |
| 2,4 GHz (experimental) | LR1121 (13 dBm), LR2021 (12 dBm) y SX1280 (13 dBm), con los ajustes de Jentastic: potencia máxima por banda, conmutadores `*_RF_SWITCH_SUBGHZ` / `*_RF_SWITCH_2_4GHZ` y `begin()` completo al cambiar de banda. Preset 2427 MHz · 812,5 kHz · SF12 · CR 4/5 (como el LORA_24 de Meshtastic). Anchos a 2,4 GHz: 203,125 (a mano, solo con TCXO: sin él la deriva se sale de la tolerancia), 406,25, 812,5 y 1625 kHz (este solo en SX1280). No hay estándar: solo se oyen equipos con el mismo ajuste. Si el chip no tiene la banda configurada, escucha en la suya y no transmite |
| Pro Micro DIY | Además del SX126x/LR1121, admite un SX1280 en el mismo zócalo con **TXEN en P1.06** y RXEN en P0.17 (`tools/boards.json`) |
| RadioLib | El mismo que Jentastic: commit `5878f990` más su parche DIO7 (PA de 2,4 GHz del NiceRF LR2021). El arranque del LR2021 replica el de Jentastic: IRQ por DIO configurable, TCXO con reintento, XOSC en standby, tabla RF por DIO y ganancia RX boost |
| Pinout | `variant.h` / `variant.cpp` / `rfswitch.h` descargados tal cual de Meshtastic, o de Jentastic para las placas LR2021 |
| Actualización | Desde la web, sin RESET ni arrastrar ficheros: la web reinicia la placa en el bootloader serie y graba el firmware (mismo protocolo que `adafruit-nrfutil`). La primera instalación es por `.uf2` |
| Configuración persistente | Se guarda en la flash interna (LittleFS) y **sobrevive a las actualizaciones**. Hay una segunda copia con CRC fuera del sistema de ficheros, por si un corte de corriente estropea la primera. No hay imagen de sistema de ficheros que regrabar: todo se cambia en vivo por USB o Bluetooth |
| Bloqueo de TX | Sin indicativo válido el equipo solo escucha y no se puede pasar a un modo con TX: lo impiden la web, el comando `mode`, `set` y el botón |
| Modos | Tracker (SmartBeaconing o intervalo fijo), Digipeater (WIDE1-1 fill-in, WIDEn-N opcional, alias, control de duplicados, lista negra de hasta 64 estaciones), Tracker+Digi, Solo RX |
| Acceso al canal | Antes de transmitir comprueba que no esté entrando un paquete y hace una escucha previa (CAD). Con el canal ocupado, lo recibe entero y el envío espera en una cola con un tiempo al azar; el SOS tiene prioridad, y lo que el digi no repite a tiempo se descarta |
| PIN de Bluetooth | Nadie lee ni cambia nada sin emparejarse: PIN fijo (123456 de fábrica, cámbialo) o un código distinto cada vez en la pantalla. Acepta móviles nuevos solo durante 3 minutos tras encender o pulsar el botón. Con el PIN de fábrica, por Bluetooth solo deja cambiarlo. En las ESP32, la WiFi pide su propia clave, que crea cada equipo |
| Administración por radio | Consultar y ajustar un nodo lejano desde la app, con órdenes **en claro y firmadas** (X25519 y HMAC-SHA256, sesión y números de un solo uso). Lo que podría dejarlo sin contestar va a prueba y se deshace solo. Apagada de fábrica. [Formato completo](doc/admin-radio.md) |
| Preguntas por radio | Contesta a `?APRSS` (estado), `?APRSD` (oídas en directo) y `?PING?` (cómo ha llegado), con espera entre respuestas. Se puede apagar |
| Nombre Bluetooth | El indicativo con su SSID, por ejemplo `EA1ABC-7 Chirptenna`, para distinguir varios equipos |
| SmartBeaconing | Intervalo según la velocidad (nunca más largo que el lento) y balizas en los giros. Solo cuentan si te has movido una distancia mínima desde la última baliza (40 m andando, 75 m en bici, 100 m en coche) y con 4 satélites o más; si no, solo la baliza lenta. Así el GPS a cubierto no manda balizas sin parar. Tiempo entre giros por perfil (10, 15 y 20 s). Todo ajustable en la web |
| Path | Menú en la web y en el equipo: `WIDE1-1` (de fábrica), `WIDE1-1,WIDE2-1`, `WIDE1-1,WIDE2-2` o directo; en la web, también uno a mano |
| Asistente | Cricky, el grillo de la web: comenta en una frase lo que cambias (modo, path, SSID, región…); se silencia de un clic |
| Idiomas | Firmware en español o en inglés, elegido al compilar (`-DCHIRP_LANG_EN`, macro `TR()` de `src/lang.h`): la CI saca los dos, el inglés como `chirptenna-aprs-<placa>-en.uf2`, y la web los ofrece con un desplegable. Web en español e inglés (`docs/idiomas/`; el texto español es la clave, así que añadir un idioma es un fichero más, su `<script>` y una línea en `IDIOMAS` de `docs/i18n.js`). Manual y README en los dos idiomas |
| Cambio de modo | Web, comando `mode`, menú de la pantalla o **4 pulsaciones** del botón (Tracker → Digi → Tracker+Digi → Solo RX) |
| GPS | TinyGPSPlus por `Serial1`, control del MOSFET/pin de alimentación (`PIN_GPS_EN`, `GPS_EN_ACTIVE`, `PIN_GPS_STANDBY`). Cuatro modos: encendido (apagable con 3 pulsaciones o el menú), ahorro (solo para cada baliza), **siempre encendido** (solo desde la web, para placas o módulos sin forma de apagarlo) y sin GPS. La velocidad del puerto se detecta sola: prueba la configurada y la de la placa hasta que lee datos. Las placas sin `PIN_GPS_EN` ni `PIN_GPS_STANDBY` lo tratan siempre como «siempre encendido» |
| Batería | Mismas macros que Meshtastic (`BATTERY_PIN`, `ADC_MULTIPLIER`, `AREF_VOLTAGE`, `ADC_CTRL`) y curva OCV LiPo. Multiplicador ajustable, con botón «Calibrar» en la web: le das lo que marca un polímetro y calcula el valor. **Protección de batería baja** opcional con histéresis (deja de transmitir por debajo de 3,4 V y vuelve por encima de 3,6 V, para equipos solares); el digi apaga además GPS y sensores, y el tracker pone el GPS en ahorro. Sigue escuchando y el SOS sale igual. En modo avanzado, segundo escalón: por debajo de 3,2 V se duerme todo y arranca solo al recuperarse |
| TNC KISS por BLE | Servicio BLE-KISS estándar (UUID `00000001-ba2a-46c9-ae49-01b0961f68bb`): aprs.fi (iOS/Android), PocketPacket, APRSdroid de NA7Q… usan el equipo como módem (ver [Apps compatibles](#apps-compatibles)). Lo que envía la app respeta el bloqueo de TX y la protección de batería. El APRSdroid oficial solo habla Bluetooth clásico: sirve con las placas de ESP32 original; con las demás, usa el KISS por USB |
| TNC KISS por USB | Para el APRSdroid oficial o aprs.fi de Android con cable OTG (protocolo KISS, conexión USB). Opción `usb.kiss`: el USB arranca en KISS; una línea JSON (la web) lo devuelve a JSON hasta reiniciar y un FEND (`0xC0`) lo pasa a KISS. En KISS no sale JSON por USB |
| Sensores I2C | BME280, BMP280, BME680 (autodetección en 0x76 y 0x77). Telemetría en el comentario o baliza meteo (`_`) en modo digi |
| Telemetría del digi | Opcional (`digi.telem`, cada 30 min de fábrica, mínimo 10): `T#` estándar con batería, temperatura (sensor o chip), paquetes oídos y repetidos y uso del canal, más `PARM`/`UNIT`/`EQNS`/`BITS` al empezar y cada 6. aprs.fi lo dibuja en gráficas |
| Respuestas rápidas | Hasta 6 textos configurables (de fábrica: OK, Recibido, Voy de camino, Llego en 10 min, Estoy bien, Necesito ayuda). Se eligen con el botón: pulsación larga en el lector o «Responder» en el menú |
| Mensajes enviados | Se repiten hasta el acuse (esperas de 45 s, minuto y medio y 3 min; 4 envíos). Al llegar el acuse, aviso «RECIBIDO» en pantalla |
| OLED I2C | SSD1306 / SH1106 128x64 (0x3C y 0x3D). Páginas según el modo: inicio, movimiento (tracker con GPS), último oído, lista de oídos, mensajes (los 4 últimos recibidos; pulsación larga para leerlos enteros), digi, meteo (con sensor), canal (uso del canal y TX propio en la última hora, con gráfica, como el ChUtil / AirUtilTX de Meshtastic) y sistema. Menú, avisos con marco y apagado automático. Al llegar un mensaje APRS para ti: aviso con el texto entero (se puede desactivar), carta en la barra y acuse automático |
| Pantalla e-ink | LilyGO T-Echo (1,54'', 200x200) y Heltec Wireless Paper (2,13'', 250x122), con GxEPD2 (el de Meshtastic; en la Wireless Paper se detecta cuál de sus dos paneles lleva). Se dibuja con U8g2 en memoria, con las mismas fuentes que la OLED (`src/gfx.h`, `src/gfx_eink.cpp`). Solo se refresca si la imagen cambia: parcial, uno completo cada 20 (T-Echo) o 10 (Wireless Paper), y como mucho cada 5 s salvo al pulsar. Inicio, estaciones oídas, mensajes y sistema con diseño propio; el resto, las pantallas de la OLED ampliadas. Nada parpadea ni cuenta segundos: «Última baliza 14:32» y «Siguiente baliza (14:47 o al girar)» con la hora del GPS en hora local (zona horaria y horario de verano europeo, en la web). No se apaga: la imagen se queda sin gastar |
| Pantalla a color | Heltec Mesh Node T114 (1,14'', 240x135), Wireless Tracker V1.1 y V2 (0,96'', 160x80) y Vision Master T190 (1,9'', 320x170), LilyGO T-Deck (2,8'', 320x240) y T-LoRa Pager (2,33'', 480x222). Controlador propio para ST7735S, ST7789 y ST7796 (`src/gfx_tft.cpp`): se dibuja con U8g2 en una imagen de 16 colores y solo se mandan las filas que cambian. Inicio, estaciones oídas, mensajes y sistema con diseño propio para cada tamaño, y colores para el modo, la señal de cada estación, la batería, el WiFi/iGate y el SOS. Hora del GPS como en la e-ink. Se apaga por tiempo y regula la luz como la OLED |
| Teclado (T-Deck y Pager) | Mensajes escritos desde el equipo: la página de mensajes es una conversación, con el estado de cada mensaje propio (enviando, recibido, rechazado, sin acuse). B: baliza, M: mensajes, Intro: menú; bola o rueda para pasar de página (`src/keys.cpp`) |
| Configuración | JSON en flash interna, protocolo de líneas JSON por USB (Web Serial) y BLE (Nordic UART, Web Bluetooth) |
| Gráficas de telemetría | En la app: 7 días de lo que se oye de cualquier estación (`T#`) y de las respuestas a «Pedir estado» |
| Extras | Mensajes APRS desde la web, monitor de paquetes en vivo, exportar e importar la configuración |
| Placas ESP32 | Placas comerciales de Meshtastic con OLED, e-ink o pantalla a color: Heltec V1–V4, LilyGO T-Beam (v0.7, v1.x, S3 Core, 1W), T3 / T-LoRa y T3-S3, Station G1–G3, Nano G1, RAK11200 y RAK3312, Heltec Wireless Paper (e-ink), Heltec Wireless Tracker V1.1 y V2, Vision Master T190, LilyGO T-Deck y T-LoRa Pager (a color), ThinkNode M2, EoRa-S3 y EoRa Hub, Icarus, BPI PicoW S3, XIAO S3 y otras (`tools/boards.json`). PMU AXP192/AXP2101 de los T-Beam, FEM de la Heltec V4. Se instala desde la web con ESP Web Tools (imagen `.factory.bin`) |
| Bluetooth clásico (ESP32 original) | En las placas de ESP32 original (no S3), además del Bluetooth LE, TNC KISS por Bluetooth clásico (SPP): el APRSdroid oficial y casi cualquier app de Android. Usa Bluedroid (entorno `esp32_classic_base`); las S3 siguen con NimBLE |
| iGate (ESP32) | Va aparte del modo: se suma a lo que ya hace el equipo sin cambiar sus balizas ni lo que repite. Bidireccional y en cualquier modo (tracker, digi o solo escucha): sube a APRS-IS lo que oye (`qAR`, sin `TCPIP`/`NOGATE`/`RFONLY`, filtro de duplicados de 30 s) y baja a radio, en formato third-party, los mensajes para estaciones oídas por radio en los últimos 30 min. Baliza del iGate en APRS-IS cuando el equipo solo escucha. Sin Internet, la radio sigue escuchando y los reintentos se espacian (30 s, 1, 2 y 5 min). Icono de WiFi e iGate en la barra de la pantalla |
| Red (ESP32) | TNC KISS por TCP (puerto 8001, dos clientes; apagado de fábrica, porque no pide clave) y API HTTP (puerto 80, con CORS y clave `X-API-Key`: la crea cada equipo, o la que pongas): `GET /api/status`, `POST /api/msg {"to","text"}` y `POST /api/raw {"tnc2"}`, para que otras webs o programas inyecten mensajes por radio. **JSON por WebSocket** (puerto 81, `ws://<ip>:81/`, con clave `?key=`): el mismo protocolo que por USB y BLE, para la app de Android por WiFi; va con la API HTTP y su clave, dos clientes. Nombre `chirptenna-xxxx.local` por mDNS |

</details>

## Apps compatibles

| Sistema | App | Conexión | Notas |
|---|---|---|---|
| Android | [App de Chirptenna](https://sqtactical.github.io/Chirptenna-APRS/app/) | Bluetooth; WiFi con el APK | La nuestra, una web instalable (PWA): chat con acuses, canal General (boletines), mapa con colas, estaciones oídas, paquetes en crudo, aviso de SOS con sirena y configuración rápida. Usa el protocolo JSON del equipo, no KISS. Ábrela en Chrome y «Añadir a pantalla de inicio», o instala el APK (ver más abajo), que sigue escuchando con la pantalla apagada. En español y en inglés |
| iPhone / iPad | [aprs.fi](https://apps.apple.com/app/id922155038) | Bluetooth | La más probada con TNC BLE-KISS |
| iPhone / iPad | [PocketPacket](https://apps.apple.com/app/id336500866) | Bluetooth | De pago |
| Android | [aprs.fi](https://play.google.com/store/apps/details?id=fi.aprs.android) | Bluetooth o USB (OTG) | Android 11 o posterior, con Google Play |
| Android | [APRSdroid de NA7Q](https://github.com/na7q/aprsdroid) | Bluetooth | Versión modificada de APRSdroid con Bluetooth LE (APK en su repositorio; desinstala antes el oficial). En desarrollo |
| Android | [APRSdroid oficial](https://play.google.com/store/apps/details?id=org.aprsdroid.app) | USB (OTG); Bluetooth en las ESP32 originales | Solo habla Bluetooth clásico, que tienen las placas de ESP32 original (T-Beam, Heltec V1 y V2, T3…) y no las nRF52840 ni las ESP32-S3. Por USB: protocolo KISS, conexión USB |

El Bluetooth es el servicio estándar BLE-KISS, el mismo que usan los trackers nRF52840 de CA2RXU, así que cualquier app que funcione con ellos debería funcionar con Chirptenna. En el equipo, deja marcada «TNC KISS por Bluetooth» (viene así de fábrica); para USB, marca «TNC KISS por USB».

### App para Android (APK)

La app de [`docs/app`](docs/app) también sale como APK, en [`app-android/`](app-android) (Capacitor). Es la misma
app, con el Bluetooth LE nativo de Android y un **servicio en primer plano**: mientras está conectada sigue
escuchando con la pantalla apagada (aviso fijo «Chirptenna APRS»), así que los SOS y los mensajes llegan con el
móvil en el bolsillo. Se conecta por Bluetooth o, con placas ESP32, por **WiFi** (Config → Conexión: IP del equipo
y su clave, que la app apunta sola al conectar por Bluetooth; la placa en la misma red y con la API HTTP activada). El SOS usa un canal de notificaciones de prioridad máxima. Al abrirla se vuelve a conectar
al último equipo.

También funciona con **otros firmwares** que tengan TNC por Bluetooth LE, como los de CA2RXU o APRS LoRa+
(EA7JRS): reconoce sola si es KISS (el servicio de aprs.fi) o TNC2 (Nordic UART). Con ellos la app pone tu
indicativo (Config → Conexión), manda los acuses, reintenta los mensajes y monta la baliza (con el GPS del
equipo o el del móvil); el estado y la configuración salen como «característica no compatible». Por WiFi, con **TNC por TCP** (puerto 8001, KISS o TNC2;
plugin nativo `TcpSocketPlugin`), se conecta a los iGates de CA2RXU y APRS LoRa+, al tracker APRS LoRa+ y al
KISS por TCP de Chirptenna en ESP32.

- **Descargar:** en [Releases](https://github.com/sqtactical/Chirptenna-APRS/releases), las que se llaman «App …». Descarga el `.apk` en el móvil, ábrelo y permite instalar desde esa fuente.
- **Guía:** la app lleva su propio manual, en *Config → App → Guía de la app* y en
  [la web](https://sqtactical.github.io/Chirptenna-APRS/app/ayuda.html); los manuales del firmware solo la resumen.

<details>
<summary><b>Compilar y firmar el APK</b></summary>

- **Compilar:** lo hace la CI (`.github/workflows/android.yml`) en cada cambio de `docs/app` o `app-android`; el APK
  queda como artefacto de la ejecución. Con una etiqueta `app-vX.Y.Z` sale una release «App X.Y.Z» con el APK.
- **Firma:** con los secretos `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS` y
  `ANDROID_KEY_PASSWORD` salen firmados las versiones y los APK pedidos a mano, en un trabajo aparte que no hace otra cosa. Los
  demás llevan una clave de depuración distinta en cada compilación (para probar: hay que desinstalar la anterior).
- **En local:** Node 24, JDK 21 y el SDK de Android; `cd app-android`, `npm ci`, `npm run sync` y
  `cd android && ./gradlew assembleDebug`.

</details>

## Nodos DIY

Casi cualquier nodo nRF52840 de Meshtastic sirve, porque Chirptenna usa sus mismos pines. Si te montas el tuyo, la vía más sencilla es un **Pro Micro nRF52840** (también vendido como nice!nano o SuperMini) con un módulo LoRa, y el firmware `nrf52_promicro_diy_tcxo`. Ese firmware detecta la radio solo y vale con o sin TCXO.

### Módulos

<details>
<summary><b>Pines y tabla de módulos LoRa</b></summary>

Pines de la radio, los de Meshtastic: NSS P1.13, SCK P1.11, MOSI P1.15, MISO P0.02, RST P0.09, DIO1 P0.10, BUSY P0.29 y RXEN P0.17. Los módulos con conmutador externo llevan además el TXEN unido a DIO2.

| Módulo | Chip | Bandas | Notas |
|---|---|---|---|
| EBYTE E22-xxxM22S / MM22S | SX1262 / SX1268 | 433, 868/915 | Conmutador externo: TXEN a DIO2 y RXEN a P0.17 |
| EBYTE E22-xxxM30S / M33S | SX1262 + amplificador | 433, 868/915 | Igual que el anterior. **Baja la «Potencia (dBm)» de la web a 8 o menos**, como recomienda Meshtastic: es la potencia del chip, y el amplificador la multiplica |
| EBYTE E22P-xxxM30S | SX1262 + amplificador | 433, 868, 915 | Mismo cableado y misma precaución con la potencia |
| EBYTE E220-900M22S | LLCC68 | 868/915 | Conmutador externo, como el E22 |
| Heltec HT-RA62 | SX1262 | 433/470, 868/915 | Conmutador interno: no necesita RXEN |
| Ai-Thinker RA-01SH / RA-01SH-P | SX1262 sin TCXO | 868/915 | Conmutador interno. El -P necesita 5 V en VCCPA para dar toda su potencia |
| Seeed Wio-SX1262 | SX1262 | 868/915 | DIO2 ya va unido a TXEN; su pad RF_SW (RXEN) a P0.17 |
| Waveshare Core1262-HF / -LF | SX1262 | 868/915 / 433 | Comprueba en su esquema cómo va el conmutador |
| NiceRF LoRa1262 | SX1262 | 433, 868/915 | Conmutador interno |
| EBYTE E80-xxxM2213S | LR1121 | Sub-GHz y 2,4 GHz | Conmutador interno |
| Seeed Wio-LR1121 | LR1121 | Sub-GHz y 2,4 GHz | Necesita su propia tabla de conmutador: compílalo con `-D LR1121_MODULE_WIO` |
| HopeRF RFM95 / Ai-Thinker RA-02 | SX1276 / SX1278 | 868/915 / 433 | Sin probar. DIO0 en P0.29 |
| EBYTE E28-2G4M27S / M27SX | SX1280 / SX1281 | 2,4 GHz | **TXEN en P1.06** (añadido de Chirptenna, Meshtastic no lo trae) y RXEN en P0.17. Lleva amplificador: deja marcada la casilla «El módulo SX1280 lleva amplificador» de la web, que limita el chip a 1 dBm |
| VG239 | SX1280 | 2,4 GHz | Como el E28. Si tu versión no lleva amplificador, desmarca esa casilla para no quedarte en 1 dBm |
| NiceRF LoRa2021 | LR2021 | Sub-GHz y 2,4 GHz | Con su propio firmware, `nrf52_promicro_diy_nicerf_lr2021` |

</details>

### PCBs

<details>
<summary><b>Placas que puedes fabricar</b></summary>

Todas llevan Pro Micro y usan el firmware `nrf52_promicro_diy_tcxo`.

| PCB | Autor | Módulos |
|---|---|---|
| [Mesh Configurator](https://sqtactical.github.io/mesh-configurator/): Albatastic Scout, Compact y Micro, Scho Ka Mesh y FakeTec 2.4G | sqtactical | E22, E22P, E80, HT-RA62, E28, VG239. Configurador 3D: eliges radio y opciones, y te da el BOM y el montaje paso a paso |
| [FakeTec](https://github.com/gargomoma/fakeTec_pcb) | gargomoma | HT-RA62, RA-01SH. Formato Heltec, unos 10 € |
| [xiaoWa](https://github.com/gargomoma/xiaoWa_pcb) | gargomoma | E22, E22P, E80 |
| [SlotRa](https://github.com/MagnusKos/SlotRa_PCB) | MagnusKos | HT-RA62, RA-01SH, E22, E220 |
| [BirbMesh-One](https://github.com/KokoSoft/BirbMesh-One) | KokoSoft | E22, RA-01SH-P, HT-RA62. 1 W |
| [MichTastic Node](https://github.com/Hamspiced/MichTastic_Node) | Hamspiced | E22 M30S |
| [NiceRa](https://github.com/NomDeTom/NiceRa) | NomDeTom | Módulos SX1262. Su [tabla de módulos](https://github.com/NomDeTom/NiceRa/blob/main/Lora_Modules.md) es muy completa |
| [Ebytastic](https://github.com/Sobollion/Ebytastic) | Sobollion | E22-900M30S / M33S, con alimentación de 5 V |
| [e80_promicro](https://github.com/mrekin/MeshtasticCustomBoards/tree/main/Gerbers/e80_promicro) | mrekin | E80. En su [catálogo](https://github.com/mrekin/MeshtasticCustomBoards) hay más placas |

Ojo con las placas que usan otra variante de Meshtastic, como la [easy_E22](https://github.com/brad112358/easy_E22) (`nrf52_promicro_diy-easypromicro`, con DIO1 y BUSY en otros pines): necesitan compilar su variante, como cualquier otra placa. Para eso mira [Compilar](#compilar): basta con el nombre de su carpeta de variante.

</details>

## Botón

| Pulsación | Acción |
|---|---|
| 1 | Siguiente página (con la pantalla apagada, solo la enciende) |
| 2 | Baliza ahora |
| 3 | GPS encendido / apagado (no hace nada en «siempre encendido») |
| 4 | Siguiente modo: Tracker → Digi → Tracker+Digi → Solo RX |
| 5 o más | **SOS**: cuenta atrás de 5 s y baliza de emergencia Mic-E con el símbolo de emergencia (`\!`). Cualquier pulsación la cancela. Sin indicativo también funciona (opción `sos.noCall`, de fábrica activada): sale como `SOSxxx` con el texto «SOS sin indicativo» y 10 s de cuenta atrás; es lo único que transmite sin indicativo |
| (SOS, red) | El SOS sale siempre con path `WIDE1-1,WIDE2-2` y se envía 3 veces (0, 45 y 90 s; una pulsación corta las repeticiones). Un digi repite siempre una vez cualquier SOS, aunque las reglas normales no lo harían, sin alargar el path |
| (SOS oído) | Si se oye un SOS de otro (Mic-E *Emergency*), la pantalla parpadea con indicativo, distancia, rumbo y coordenadas, y el LED da un doble destello. Una pulsación lo da por visto y queda como primera página |
| Larga (1 s) | Abre el menú. Dentro: corta = siguiente opción, larga = cambiar o elegir. En la página Mensajes abre el lector; en el lector, abre las respuestas rápidas |
| Mantener (5 s) | Apagar: a los 2 s la pantalla avisa y a los 5 s pide soltar; al soltar se apaga (ESP32: deep sleep; nRF52: System OFF; T-Beam: el AXP corta la corriente). Se enciende con el botón o con RESET (las T-Beam, con PWR) |

Desde la segunda pulsación, la pantalla muestra un aviso con un punto por pulsación y lo que va a
hacer, para comprobar que las ha contado bien. Unos 350 ms después de la última se ejecuta la orden,
el aviso pasa a mostrar el resultado y el LED (`PIN_LED1`, el rojo en el Pro Micro) parpadea tantas
veces como pulsaciones se reconocieron, así que también se puede usar sin pantalla. En placas sin
pantalla, la pulsación larga cambia de modo al soltar; si la mantienes 5 s, el LED se queda encendido y
al soltar se apaga.

Menú: baliza ahora, responder, modo, potencia, intervalo de baliza, ruta, GPS (Off / On / Ahorro), tiempo de
pantalla, brillo, girar pantalla, Bluetooth, reiniciar y salir. Se cierra solo a los 20 s.

## Compilar

<details>
<summary><b>Requisitos, órdenes y cómo añadir una placa</b></summary>

Requisitos: Python 3.10 a 3.14 (PlatformIO aún no admite 3.15) y Git.

```bash
pip install platformio
python tools/fetch_meshtastic_variant.py --all     # descarga las variantes de tools/boards.json
pio pkg install                                    # antes de compilar: así se aplica el parche DIO7
pio run -e nrf52_promicro_diy_tcxo
```

Firmware en inglés: `PLATFORMIO_BUILD_FLAGS=-DCHIRP_LANG_EN` antes de `pio run`.

En Windows, compila desde una ruta corta (por ejemplo `C:\src\chirptenna-aprs`): con rutas
largas, la cadena de compilación de ARM falla al crear los `.o`.

Añadir otra placa (usa el nombre de la carpeta en `variants/nrf52840/`):

```bash
python tools/fetch_meshtastic_variant.py mi_placa --path rak_wismeshtag
python tools/fetch_meshtastic_variant.py mi_lr2021 --path rak3401_lr2021 --repo jentastic
```

Y añádela a `tools/boards.json` para que la CI la compile.
Si una variante no declara chip, `src/board.h` asume SX1262.

Las variantes se descargan de un commit fijo de Meshtastic y de Jentastic (`MESHTASTIC_PIN` y
`JENTASTIC_PIN` en `tools/fetch_meshtastic_variant.py`), para que un cambio aguas arriba no rompa
el build. Para probar la última versión: `MESHTASTIC_REF=master` o `JENTASTIC_REF=main`.

El logo y los iconos de la web se generan con `python tools/generar_logo_aprs.py` (numpy y
matplotlib), que escribe en `docs/img/`.

Los manuales se compilan con [Tectonic](https://tectonic-typesetting.github.io/):
`tectonic manual/manual.tex` (español) y `tectonic manual/manual-en.tex` (inglés). Sus imágenes se
generan con `python tools/manual/pantallas_oled.py` (las pantallas OLED, píxel a píxel con las fuentes
de U8g2; con `--lang en`, las de inglés; si cambias `src/display.cpp`, cámbialo también ahí) y
`python tools/manual/grillos.py` (los grillos). Los PDF van en el repositorio y la CI los publica en la
web y en las releases.

El manual de ESP32 se genera desde el de nRF52 con `tools/manual/manual_esp32.py`. Las capturas de este README, con
`python tools/capturas_readme.py`; las de la app que llevan los manuales, con la opción `--manual`.

</details>

## Web (GitHub Pages)

<details>
<summary><b>Cómo se publica el firmware y la web</b></summary>

`docs/` es el configurador. La acción `.github/workflows/build.yml` compila todas las placas,
genera los `.uf2`, crea `docs/firmware/manifest.json` y publica en Pages. Con un tag `v*` también
crea una release. En el repo: *Settings → Pages → Source: GitHub Actions*.

- **Primera instalación:** descargar el `.uf2` → doble pulsación de RESET → arrastrar a la unidad USB.
  Los `.uf2` están en la web, en las *releases* y, por si acaso, en la carpeta [`firmware/`](firmware/)
  del repositorio (la CI la actualiza en cada versión).
- **Actualizaciones:** pestaña *Instalar → Actualizar firmware*. La web pide a la placa que entre en
  el bootloader serie (`{"cmd":"dfu","mode":"serial"}`, o el reinicio a 1200 baudios si no responde).
  Después el navegador pide elegir el puerto nuevo del bootloader (Chrome obliga a ese clic) y graba
  `chirptenna-aprs-<placa>.bin` + `.dat`, que la CI extrae del paquete DFU de PlatformIO.

</details>

## Protocolo (USB / BLE)

<details>
<summary><b>Ejemplos del protocolo JSON</b></summary>

Una línea JSON por mensaje. Ver `src/comms.h`. Ejemplos:

```json
{"cmd":"get"}
{"cmd":"set","config":{"callsign":"EA1ABC","ssid":9,"tx":true,"mode":"tracker"}}
{"cmd":"mode","mode":"digi"}
{"cmd":"msg","to":"EA7XYZ-7","text":"hola"}
{"cmd":"sec"}
```

Con el PIN de fábrica, por Bluetooth solo se contesta a `hello`, `get`, `status`, `sec` y `pin`.

</details>

## Notas importantes

- **Sin indicativo válido no transmite nunca**: es el modo por defecto de fábrica.
- **LLCC68**: no admite SF12 a 125 kHz. Con el preset europeo (SF12) no funcionará; usa SX1262.
- **LR2021**: no se ha portado la tabla PA personalizada de la RAK3401 (`LR2021_CUSTOM_PA_TABLE`,
  `pa_table.h` en Jentastic) ni el multi-SF. La potencia usa la tabla por defecto de RadioLib.
- **2,4 GHz**: sin licencia, la banda ISM permite 100 mW PIRE (20 dBm contando la antena). Con
  licencia, la banda de 13 cm. Evita 2400–2410 MHz (subida del satélite QO-100).
- **SX1280 con amplificador (E28-2G4M27S y similares)**: el chip no debe pasar de **1 dBm** o se
  funde el PA. La opción `radio.pa24` («el módulo lleva amplificador») viene marcada de fábrica y
  limita el SX1280 a `SX128X_PA_MAX_POWER` (1 dBm), también en el primer arranque. Desmárcala solo
  con módulos sin amplificador (p. ej. E28-2G4M12S, hasta 13 dBm).
- **Potencia**: admite dBm negativos hasta el mínimo de cada chip (SX126x −9, LR1121 −17 / −18 a
  2,4 GHz, LR2021 −9 / −19, SX1280 −18; SX127x desde +2 por la salida PA_BOOST).
- **Tocall**: se usa `APZCHT` (experimental) mientras se asigna uno propio, ya
  [solicitado en aprs-deviceid](https://github.com/aprsorg/aprs-deviceid/issues/457).
- **nRF54L15 y nRF54LM20A** ([PM-nRF54L15](https://github.com/sqtactical/PM-nRF54L15)): soporte experimental en la rama
  [`nrf54`](https://github.com/sqtactical/Chirptenna-APRS/tree/nrf54). Compila, pero no se ha probado en placa ni está
  en el instalador.
- **XIAO nRF52840**: de momento no compila. Su variante necesita el linker script y las cabeceras
  de SoftDevice S140 v7 que Meshtastic lleva en `src/platform/nrf52/`.
- Pantallas a color: aún no se han probado en placa. Si la imagen sale girada o desplazada, o con el rojo y el azul cambiados, se ajusta por placa en `src/gfx_tft.cpp`.

## Agradecimientos

A **EA5WA** y **EA5KGJ**, por ayudar a probar Chirptenna APRS.

## Licencia

AGPL-3.0-or-later (ver [LICENSE](LICENSE)).

Este proyecto se apoya en el trabajo de otros, y lo dice: **[CREDITOS.md](CREDITOS.md)** detalla qué
código se ha tomado o adaptado de [Meshtastic](https://github.com/meshtastic/firmware) (GPL-3.0) y
[Jentastic](https://github.com/derpyspike/jentastic) (AGPL-3.0), qué ideas vienen de
[LoRa APRS Tracker / iGate de CA2RXU](https://github.com/richonguzman/LoRa_APRS_Tracker) (GPL-3.0) y de
[APRS LoRa+ de EA7JRS](https://github.com/EA7JRS/APRS-LoRa-Plus) (GPL-3.0), y la licencia de cada
biblioteca. Gracias a todos ellos.
