<p align="center"><a href="https://sqtactical.github.io/Chirptenna-APRS/"><img src="docs/img/readme/portada-en.jpg" alt="Chirptenna LoRa APRS: the device and its Android app" width="100%"></a></p>

<p align="center"><a href="README.md">Español</a> · <b>English</b></p>

<p align="center">
  <a href="https://github.com/sqtactical/Chirptenna-APRS/releases/latest"><img src="https://img.shields.io/github/v/release/sqtactical/Chirptenna-APRS?filter=v*&label=firmware&color=3f9b5a" alt="Firmware"></a>
  <a href="https://github.com/sqtactical/Chirptenna-APRS/releases"><img src="https://img.shields.io/github/v/release/sqtactical/Chirptenna-APRS?filter=app-v*&label=Android%20app&color=e0b84f" alt="App Android"></a>
  <a href="https://github.com/sqtactical/Chirptenna-APRS/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/sqtactical/Chirptenna-APRS/build.yml?branch=main&label=build" alt="Build"></a>
  <img src="https://img.shields.io/badge/nRF52840%20%C2%B7%20ESP32%20%C2%B7%20ESP32--S3-1f2a44" alt="nRF52840 · ESP32 · ESP32-S3">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-AGPL--3.0-5b6b8c" alt="AGPL-3.0"></a>
</p>

<p align="center">
  <a href="https://sqtactical.github.io/Chirptenna-APRS/"><b>Install and configure</b></a> ·
  <a href="https://github.com/sqtactical/Chirptenna-APRS/releases"><b>Android app</b></a> ·
  <a href="#whats-new-in-030-beta"><b>What's new in 0.3.0</b></a> ·
  <a href="#manuals"><b>Manuals</b></a> ·
  <a href="#compatible-apps"><b>Compatible apps</b></a> ·
  <a href="#diy-nodes"><b>DIY nodes</b></a> ·
  <a href="#building"><b>Building</b></a>
</p>

# Chirptenna LoRa APRS

LoRa APRS firmware for **43 boards** based on **nRF52840**, **ESP32** or **ESP32-S3**, with the **same pinout as Meshtastic**: if your board runs
Meshtastic, chances are it works. It is installed and configured from a web page, with no software to install, and has its own
Android app.

- 📍 **Tracker, digipeater, both at once or listen only**, changed on the fly with the button, the web page or the menu.
- 💬 **Messages with acks**, from the app, the web page or the T-Deck and Pager keyboards, and quick replies with the button.
- 🆘 **SOS with five presses**: an emergency beacon that Chirptenna digis repeat and that sounds the siren on apps that hear it.
- 🌐 **iGate on ESP32**, while still working as a tracker or digi, with a WiFi TNC and an HTTP API.
- 📱 **KISS TNC** over Bluetooth, USB and WiFi (ESP32) for aprs.fi, PocketPacket and APRSdroid.
- 🔋 **Made to be left alone**: power-saving GPS, battery protection for solar devices, telemetry and weather sensors.
- 🛠️ **Distant nodes, from the app**: query and adjust a digi by radio, with orders in the clear and signed.
- 🔑 **Bluetooth with a PIN**, and a separate key for WiFi.
- 🔒 **No callsign, no transmitting**: out of the box it only listens.

## What's new in 0.3.0 (beta)

<table>
  <tr>
    <td align="center" valign="top" width="25%"><img src="manual/img/app-en/pin.png" alt="Your own PIN" width="210"><br><b>Your own PIN</b><br><sub>Changed when you connect</sub></td>
    <td align="center" valign="top" width="25%"><img src="manual/img/app-en/admin.png" alt="Managing a node" width="210"><br><b>Managing a node</b><br><sub>Signed orders, on trial</sub></td>
    <td align="center" valign="top" width="25%"><img src="manual/img/app-en/claves.png" alt="Keys" width="210"><br><b>Keys</b><br><sub>Who can manage whom</sub></td>
    <td align="center" valign="top" width="25%"><img src="manual/img/app-en/telemetria.png" alt="Charts" width="210"><br><b>Charts</b><br><sub>7 days of telemetry</sub></td>
  </tr>
</table>

It is the biggest change so far. **It is in testing**: don't put it yet on a device you can't reach with a USB cable.

**If you update, read this first**

| What changes | What you have to do |
|---|---|
| Bluetooth asks for a **PIN** | It is `123456` from the factory, and nothing else works until you change it. If your phone doesn't connect, forget the device in its Bluetooth settings and pair again |
| New phones only for **3 minutes** | Turn the device on or press its button before pairing |
| You need **app 0.6.0** or later | Earlier ones can't change the PIN. The web page is already up to date |
| **WiFi** (ESP32) uses its own key, not the PIN | Connect once over Bluetooth and the app stores it. Other programs using the API need that key |
| **KISS over TCP** (ESP32) is off by default | Tick it on the web page if you use APRSdroid, Xastir or YAAC over the network |
| On ESP32, installing from the web page **erases the pairings** | Pair your phone again. The PIN, the keys and the settings are kept |

Your callsign and settings are kept. Forgot the PIN? Connect over USB to the web page and set another.

**Managing a node by radio.** From the app, your device can query and adjust a digi up on a mountain: status, heard
stations, power, mode, block list, frequency…

- **In the clear and signed**: anyone can read the orders, and only the devices you list can give them. Nothing is
  encrypted and [the format is public](doc/admin-radio.md) (in Spanish, with an English summary).
- **On trial**: anything that could leave the node unable to answer undoes itself after 10 minutes (5 for the radio
  settings) unless you confirm it.
- **Off by default**, and it can't be turned on without your own PIN. Keys are only added over USB or Bluetooth.

To get started, with both devices at hand: change the PIN on both, connect the app to your device, then to the node to add
your device as an administrator and allow administration, and back to yours to add the node. **It is explained step by step,
with screenshots, in the [manuals](#manuals)**, chapter "PIN, keys and radio administration".

## The Android app

<table>
  <tr>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-chat-en.png" alt="Chat" width="210"><br><b>Chat</b><br><sub>Messages with acks and a General channel</sub></td>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-mapa-en.png" alt="Map" width="210"><br><b>Map</b><br><sub>Stations and trails</sub></td>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-oidos-en.png" alt="Heard" width="210"><br><b>Heard</b><br><sub>Signal, distance and bearing</sub></td>
    <td align="center" valign="top" width="25%"><img src="docs/img/readme/app-sos-en.png" alt="SOS" width="210"><br><b>SOS</b><br><sub>Alert with siren and position</sub></td>
  </tr>
</table>

It connects over **Bluetooth** or **WiFi** (ESP32 boards) and keeps listening with the screen off. It also works with **CA2RXU**
and **APRS LoRa+ (EA7JRS)** devices: it finds the ones on your WiFi network and can send beacons, by hand or automatically, with
the device's GPS or the phone's. It is in English and Spanish.

**[Download the APK](https://github.com/sqtactical/Chirptenna-APRS/releases)** (the "App …" releases) · [App guide](https://sqtactical.github.io/Chirptenna-APRS/app/help.html) ·
[Use it in Chrome without installing](https://sqtactical.github.io/Chirptenna-APRS/app/)

## On the device

<table>
  <tr>
    <td align="center" valign="top" width="33%"><img src="manual/img/color-en/tdeck-inicio.png" alt="LilyGO T-Deck" width="260"><br><b>LilyGO T-Deck</b><br><sub>Colour, keyboard and trackball</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/color-en/pager-chat.png" alt="LilyGO T-LoRa Pager" width="260"><br><b>LilyGO T-LoRa Pager</b><br><sub>Conversation on the device itself</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/color-en/t114-lista.png" alt="Heltec T114" width="260"><br><b>Heltec T114</b><br><sub>Stations heard</sub></td>
  </tr>
  <tr>
    <td align="center" valign="top" width="33%"><img src="manual/img/oled-en/inicio.png" alt="OLED 128x64" width="260"><br><b>OLED 128x64</b><br><sub>T-Beam, Heltec V3, RAK, Pro Micro…</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/eink-en/wp-inicio.png" alt="Heltec Wireless Paper" width="260"><br><b>Heltec Wireless Paper</b><br><sub>E-ink</sub></td>
    <td align="center" valign="top" width="33%"><img src="manual/img/oled-en/sosrx.png" alt="SOS received" width="260"><br><b>SOS received</b><br><sub>Callsign, distance and bearing</sub></td>
  </tr>
</table>

<sub>Screens drawn pixel by pixel with the firmware's fonts and layout, and sample data. Colour displays have not been tested on hardware yet.</sub>

## The web page

<table>
  <tr>
    <td align="center" valign="top" width="50%"><img src="docs/img/readme/web-config-en.jpg" alt="Configure" width="400"><br><b>Configure</b><br><sub>Over USB, Bluetooth or WiFi (ESP32)</sub></td>
    <td align="center" valign="top" width="50%"><img src="manual/img/web-en/web-monitor.png" alt="Monitor" width="400"><br><b>Monitor</b><br><sub>Live packets and messages</sub></td>
  </tr>
</table>

## Getting started

1. **Install the firmware** from the [web page](https://sqtactical.github.io/Chirptenna-APRS/) with Chrome or Edge: pick your board and follow the steps. On nRF52 the first
   install is done by dragging a `.uf2`; after that, updates run from the web page itself and keep your settings.
2. **Enter your callsign** in *Configure*, pick the mode and save.
3. **Connect the app** with the PIN `123456`, change it when asked and head out.

> [!TIP]
> When there is a **beta** newer than the stable version, the installer offers it under *Firmware version*. Your settings are
> kept and you can go back to the stable version whenever you like.
>
> To configure over Bluetooth from the browser, the device can't be connected to the app at the same time: it only accepts one
> connection. On iPhone, Safari has no web Bluetooth; use the [Bluefy](https://apps.apple.com/app/id1492822055) browser.

> [!IMPORTANT]
> Transmitting on APRS requires an amateur radio licence. Without a valid callsign the device only listens; the only thing it can
> send is the SOS, and that can be turned off.

### Manuals

| | English | Español |
|---|---|---|
| nRF52840 | [PDF](manual/manual-en.pdf) | [PDF](manual/manual.pdf) |
| ESP32 (WiFi and iGate) | [PDF](manual/manual-esp32-en.pdf) | [PDF](manual/manual-esp32.pdf) |
| Android app | [Web](https://sqtactical.github.io/Chirptenna-APRS/app/help.html) | [Web](https://sqtactical.github.io/Chirptenna-APRS/app/ayuda.html) |

## Features

<details>
<summary><b>See every feature in detail</b> (radios, modes, GPS, displays, TNC, iGate, telemetry…)</summary>

| Feature | Details |
|---|---|
| Radios | SX1262 / SX1268 / LLCC68, SX127x, LR1121, LR2021 and SX1280. The chip is detected at boot, as in Meshtastic |
| 2.4 GHz (experimental) | LR1121 (13 dBm), LR2021 (12 dBm) and SX1280 (13 dBm), with Jentastic's settings: maximum power per band, `*_RF_SWITCH_SUBGHZ` / `*_RF_SWITCH_2_4GHZ` switches and a full `begin()` when changing band. Preset 2427 MHz · 812.5 kHz · SF12 · CR 4/5 (like Meshtastic's LORA_24). Bandwidths at 2.4 GHz: 203.125 (manual only, TCXO only: without one the drift is out of tolerance), 406.25, 812.5 and 1625 kHz (SX1280 only). There is no standard: only devices with the same setting hear each other. If the chip lacks the configured band, it listens on its own and does not transmit |
| Pro Micro DIY | Besides the SX126x/LR1121, it accepts an SX1280 on the same socket with **TXEN on P1.06** and RXEN on P0.17 (`tools/boards.json`) |
| RadioLib | The same as Jentastic: commit `5878f990` plus its DIO7 patch (2.4 GHz PA of the NiceRF LR2021). The LR2021 start-up mirrors Jentastic's: configurable DIO IRQ, TCXO with retry, XOSC in standby, per-DIO RF table and RX boosted gain |
| Pinout | `variant.h` / `variant.cpp` / `rfswitch.h` downloaded as-is from Meshtastic, or from Jentastic for the LR2021 boards |
| Updates | From the web, no RESET or file dragging: the web restarts the board into the serial bootloader and writes the firmware (same protocol as `adafruit-nrfutil`). The first install is via `.uf2` |
| Persistent settings | Stored in internal flash (LittleFS) and **kept across updates**. A second copy with a CRC sits outside the file system, in case a power cut damages the first. There is no file system image to reflash: everything is changed live over USB or Bluetooth |
| TX lock | Without a valid callsign the device only listens and cannot switch to a transmitting mode: the web, the `mode` and `set` commands and the button all prevent it |
| Modes | Tracker (SmartBeaconing or fixed interval), Digipeater (WIDE1-1 fill-in, optional WIDEn-N, alias, duplicate control, blacklist of up to 64 stations), Tracker+Digi, RX only |
| Channel access | Before transmitting it checks that no packet is coming in and listens first (CAD). If the channel is busy, it receives the packet in full and its own waits in a queue for a random time; SOS has priority, and whatever the digi can't repeat in time is dropped |
| Bluetooth PIN | Nobody reads or changes anything without pairing: fixed PIN (123456 from the factory, change it) or a different code on the screen each time. New phones are only accepted for 3 minutes after turning it on or pressing the button. With the factory PIN, Bluetooth only lets you change it. On ESP32, WiFi asks for its own key, created by each device |
| Radio administration | Query and adjust a distant node from the app, with orders sent **in the clear and signed** (X25519 and HMAC-SHA256, one-time session numbers). Anything that could cut it off is applied on trial and reverts by itself. Off by default. [Full format](doc/admin-radio.md) |
| Radio queries | Answers `?APRSS` (status), `?APRSD` (heard direct) and `?PING?` (how you arrived), with a wait between replies. Can be turned off |
| Bluetooth name | The callsign with its SSID, for example `EA1ABC-7 Chirptenna`, to tell several devices apart |
| SmartBeaconing | Interval by speed (never longer than the slow one) and beacons on turns. They only count if you have moved a minimum distance since the last beacon (40 m walking, 75 m by bike, 100 m by car) with 4 or more satellites; otherwise only the slow beacon. That way an indoor GPS does not beacon non-stop. Time between turns per profile (10, 15 and 20 s). All adjustable in the web page |
| Path | Menu on the web and on the device: `WIDE1-1` (default), `WIDE1-1,WIDE2-1`, `WIDE1-1,WIDE2-2` or direct; on the web, also a custom one |
| Assistant | Cricky, the web's cricket: explains in one sentence what you change (mode, path, SSID, region…); muted with one click |
| Languages | Firmware in Spanish or English, chosen at build time (`-DCHIRP_LANG_EN`, `TR()` macro in `src/lang.h`): CI builds both, the English one as `chirptenna-aprs-<board>-en.uf2`, and the web offers them in a drop-down. Web in Spanish and English (`docs/idiomas/`; the Spanish text is the key, so adding a language is one more file, its `<script>` and a line in `IDIOMAS` in `docs/i18n.js`). Manual and README in both languages |
| Mode change | Web, `mode` command, display menu or **4 presses** of the button (Tracker → Digi → Tracker+Digi → RX only) |
| GPS | TinyGPSPlus on `Serial1`, power MOSFET/pin control (`PIN_GPS_EN`, `GPS_EN_ACTIVE`, `PIN_GPS_STANDBY`). Four modes: on (can be turned off with 3 presses or the menu), power saving (only for each beacon), **always on** (web only, for boards or modules with no way to switch it off) and no GPS. The port speed is detected automatically: it tries the configured one and the board's until it reads data. Boards without `PIN_GPS_EN` or `PIN_GPS_STANDBY` always treat it as "always on" |
| Battery | Same macros as Meshtastic (`BATTERY_PIN`, `ADC_MULTIPLIER`, `AREF_VOLTAGE`, `ADC_CTRL`) and LiPo OCV curve. Adjustable multiplier, with a «Calibrate» button in the web page: give it a multimeter reading and it works out the value. Optional **low-battery protection** with hysteresis (stops transmitting below 3.4 V and resumes above 3.6 V, for solar devices); a digi also turns off GPS and sensors, and a tracker puts the GPS in power saving. It keeps listening and SOS still goes out. In advanced mode, a second step: below 3.2 V everything sleeps, and it starts up by itself once recovered |
| KISS TNC over BLE | Standard BLE-KISS service (UUID `00000001-ba2a-46c9-ae49-01b0961f68bb`): aprs.fi (iOS/Android), PocketPacket, NA7Q's APRSdroid… use the device as a modem (see [Compatible apps](#compatible-apps)). What the app sends respects the TX lock and the battery protection. The official APRSdroid only talks classic Bluetooth: it works with original ESP32 boards; with the rest, use KISS over USB |
| KISS TNC over USB | For the official APRSdroid or aprs.fi for Android with an OTG cable (KISS protocol, USB connection). Option `usb.kiss`: USB starts in KISS; a JSON line (the web page) switches it back to JSON until restart and a FEND (`0xC0`) switches it to KISS. In KISS no JSON goes out over USB |
| I2C sensors | BME280, BMP280, BME680 (auto-detected at 0x76 and 0x77). Telemetry in the comment or a weather beacon (`_`) in digi mode |
| Digi telemetry | Optional (`digi.telem`, every 30 min by default, 10 min minimum): standard `T#` with battery, temperature (sensor or chip), packets heard and digipeated and channel use, plus `PARM`/`UNIT`/`EQNS`/`BITS` at the start and every 6th. aprs.fi draws it as graphs |
| Quick replies | Up to 6 configurable texts (by default: OK, Copy, On my way, There in 10 min, I'm OK, Need help). Picked with the button: long press in the reader or «Reply» in the menu |
| Sent messages | Repeated until acked (waits of 45 s, a minute and a half and 3 min; 4 sends). When the ack arrives, a «RECEIVED» alert shows on the display |
| I2C OLED | SSD1306 / SH1106 128x64 (0x3C and 0x3D). Pages depending on the mode: home, movement (tracker with GPS), last heard, heard list, messages (the last 4 received; long press to read them in full), digi, weather (with sensor), channel (channel use and own TX over the last hour, with a graph, like Meshtastic's ChUtil / AirUtilTX) and system. Menu, framed pop-ups and automatic switch-off. When an APRS message for you arrives: pop-up with the whole text (can be turned off), envelope in the bar and automatic ack |
| E-ink display | LilyGO T-Echo (1.54'', 200x200) and Heltec Wireless Paper (2.13'', 250x122), with GxEPD2 (Meshtastic's; on the Wireless Paper it detects which of its two panels is fitted). It draws with U8g2 in memory, with the same fonts as the OLED (`src/gfx.h`, `src/gfx_eink.cpp`). It only refreshes when the picture changes: partial, a full one every 20 (T-Echo) or 10 (Wireless Paper), and at most every 5 s unless you press. Home, stations heard, messages and system have their own layout; the rest are the OLED screens enlarged. Nothing blinks or counts seconds: «Last beacon 14:32» and «Next beacon (14:47 or on turn)» with the GPS time in local time (time zone and European summer time, on the web page). It doesn't switch off: the picture stays without using power |
| Colour display | Heltec Mesh Node T114 (1.14'', 240x135), Wireless Tracker V1.1 and V2 (0.96'', 160x80) and Vision Master T190 (1.9'', 320x170), LilyGO T-Deck (2.8'', 320x240) and T-LoRa Pager (2.33'', 480x222). Own driver for ST7735S, ST7789 and ST7796 (`src/gfx_tft.cpp`): drawn with U8g2 into a 16-colour image, and only the rows that change are sent. Home, stations heard, messages and system with their own layout for each size, and colours for the mode, each station's signal, the battery, WiFi/iGate and SOS. GPS time as on the e-ink. Switches off on a timer and sets the backlight like the OLED |
| Keyboard (T-Deck and Pager) | Messages typed on the device: the messages page is a conversation, with the state of each of your messages (sending, received, rejected, no ack). B: beacon, M: messages, Enter: menu; trackball or wheel to change page (`src/keys.cpp`) |
| Configuration | JSON in internal flash, JSON-line protocol over USB (Web Serial) and BLE (Nordic UART, Web Bluetooth) |
| Telemetry charts | In the app: 7 days of what is heard from any station (`T#`) and of the answers to "Ask status" |
| Extras | APRS messages from the web, live packet monitor, settings export and import |
| ESP32 boards | Commercial Meshtastic boards with OLED, e-ink or colour display: Heltec V1–V4, LilyGO T-Beam (v0.7, v1.x, S3 Core, 1W), T3 / T-LoRa and T3-S3, Station G1–G3, Nano G1, RAK11200 and RAK3312, Heltec Wireless Paper (e-ink), Heltec Wireless Tracker V1.1 and V2, Vision Master T190, LilyGO T-Deck and T-LoRa Pager (colour), ThinkNode M2, EoRa-S3 and EoRa Hub, Icarus, BPI PicoW S3, XIAO S3 and others (`tools/boards.json`). AXP192/AXP2101 PMU on the T-Beams, Heltec V4 FEM. Installed from the web with ESP Web Tools (`.factory.bin` image) |
| Classic Bluetooth (original ESP32) | On original ESP32 boards (not S3), besides Bluetooth LE, a KISS TNC over classic Bluetooth (SPP): the official APRSdroid and almost any Android app. Uses Bluedroid (`esp32_classic_base` environment); S3 boards keep NimBLE |
| iGate (ESP32) | Separate from the mode: it adds to what the device already does without changing its beacons or what it repeats. Two-way and in any mode (tracker, digi or listen only): uploads to APRS-IS what it hears (`qAR`, skipping `TCPIP`/`NOGATE`/`RFONLY`, 30 s dupe filter) and sends to the radio, as third-party, messages for stations heard on the radio in the last 30 min. iGate beacon on APRS-IS when the device is listen only. Without internet, the radio keeps listening and retries are spaced out (30 s, 1, 2 and 5 min). WiFi and iGate icons on the display's status bar |
| Network (ESP32) | KISS TNC over TCP (port 8001, two clients; off by default, since it asks for no key) and HTTP API (port 80, with CORS and an `X-API-Key`: created by each device, or the one you set): `GET /api/status`, `POST /api/msg {"to","text"}` and `POST /api/raw {"tnc2"}`, so other websites or programs can inject messages over the radio. **JSON over WebSocket** (port 81, `ws://<ip>:81/`, key as `?key=`): the same protocol as USB and BLE, for the Android app over WiFi; enabled with the HTTP API and its key, two clients. `chirptenna-xxxx.local` name over mDNS |

</details>

## Compatible apps

| System | App | Connection | Notes |
|---|---|---|---|
| Android | [Chirptenna app](https://sqtactical.github.io/Chirptenna-APRS/app/) | Bluetooth; WiFi with the APK | Ours, an installable web app (PWA): chat with acks, General channel (bulletins), map with trails, heard stations, raw packets, SOS alert with siren and quick settings. Uses the device JSON protocol, not KISS. Open it in Chrome and "Add to Home screen", or install the APK (see below), which keeps listening with the screen off. In English and Spanish |
| iPhone / iPad | [aprs.fi](https://apps.apple.com/app/id922155038) | Bluetooth | The most tested with BLE-KISS TNCs |
| iPhone / iPad | [PocketPacket](https://apps.apple.com/app/id336500866) | Bluetooth | Paid |
| Android | [aprs.fi](https://play.google.com/store/apps/details?id=fi.aprs.android) | Bluetooth or USB (OTG) | Android 11 or later, with Google Play |
| Android | [NA7Q's APRSdroid](https://github.com/na7q/aprsdroid) | Bluetooth | Modified APRSdroid with Bluetooth LE (APK in its repository; uninstall the official one first). Work in progress |
| Android | [Official APRSdroid](https://play.google.com/store/apps/details?id=org.aprsdroid.app) | USB (OTG); Bluetooth on original ESP32 | It only talks classic Bluetooth, which original ESP32 boards have (T-Beam, Heltec V1 and V2, T3…) and nRF52840 and ESP32-S3 ones do not. Over USB: KISS protocol, USB connection |

Bluetooth is the standard BLE-KISS service, the same one CA2RXU's nRF52840 trackers use, so any app that works with them should work with Chirptenna. On the device, leave «KISS TNC over Bluetooth» ticked (it is by default); for USB, tick «KISS TNC over USB».

### Android app (APK)

The [`docs/app`](docs/app) app is also built as an APK in [`app-android/`](app-android) (Capacitor). Same app, with
Android's native Bluetooth LE and a **foreground service**: while connected it keeps listening with the screen off
(persistent "Chirptenna APRS" notification), so SOS alerts and messages arrive with the phone in your pocket.
It connects over Bluetooth or, with ESP32 boards, over **WiFi** (Config → Connection: device IP and its key, which the app stores when you connect over Bluetooth;
the board on the same network with the HTTP API enabled). SOS
uses a max-priority notification channel. On launch it reconnects to the last device.

It also works with **other firmwares** that have a Bluetooth LE TNC, such as CA2RXU's or APRS LoRa+
(EA7JRS): it detects by itself whether it's KISS (the aprs.fi service) or TNC2 (Nordic UART). With them the app
adds your callsign (Config → Connection), sends acks, retries messages and builds the beacon (with the device's GPS
or the phone's); status and settings show as "Feature not supported by this firmware". Over WiFi, with **TNC over TCP** (port 8001, KISS or TNC2; native
`TcpSocketPlugin`), it connects to CA2RXU's and APRS LoRa+'s iGates, the APRS LoRa+ tracker and Chirptenna's KISS
over TCP on ESP32.

- **Download:** from [Releases](https://github.com/sqtactical/Chirptenna-APRS/releases), the ones named "App …". Download the `.apk` on the phone, open it and allow installing from that source.
- **Guide:** the app has its own manual, in *Config → App → App guide* and
  [on the web](https://sqtactical.github.io/Chirptenna-APRS/app/help.html); the firmware manuals only summarise it.

<details>
<summary><b>Building and signing the APK</b></summary>

- **Build:** CI (`.github/workflows/android.yml`) builds it on every change to `docs/app` or `app-android`; the APK is
  a run artifact. An `app-vX.Y.Z` tag publishes an "App X.Y.Z" release with the APK.
- **Signing:** with the `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS` and
  `ANDROID_KEY_PASSWORD` secrets, releases and APKs requested by hand are signed with that key, in a separate job that does
  nothing else. The rest carry a different debug key on every build (testing only: uninstall the previous one first).
- **Locally:** Node 24, JDK 21 and the Android SDK; `cd app-android`, `npm ci`, `npm run sync` and
  `cd android && ./gradlew assembleDebug`.

</details>

## DIY nodes

Almost any Meshtastic nRF52840 node works, because Chirptenna uses the same pins. If you build your own, the easiest route is an **nRF52840 Pro Micro** (also sold as nice!nano or SuperMini) with a LoRa module and the `nrf52_promicro_diy_tcxo` firmware. That firmware detects the radio by itself and works with or without a TCXO.

### Modules

<details>
<summary><b>Pins and table of LoRa modules</b></summary>

Radio pins, the same as Meshtastic: NSS P1.13, SCK P1.11, MOSI P1.15, MISO P0.02, RST P0.09, DIO1 P0.10, BUSY P0.29 and RXEN P0.17. Modules with an external RF switch also have TXEN tied to DIO2.

| Module | Chip | Bands | Notes |
|---|---|---|---|
| EBYTE E22-xxxM22S / MM22S | SX1262 / SX1268 | 433, 868/915 | External switch: TXEN to DIO2 and RXEN to P0.17 |
| EBYTE E22-xxxM30S / M33S | SX1262 + amplifier | 433, 868/915 | Same as above. **Set «Power (dBm)» in the web page to 8 or less**, as Meshtastic recommends: it is the chip power, and the amplifier multiplies it |
| EBYTE E22P-xxxM30S | SX1262 + amplifier | 433, 868, 915 | Same wiring and the same power caution |
| EBYTE E220-900M22S | LLCC68 | 868/915 | External switch, like the E22 |
| Heltec HT-RA62 | SX1262 | 433/470, 868/915 | Internal switch: no RXEN needed |
| Ai-Thinker RA-01SH / RA-01SH-P | SX1262 without TCXO | 868/915 | Internal switch. The -P needs 5 V on VCCPA for full power |
| Seeed Wio-SX1262 | SX1262 | 868/915 | DIO2 is already tied to TXEN; its RF_SW pad (RXEN) to P0.17 |
| Waveshare Core1262-HF / -LF | SX1262 | 868/915 / 433 | Check its schematic for how the switch is wired |
| NiceRF LoRa1262 | SX1262 | 433, 868/915 | Internal switch |
| EBYTE E80-xxxM2213S | LR1121 | Sub-GHz and 2.4 GHz | Internal switch |
| Seeed Wio-LR1121 | LR1121 | Sub-GHz and 2.4 GHz | Needs its own switch table: build with `-D LR1121_MODULE_WIO` |
| HopeRF RFM95 / Ai-Thinker RA-02 | SX1276 / SX1278 | 868/915 / 433 | Untested. DIO0 on P0.29 |
| EBYTE E28-2G4M27S / M27SX | SX1280 / SX1281 | 2.4 GHz | **TXEN on P1.06** (a Chirptenna addition, not in Meshtastic) and RXEN on P0.17. It has an amplifier: keep «The SX1280 module has an amplifier» ticked in the web page, which limits the chip to 1 dBm |
| VG239 | SX1280 | 2.4 GHz | Like the E28. If your version has no amplifier, untick that box so you are not stuck at 1 dBm |
| NiceRF LoRa2021 | LR2021 | Sub-GHz and 2.4 GHz | With its own firmware, `nrf52_promicro_diy_nicerf_lr2021` |

</details>

### PCBs

<details>
<summary><b>Boards you can make</b></summary>

They all use a Pro Micro and take the `nrf52_promicro_diy_tcxo` firmware.

| PCB | Author | Modules |
|---|---|---|
| [Mesh Configurator](https://sqtactical.github.io/mesh-configurator/): Albatastic Scout, Compact and Micro, Scho Ka Mesh and FakeTec 2.4G | sqtactical | E22, E22P, E80, HT-RA62, E28, VG239. 3D configurator: pick the radio and options, and it gives you the BOM and step-by-step assembly |
| [FakeTec](https://github.com/gargomoma/fakeTec_pcb) | gargomoma | HT-RA62, RA-01SH. Heltec form factor, about 10 € |
| [xiaoWa](https://github.com/gargomoma/xiaoWa_pcb) | gargomoma | E22, E22P, E80 |
| [SlotRa](https://github.com/MagnusKos/SlotRa_PCB) | MagnusKos | HT-RA62, RA-01SH, E22, E220 |
| [BirbMesh-One](https://github.com/KokoSoft/BirbMesh-One) | KokoSoft | E22, RA-01SH-P, HT-RA62. 1 W |
| [MichTastic Node](https://github.com/Hamspiced/MichTastic_Node) | Hamspiced | E22 M30S |
| [NiceRa](https://github.com/NomDeTom/NiceRa) | NomDeTom | SX1262 modules. Its [module table](https://github.com/NomDeTom/NiceRa/blob/main/Lora_Modules.md) is very thorough |
| [Ebytastic](https://github.com/Sobollion/Ebytastic) | Sobollion | E22-900M30S / M33S, with a 5 V supply |
| [e80_promicro](https://github.com/mrekin/MeshtasticCustomBoards/tree/main/Gerbers/e80_promicro) | mrekin | E80. Its [catalogue](https://github.com/mrekin/MeshtasticCustomBoards) has more boards |

Watch out for boards that use a different Meshtastic variant, such as [easy_E22](https://github.com/brad112358/easy_E22) (`nrf52_promicro_diy-easypromicro`, with DIO1 and BUSY on other pins): they need their variant built, like any other board. See [Building](#building): all it needs is its variant folder name.

</details>

## Button

| Presses | Action |
|---|---|
| 1 | Next page (with the display off, it only turns it on) |
| 2 | Beacon now |
| 3 | GPS on / off (does nothing in "always on") |
| 4 | Next mode: Tracker → Digi → Tracker+Digi → RX only |
| 5 or more | **SOS**: 5 s countdown and Mic-E emergency beacon with the emergency symbol (`\!`). Any press cancels it. It also works without a callsign (`sos.noCall` option, on by default): it goes out as `SOSxxx` with the text "SOS sin indicativo" (or "SOS no callsign" in the English firmware) and a 10 s countdown; it is the only thing transmitted without a callsign |
| (SOS, network) | SOS always uses path `WIDE1-1,WIDE2-2` and is sent 3 times (0, 45 and 90 s; one press stops the repeats). A digi always repeats any SOS once, even when the normal rules would not, without lengthening the path |
| (SOS heard) | When someone else's SOS is heard (Mic-E *Emergency*), the display flashes with callsign, distance, bearing and coordinates, and the LED double-flashes. One press marks it as seen and it stays as the first page |
| Long (1 s) | Opens the menu. Inside: short = next option, long = change or choose. On the Messages page it opens the reader; in the reader, it opens the quick replies |
| Hold (5 s) | Power off: after 2 s the display warns, after 5 s it asks you to let go; on release it powers off (ESP32: deep sleep; nRF52: System OFF; T-Beam: the AXP cuts the power). Turn it back on with the button or RESET (PWR on the T-Beams) |

From the second press, the display shows a pop-up with one dot per press and what it will do, so you
can check it counted them right. About 350 ms after the last press the command runs, the pop-up
shows the result and the LED (`PIN_LED1`, the red one on the Pro Micro) blinks as many times as
presses were recognised, so it can also be used without a display. On boards without a display, the
long press changes the mode on release; if you hold it 5 s, the LED stays on and it powers off when
you let go.

Menu: beacon now, reply, mode, power, beacon interval, path, GPS (Off / On / Saver), display timeout,
brightness, flip display, Bluetooth, restart and exit. It closes by itself after 20 s.

## Building

<details>
<summary><b>Requirements, commands and how to add a board</b></summary>

Requirements: Python 3.10 to 3.14 (PlatformIO does not support 3.15 yet) and Git.

```bash
pip install platformio
python tools/fetch_meshtastic_variant.py --all     # downloads the variants in tools/boards.json
pio pkg install                                    # before building: this applies the DIO7 patch
pio run -e nrf52_promicro_diy_tcxo
```

English firmware: set `PLATFORMIO_BUILD_FLAGS=-DCHIRP_LANG_EN` before `pio run`.

On Windows, build from a short path (for example `C:\src\chirptenna-aprs`): with long paths the ARM
toolchain fails when creating the `.o` files.

Adding another board (use the folder name in `variants/nrf52840/`):

```bash
python tools/fetch_meshtastic_variant.py my_board --path rak_wismeshtag
python tools/fetch_meshtastic_variant.py my_lr2021 --path rak3401_lr2021 --repo jentastic
```

And add it to `tools/boards.json` so CI builds it.
If a variant does not declare a chip, `src/board.h` assumes SX1262.

Variants are downloaded from a fixed Meshtastic and Jentastic commit (`MESHTASTIC_PIN` and
`JENTASTIC_PIN` in `tools/fetch_meshtastic_variant.py`), so an upstream change does not break the
build. To try the latest version: `MESHTASTIC_REF=master` or `JENTASTIC_REF=main`.

The logo and the web icons are generated with `python tools/generar_logo_aprs.py` (numpy and
matplotlib), which writes to `docs/img/`.

The manuals are built with [Tectonic](https://tectonic-typesetting.github.io/):
`tectonic manual/manual.tex` (Spanish) and `tectonic manual/manual-en.tex` (English). Their images
are generated with `python tools/manual/pantallas_oled.py` (the OLED screens, pixel by pixel with the
U8g2 fonts; add `--lang en` for the English ones; if you change `src/display.cpp`, change it there
too) and `python tools/manual/grillos.py` (the crickets). The PDFs are in the repository and CI
publishes them on the web and in the releases.

The ESP32 manual is generated from the nRF52 one with `tools/manual/manual_esp32.py`. The screenshots in this README,
with `python tools/capturas_readme.py`; those of the app used in the manuals, with the `--manual` option.

</details>

## Web (GitHub Pages)

<details>
<summary><b>How the firmware and the web page are published</b></summary>

`docs/` is the configurator. The `.github/workflows/build.yml` action builds every board in both
languages, generates the `.uf2` files, creates `docs/firmware/manifest.json` and publishes to Pages.
With a `v*` tag it also creates a release. In the repo: *Settings → Pages → Source: GitHub Actions*.

- **First install:** download the `.uf2` → double-press RESET → drag it to the USB drive.
  The `.uf2` files are on the web, in the *releases* and, just in case, in the repository's
  [`firmware/`](firmware/) folder (CI updates it on every version).
- **Updates:** *Install → Update firmware* tab. The web asks the board to enter the serial
  bootloader (`{"cmd":"dfu","mode":"serial"}`, or the 1200-baud reset if it does not respond).
  Then the browser asks you to pick the bootloader's new port (Chrome requires that click) and writes
  `chirptenna-aprs-<board>.bin` + `.dat` (or `…-en.bin` / `.dat`), which CI extracts from the
  PlatformIO DFU package.

</details>

## Protocol (USB / BLE)

<details>
<summary><b>JSON protocol examples</b></summary>

One JSON line per message. See `src/comms.h`. Examples:

```json
{"cmd":"get"}
{"cmd":"set","config":{"callsign":"EA1ABC","ssid":9,"tx":true,"mode":"tracker"}}
{"cmd":"mode","mode":"digi"}
{"cmd":"msg","to":"EA7XYZ-7","text":"hello"}
{"cmd":"sec"}
```

With the factory PIN, over Bluetooth it only answers `hello`, `get`, `status`, `sec` and `pin`.

</details>

## Important notes

- **Without a valid callsign it never transmits**: this is the factory default.
- **LLCC68**: does not support SF12 at 125 kHz. It will not work with the European preset (SF12);
  use an SX1262.
- **LR2021**: the RAK3401 custom PA table (`LR2021_CUSTOM_PA_TABLE`, `pa_table.h` in Jentastic) and
  multi-SF have not been ported. Power uses RadioLib's default table.
- **2.4 GHz**: licence-free, the ISM band allows 100 mW EIRP (20 dBm including the antenna). With a
  licence, the 13 cm band. Avoid 2400–2410 MHz (QO-100 satellite uplink).
- **SX1280 with an amplifier (E28-2G4M27S and similar)**: the chip must not exceed **1 dBm** or the
  PA burns out. The `radio.pa24` option ("the module has an amplifier") is on by default and limits
  the SX1280 to `SX128X_PA_MAX_POWER` (1 dBm), also on first boot. Untick it only with modules
  without an amplifier (e.g. E28-2G4M12S, up to 13 dBm).
- **Power**: negative dBm are accepted down to each chip's minimum (SX126x −9, LR1121 −17 / −18 at
  2.4 GHz, LR2021 −9 / −19, SX1280 −18; SX127x from +2 on the PA_BOOST output).
- **Tocall**: `APZCHT` (experimental) is used until its own one is assigned, already
  [requested in aprs-deviceid](https://github.com/aprsorg/aprs-deviceid/issues/457).
- **nRF54L15 and nRF54LM20A** ([PM-nRF54L15](https://github.com/sqtactical/PM-nRF54L15)): experimental support in the
  [`nrf54`](https://github.com/sqtactical/Chirptenna-APRS/tree/nrf54) branch. It builds, but it has not been tested on
  hardware and is not in the installer.
- **XIAO nRF52840**: does not build for now. Its variant needs the linker script and the SoftDevice
  S140 v7 headers that Meshtastic keeps in `src/platform/nrf52/`.
- Colour displays: not yet tested on hardware. If the picture is rotated or shifted, or red and blue are swapped, it's adjusted per board in `src/gfx_tft.cpp`.

## Acknowledgements

To **EA5WA** and **EA5KGJ**, for helping to test Chirptenna APRS.

## License

AGPL-3.0-or-later (see [LICENSE](LICENSE)).

This project builds on other people's work, and says so: **[CREDITOS.md](CREDITOS.md)** (in Spanish)
details which code was taken or adapted from [Meshtastic](https://github.com/meshtastic/firmware)
(GPL-3.0) and [Jentastic](https://github.com/derpyspike/jentastic) (AGPL-3.0), which ideas come from
[CA2RXU's LoRa APRS Tracker / iGate](https://github.com/richonguzman/LoRa_APRS_Tracker) (GPL-3.0) and
[EA7JRS's APRS LoRa+](https://github.com/EA7JRS/APRS-LoRa-Plus) (GPL-3.0), and each library's
license. Thanks to all of them.
