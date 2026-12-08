# Firmware precompilado

Copia de los `.uf2` de cada placa, por si la web o las *releases* no están disponibles. La forma
normal de instalar y actualizar es el configurador: https://sqtactical.github.io/Chirptenna-APRS/

> **Versión 0.1.1 (beta 1): compilada pero aún no probada en hardware real.** Úsala sabiendo que
> puede tener fallos y cuéntanos cómo va en un *issue*.

| Fichero | Placa |
|---|---|
| `chirptenna-aprs-rak4631.uf2` | RAK4631 (WisBlock, SX1262) |
| `chirptenna-aprs-rak3401_lr2021.uf2` | RAK3401 con LR2021 (variante de Jentastic) |
| `chirptenna-aprs-nrf52_promicro_diy_tcxo.uf2` | Pro Micro DIY con SX1262 / LR1121 / SX1280 (TCXO) |
| `chirptenna-aprs-nrf52_promicro_diy_nicerf_lr2021.uf2` | Pro Micro DIY con NiceRF LR2021 |
| `chirptenna-aprs-t-echo.uf2` | LilyGO T-Echo (sin pantalla: no maneja e-ink) |
| `chirptenna-aprs-heltec_mesh_node_t114.uf2` | Heltec Mesh Node T114 (sin pantalla: no maneja TFT) |

## Instalar

1. Conecta la placa por USB y pulsa **dos veces RESET**: aparece una unidad USB.
2. Arrastra el `.uf2` de tu placa a esa unidad. La placa se reinicia sola con el firmware nuevo.
3. Abre el configurador web, conéctate por USB o Bluetooth y pon tu indicativo: **sin indicativo el
   equipo solo escucha**.

La configuración se guarda aparte y sobrevive a las actualizaciones.

Estos ficheros se generan con el código de este repositorio (ver [CREDITOS.md](../CREDITOS.md) para el
código de terceros que incluyen y sus licencias). Cuando se publica una versión con tag `v*`, la CI los
sustituye por los de esa versión.
