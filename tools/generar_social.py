# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Imagen para la vista previa en redes (GitHub «Social preview»): 1280 × 640 px, fondo oscuro, logo y lema.
Mismo estilo que la de Chirptenna Wire.

    python tools/generar_social.py      ->  docs/img/social-preview.png

Necesita Pillow y matplotlib (de donde saca las fuentes DejaVu); el logo sale de tools/generar_logo_aprs.py.
GitHub recomienda 1280 × 640 y menos de 1 MB; deja ~40 px de margen porque algunas redes recortan los bordes.
"""
import os

import matplotlib
from PIL import Image, ImageDraw, ImageFont

IMG = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs", "img")
FUENTES = os.path.join(matplotlib.get_data_path(), "fonts", "ttf")
FONDO, TINTA, SUAVE, COBRE = (20, 24, 26), (233, 238, 233), (154, 167, 160), (200, 137, 43)


def main() -> None:
    lienzo = Image.new("RGB", (1280, 640), FONDO)
    logo = Image.open(os.path.join(IMG, "logo-aprs-oscuro.png")).convert("RGBA")
    ancho = 1000
    logo = logo.resize((ancho, round(logo.height * ancho / logo.width)), Image.LANCZOS)
    x = (1280 - ancho) // 2
    lienzo.paste(logo, (x, 64), logo)
    d = ImageDraw.Draw(lienzo)
    negrita = ImageFont.truetype(os.path.join(FUENTES, "DejaVuSans-Bold.ttf"), 38)
    normal = ImageFont.truetype(os.path.join(FUENTES, "DejaVuSans.ttf"), 28)
    d.text((640, 410), "Firmware LoRa APRS para nRF52840", font=negrita, fill=TINTA, anchor="mm")
    d.text((640, 470), "Tracker y digi  ·  SX126x · LR1121 · LR2021 · SX1280  ·  config. web",
           font=normal, fill=SUAVE, anchor="mm")
    d.rectangle((140, 535, 1140, 538), fill=COBRE)
    d.text((640, 585), "github.com/sqtactical/Chirptenna-APRS", font=normal, fill=SUAVE, anchor="mm")
    destino = os.path.join(IMG, "social-preview.png")
    lienzo.save(destino, optimize=True)
    print(destino, os.path.getsize(destino) // 1024, "KB")


if __name__ == "__main__":
    main()
