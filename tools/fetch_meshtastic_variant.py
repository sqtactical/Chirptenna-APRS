#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""
Descarga las variantes nRF52840 de Meshtastic para que Chirptenna use
exactamente el mismo pinout.

  python tools/fetch_meshtastic_variant.py --all
  python tools/fetch_meshtastic_variant.py rak4631
  python tools/fetch_meshtastic_variant.py mi_placa --path diy/nrf52_promicro_diy_tcxo -D USE_LR1121

Para cada placa genera:
  variants/<name>/variant.h, variant.cpp, rfswitch.h (si existe)
  variants/<name>/chirptenna.ini   -> [env:<name>] para PlatformIO
  boards/<board>.json              -> definición de placa de Meshtastic
"""
import argparse
import json
import os
import re
import sys
import urllib.request

# Repos de origen: Meshtastic, o Jentastic para placas con LR2021 ("repo": "jentastic").
# Fijados a un commit para que un cambio aguas arriba no rompa el build sin avisar;
# para actualizar, cambia el hash (o prueba antes con MESHTASTIC_REF=master / JENTASTIC_REF=main).
MESHTASTIC_PIN = "6d41e279f1f51bd59f687b9d441c1bf47b1594fc"  # master, 2026-08-20
JENTASTIC_PIN = "68ffc0c90b5b5c97729539c803c7bf038511c71c"  # main, 2026-12-04
REPOS = {
    "meshtastic": ("meshtastic/firmware", os.environ.get("MESHTASTIC_REF", MESHTASTIC_PIN)),
    "jentastic": ("derpyspike/jentastic", os.environ.get("JENTASTIC_REF", JENTASTIC_PIN)),
}
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WANTED = {"variant.h", "variant.cpp", "rfswitch.h", "platformio.ini"}
# Sólo pasamos al build las macros de radio; el resto de USE_* son de Meshtastic
RADIO_DEFINES = {"USE_SX1262", "USE_SX1268", "USE_LLCC68", "USE_RF95", "USE_LR1121", "USE_LR2021",
                 "USE_SX1280", "LR2021_DIO7_PAEN_ALWAYS_HIGH"}
# "defines" de tools/boards.json: lo que la variante de Meshtastic no trae. P.ej. el Pro Micro
# DIY añade SX1280 con TXEN en P1.06 (pin 32+6 = 38; RXEN es el P0.17 del SX126x).


def http_get(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "chirptenna-fetch"})
    tok = os.environ.get("GITHUB_TOKEN")
    if tok and "api.github.com" in url:
        req.add_header("Authorization", f"Bearer {tok}")
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()


def parse_ini(text: str):
    """Devuelve (board, [defines USE_*]) del primer [env:...] de la variante."""
    board = None
    defines = []
    for line in text.splitlines():
        line = line.split(";")[0].strip()
        m = re.match(r"board\s*=\s*(\S+)", line)
        if m and board is None:
            board = m.group(1)
        for d in re.findall(r"-D\s*([A-Z0-9_]+)", line):
            if d in RADIO_DEFINES and d not in defines:
                defines.append(d)
    return board, defines


def fetch(name: str, path: str, extra_defines, source: str = "meshtastic"):
    repo, ref = REPOS[source]
    RAW = f"https://raw.githubusercontent.com/{repo}/{ref}"
    API = f"https://api.github.com/repos/{repo}/contents"
    print(f"==> {name}  ({repo}: variants/nrf52840/{path})")
    listing = json.loads(http_get(f"{API}/variants/nrf52840/{path}?ref={ref}"))
    dest = os.path.join(ROOT, "variants", name)
    os.makedirs(dest, exist_ok=True)
    ini_text = ""
    for f in listing:
        if f.get("type") != "file" or f["name"] not in WANTED:
            continue
        data = http_get(f["download_url"])
        if f["name"] == "platformio.ini":
            ini_text = data.decode("utf-8", "replace")
            with open(os.path.join(dest, "meshtastic.ini.txt"), "wb") as out:
                out.write(data)  # sólo como referencia; PlatformIO no lo lee
            continue
        with open(os.path.join(dest, f["name"]), "wb") as out:
            out.write(data)
        print(f"    {f['name']}")

    board, defines = parse_ini(ini_text)
    if not board:
        sys.exit(f"No encuentro 'board =' en la variante {path}")
    os.makedirs(os.path.join(ROOT, "boards"), exist_ok=True)
    bj = http_get(f"{RAW}/boards/{board}.json")
    with open(os.path.join(ROOT, "boards", f"{board}.json"), "wb") as out:
        out.write(bj)
    print(f"    boards/{board}.json")

    for d in extra_defines or []:
        if d not in defines:
            defines.append(d)
    flags = " ".join(f"-D{d}" for d in defines)
    ini = (
        f"; Generado por tools/fetch_meshtastic_variant.py - no editar\n"
        f"[env:{name}]\n"
        f"extends = nrf52_base\n"
        f"board = {board}\n"
        f"board_build.variant = {name}\n"
        f"build_flags = ${{nrf52_base.build_flags}} -Ivariants/{name} "
        f"-DCHIRP_BOARD_NAME=\\\"{name}\\\" {flags}\n"
    )
    with open(os.path.join(dest, "chirptenna.ini"), "w", encoding="utf-8") as out:
        out.write(ini)
    print(f"    chirptenna.ini  (board={board}, defines={defines})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("name", nargs="?")
    ap.add_argument("--path", help="ruta bajo variants/nrf52840 en Meshtastic")
    ap.add_argument("-D", dest="defines", action="append", default=[])
    ap.add_argument("--all", action="store_true", help="todas las de tools/boards.json")
    ap.add_argument("--repo", choices=list(REPOS), default="meshtastic")
    a = ap.parse_args()

    if a.all:
        with open(os.path.join(ROOT, "tools", "boards.json"), encoding="utf-8") as f:
            for b in json.load(f):
                fetch(b["name"], b.get("path", b["name"]), b.get("defines"), b.get("repo", "meshtastic"))
    elif a.name:
        fetch(a.name, a.path or a.name, a.defines, a.repo)
    else:
        ap.print_help()


if __name__ == "__main__":
    main()
