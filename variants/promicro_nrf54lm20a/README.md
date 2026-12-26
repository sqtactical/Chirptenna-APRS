# Chirptenna para PM-nRF54L15 rev E y F, con nRF54LM20A (experimental)

> **Compila, pero no se ha probado en ninguna placa.** Las propias
> [PM-nRF54L15](https://github.com/sqtactical/PM-nRF54L15) están sin fabricar.
> Además, el soporte de este chip no está integrado en Meshtastic: se usan ramas de terceros
> fijadas a versiones concretas ([#12130](https://github.com/meshtastic/firmware/pull/12130)).

| Placa | Entorno |
|---|---|
| Rev E, E-NC y MaxMicro E (módulo Minew) | `promicro_nrf54lm20a_module` |
| Rev F, F-NC y MaxMicro F (chip desnudo) | `promicro_nrf54lm20a_chip` |

No mezcles los dos firmwares: los pines son distintos.

## Grabar

- **La primera vez**, `firmware.hex` con una sonda SWD: lleva el cargador, el SoftDevice y el firmware.
- **Después, por USB**: mantén pulsado el botón (pin 100) al encender y copia `firmware.uf2` en la
  unidad que aparece (`PM54E-BOOT` o `PM54F-BOOT`).

El botón de actualizar de la web todavía no conoce estas placas.

## Diferencias con el nRF54L15

- USB propio, como el nRF52840: la web se conecta por él, y sabe si hay USB conectado.
- No hay sitio para la copia aparte de la configuración: su sistema de ficheros ocupa toda la zona
  reservada. La protege la forma de guardar, que deja entera la vieja o la nueva si se corta la corriente.

Qué probar primero: lo mismo que en la [nRF54L15](../promicro_nrf54l15/README.md#qué-probar-primero),
más el USB y la grabación del `.uf2`.

## Origen

`variant.h`, `variant.cpp`, la definición de la placa, `tinyusb.py` y los cargadores de
`bootloader/` salen de `firmware/meshtastic.patch` de PM-nRF54L15: GPL-3.0, y MIT los cargadores
([nRF54_Bootloader](https://github.com/cvaldess/nRF54_Bootloader) v0.5.0-lm20dk.1).
