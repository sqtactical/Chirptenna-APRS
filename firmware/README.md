# Firmware precompilado

Copia del firmware estable de cada placa, por si la web o las *releases* no están disponibles. La forma
normal de instalar y actualizar es el configurador: https://sqtactical.github.io/Chirptenna-APRS/

Cada fichero se llama como su placa. Los que acaban en `-en` llevan la pantalla, el menú y los mensajes en
**inglés**; los demás, en español. La configuración es la misma en los dos.

| Fichero | Placas |
|---|---|
| `chirptenna-aprs-<placa>.uf2` | nRF52840: RAK4631, RAK3401 con LR2021, Pro Micro DIY, LilyGO T-Echo y Heltec T114 |
| `chirptenna-aprs-<placa>.factory.bin` | ESP32 y ESP32-S3: Heltec, LilyGO, Station, Nano, RAK11200, RAK3312 y otras |

## Instalar en nRF52840

1. Conecta la placa por USB y pulsa **dos veces RESET**: aparece una unidad USB.
2. Arrastra el `.uf2` de tu placa a esa unidad. La placa se reinicia sola con el firmware nuevo.
3. Abre el configurador web, conéctate por USB o Bluetooth y pon tu indicativo: **sin indicativo el
   equipo solo escucha**.

La configuración se guarda aparte y sobrevive a las actualizaciones.

## Instalar en ESP32

Graba el `.factory.bin` de tu placa en la dirección `0x0`, por ejemplo con
[esptool-js](https://espressif.github.io/esptool-js/) en Chrome o Edge. Después, pon tu indicativo en el
configurador web.

Estos ficheros se generan con el código de este repositorio (ver [CREDITOS.md](../CREDITOS.md) para el
código de terceros que incluyen y sus licencias). Cuando se publica una versión con tag `v*`, la CI los
sustituye por los de esa versión.
