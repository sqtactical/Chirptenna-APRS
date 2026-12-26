# Chirptenna para PM-nRF54L15 (experimental)

> **Compila, pero no se ha probado en ninguna placa.** Las propias
> [PM-nRF54L15](https://github.com/sqtactical/PM-nRF54L15) están sin fabricar.

| Placa | Entorno |
|---|---|
| Rev D, D-NC y MaxMicro D (CH32V203) | `promicro_nrf54l15_ch32v203` |
| Rev C.2, C.2-NC y MaxMicro C.2 (STM32C071) | `promicro_nrf54l15_stm32c071` |
| Rev G, con LR2021 | `promicro_nrf54l15_e80` |

Las rev E y F (nRF54LM20A) están en [`promicro_nrf54lm20a`](../promicro_nrf54lm20a/README.md).

## Compilar y grabar

```sh
pio run -e promicro_nrf54l15_ch32v203
pyocd load -t nrf54l --erase chip .pio/build/promicro_nrf54l15_ch32v203/firmware.hex
```

`firmware.hex` lleva el cargador de arranque, el SoftDevice y el firmware. `--erase chip` borra
también la configuración. El botón de actualizar de la web todavía no conoce estas placas.

## Diferencias con el nRF52840

- No tiene USB: la web se conecta por el puerto serie del chip USB, a 115200, o por Bluetooth.
- El GPS va por la UARTE22 (`SerialGPS`), porque `Serial1` es la consola.
- La configuración se guarda en un fichero nuevo que luego sustituye al viejo de una vez. La copia está en la página `0x14E000`, que el cargador reserva y nadie usa.
- No sabe si hay USB conectado, así que con batería baja se duerme aunque lo esté.
- El LR2021 usa la tabla de potencia de RadioLib, no la de `pa_table.h` de Meshtastic.

## Qué probar primero

1. Arranque, LED y consola serie.
2. Detección de la radio, y un paquete en cada sentido con otro equipo.
3. Bluetooth: web y app.
4. Guardar la configuración, reiniciar y comprobar que sigue; después, cortando la alimentación al guardar.
5. GPS y lectura de la batería.
6. Apagar y encender con el botón: no debe quedarse en modo DFU.
7. Batería baja en dos escalones, y consumo dormido.

## Origen

`variant.h`, `variant.cpp`, `rfswitch.h`, la definición de la placa, `use_board_bootloader.py`
(adaptado) y los cargadores de `bootloader/` salen de `firmware/meshtastic.patch` de PM-nRF54L15:
GPL-3.0, y MIT los cargadores ([nRF54_Bootloader](https://github.com/meshtastic/nRF54_Bootloader) v0.3.0).
