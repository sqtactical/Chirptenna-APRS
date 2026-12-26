#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""
Descarga las variantes nRF52840 y ESP32 de Meshtastic para que Chirptenna use
exactamente el mismo pinout.

  python tools/fetch_meshtastic_variant.py --all
  python tools/fetch_meshtastic_variant.py rak4631
  python tools/fetch_meshtastic_variant.py mi_placa --path diy/nrf52_promicro_diy_tcxo -D USE_LR1121

Para cada placa genera:
  variants/<name>/variant.h, variant.cpp, rfswitch.h, pins_arduino.h (si existen)
  variants/<name>/chirptenna.ini   -> [env:<name>] para PlatformIO
  boards/<board>.json              -> definición de placa de Meshtastic (si no es de la plataforma)

En tools/boards.json, "arch" es la carpeta de Meshtastic (nrf52840 por defecto, esp32,
esp32s3...) y "env" el entorno de su platformio.ini (el primero si no se dice). En ESP32
muchos pines (I2C, reset del OLED...) van como -D en ese entorno: se copian todos menos los
de la interfaz de Meshtastic (pantallas TFT, LVGL, registro...).
"""
import argparse
import json
import os
import re
import sys
import time
import urllib.error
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
WANTED = {"variant.h", "variant.cpp", "rfswitch.h", "platformio.ini", "pins_arduino.h"}
# Sólo pasamos al build las macros de radio; el resto de USE_* son de Meshtastic
RADIO_DEFINES = {"USE_SX1262", "USE_SX1268", "USE_LLCC68", "USE_RF95", "USE_LR1121", "USE_LR2021",
                 "USE_SX1280", "LR2021_DIO7_PAEN_ALWAYS_HIGH"}
# ESP32: -D del entorno de Meshtastic que no se pasan (su interfaz, pantallas TFT/tinta, registro)
SKIP_PREFIXES = ("LV_", "LGFX", "TOUCH", "HAS_TFT", "HAS_TOUCHSCREEN", "HAS_SCREEN", "MESHTASTIC_", "USE_LOG",
                 "LOG_", "GFX_", "CONFIG_", "RADIOLIB_", "ST77", "ILI9", "TFT_", "SPI_", "VIEW_", "DISPLAY_",
                 "SCREEN_", "BRIGHTNESS", "MAP_", "RAM_SIZE", "STBI", "INPUTDRIVER", "USE_PACKET_API", "CUSTOM_",
                 "PRIVATE_HW", "USE_EINK", "EINK", "ARDUINO_USB", "BOARD_HAS_PSRAM", "CORE_DEBUG", "HAS_ETHERNET",
                 "USE_PIN_BUZZER", "PIN_BUZZER", "HAS_SDCARD", "USE_SX1302", "HAS_WIFI", "HAS_BLUETOOTH")
# "skip" de tools/boards.json: archivos de la variante que no se copian (p. ej. el variant.cpp del
# T-LoRa Pager, que enciende el expansor con una librería de Meshtastic: ya lo hace main.cpp).
# "defines" de tools/boards.json: lo que la variante de Meshtastic no trae. P.ej. el Pro Micro
# DIY añade SX1280 con TXEN en P1.06 (pin 32+6 = 38; RXEN es el P0.17 del SX126x).


def http_get(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "chirptenna-fetch"})
    tok = os.environ.get("GITHUB_TOKEN")
    if tok and "api.github.com" in url:
        req.add_header("Authorization", f"Bearer {tok}")
    # La API de GitHub corta (403/429) si se le pide mucho a la vez, p. ej. desde muchos trabajos
    # de la CI, y a veces está saturado (5xx): se espera y se reintenta
    for wait in (5, 20, 60, 120, 0):
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                return r.read()
        except urllib.error.HTTPError as e:
            if e.code not in (403, 429, 500, 502, 503, 504) or not wait:
                raise
            print(f"    GitHub responde {e.code}: reintento en {wait} s")
            time.sleep(wait)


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


def ini_sections(text: str):
    """platformio.ini -> {sección: {clave: valor}} (valores de varias líneas unidos con espacios)."""
    secs, cur, key = {}, None, None
    for raw in text.splitlines():
        line = re.split(r"\s;|^;|\s#|^#", raw, maxsplit=1)[0].rstrip()
        if not line.strip():
            continue
        m = re.match(r"^\[(.+)\]$", line.strip())
        if m:
            cur, key = m.group(1), None
            secs[cur] = {}
            continue
        if cur is None:
            continue
        if raw[:1] in (" ", "\t") and key:
            secs[cur][key] += " " + line.strip()
            continue
        m = re.match(r"^([\w.]+)\s*=\s*(.*)$", line)
        if m:
            key = m.group(1)
            secs[cur][key] = m.group(2).strip()
    return secs


def ini_get(secs, sec, key, depth=0):
    """Valor de una clave siguiendo extends dentro del mismo fichero."""
    if depth > 8 or sec not in secs:
        return None
    if key in secs[sec]:
        return secs[sec][key]
    ext = secs[sec].get("extends")
    for parent in (ext or "").split(","):
        v = ini_get(secs, parent.strip(), key, depth + 1)
        if v is not None:
            return v
    return None


def esp32_flags(text: str, env: str = None):
    """(nombre_env, board, [-D...]) del entorno de una variante ESP32 de Meshtastic."""
    secs = ini_sections(text)
    envs = [k for k in secs if k.startswith("env:")]
    if not envs:
        sys.exit("La variante no tiene ningún [env:...]")
    sec = f"env:{env}" if env else envs[0]
    if sec not in secs:
        sys.exit(f"No existe [{sec}] en la variante (hay: {', '.join(envs)})")
    board = ini_get(secs, sec, "board")

    def expand(value, depth=0):
        def sub(m):
            ref_sec, ref_key = m.group(1), m.group(2)
            if ref_sec in secs and depth < 8:
                return expand(ini_get(secs, ref_sec, ref_key) or "", depth + 1)
            return ""  # bases de Meshtastic (esp32s3_base...): no se usan
        return re.sub(r"\$\{([\w\-.]+)\.(\w+)\}", sub, value or "")

    flags = expand(ini_get(secs, sec, "build_flags"))
    defines = []
    for name, val in re.findall(r"-D\s*([A-Za-z_]\w*)(=\S+)?", flags):
        if name.startswith(SKIP_PREFIXES) or (val and ('"' in val or "\\" in val)):
            continue
        d = name + (val or "")
        if d not in defines:
            defines.append(d)
    return sec[4:], board, defines


def fetch(name: str, path: str, extra_defines, source: str = "meshtastic", arch: str = "nrf52840",
          env: str = None, skip=()):
    repo, ref = REPOS[source]
    RAW = f"https://raw.githubusercontent.com/{repo}/{ref}"
    esp = arch.startswith("esp32")
    print(f"==> {name}  ({repo}: variants/{arch}/{path})")
    dest = os.path.join(ROOT, "variants", name)
    os.makedirs(dest, exist_ok=True)
    ini_text = ""
    # Los archivos se piden uno a uno por raw.githubusercontent.com (los que no existen dan 404):
    # no gasta el cupo de la API de GitHub, que en la CI se agota con tantos trabajos
    found = 0
    for fname in sorted(WANTED - set(skip)):
        try:
            data = http_get(f"{RAW}/variants/{arch}/{path}/{fname}")
        except urllib.error.HTTPError as e:
            if e.code == 404:
                continue
            raise
        found += 1
        f = {"name": fname}
        if f["name"] == "platformio.ini":
            ini_text = data.decode("utf-8", "replace")
            with open(os.path.join(dest, "meshtastic.ini.txt"), "wb") as out:
                out.write(data)  # sólo como referencia; PlatformIO no lo lee
            continue
        with open(os.path.join(dest, f["name"]), "wb") as out:
            out.write(data)
        print(f"    {f['name']}")

    if not found:
        sys.exit(f"No encuentro la variante variants/{arch}/{path} en {repo}")
    # Cabeceras compartidas que la variante incluye por un -I a otra carpeta (p. ej.
    # station_common.h de variants/esp32s3/station-common): los #include "x.h" que no están en
    # la carpeta se buscan en esas otras (por raw, sin la API) y se copian junto a variant.h
    own = f"variants/{arch}/{path}"
    dirs = [d.rstrip("/") for d in sorted(set(re.findall(r"-I\s*(variants/[\w./-]+)", ini_text)))]
    dirs = [d for d in dirs if d != own]
    pending = []
    for fname in os.listdir(dest):
        if fname.endswith((".h", ".cpp")):
            with open(os.path.join(dest, fname), encoding="utf-8", errors="replace") as fh:
                pending += re.findall(r'#\s*include\s+"([\w.-]+\.h)"', fh.read())
    seen = set()
    while pending:
        h = pending.pop()
        if h in seen or os.path.exists(os.path.join(dest, h)):
            continue
        seen.add(h)
        for inc in dirs:
            try:
                data = http_get(f"{RAW}/{inc}/{h}")
            except urllib.error.HTTPError as e:
                if e.code == 404:
                    continue
                raise
            with open(os.path.join(dest, h), "wb") as out:
                out.write(data)
            print(f"    {h}  (de {inc})")
            pending += re.findall(r'#\s*include\s+"([\w.-]+\.h)"', data.decode("utf-8", "replace"))
            break

    if esp:
        env_name, board, defines = esp32_flags(ini_text, env)
        print(f"    entorno de Meshtastic: {env_name}")
    else:
        board, defines = parse_ini(ini_text)
    if not board:
        sys.exit(f"No encuentro 'board =' en la variante {path}")
    os.makedirs(os.path.join(ROOT, "boards"), exist_ok=True)
    try:
        bj = http_get(f"{RAW}/boards/{board}.json")
        with open(os.path.join(ROOT, "boards", f"{board}.json"), "wb") as out:
            out.write(bj)
        print(f"    boards/{board}.json")
    except urllib.error.HTTPError as e:
        if not esp or e.code != 404:
            raise
        print(f"    board {board}: de la plataforma espressif32")

    for d in extra_defines or []:
        if d not in defines:
            defines.append(d)
    flags = " ".join(f"-D{d}" for d in defines)
    # El ESP32 original tiene también Bluetooth clásico (SPP): usa Bluedroid en vez de NimBLE
    base = ("esp32_classic_base" if arch == "esp32" else "esp32_base") if esp else "nrf52_base"
    ini = (
        f"; Generado por tools/fetch_meshtastic_variant.py - no editar\n"
        f"[env:{name}]\n"
        f"extends = {base}\n"
        f"board = {board}\n"
    )
    # En ESP32 el pins_arduino.h viene de la plataforma salvo que Meshtastic traiga el suyo
    if not esp or os.path.exists(os.path.join(dest, "pins_arduino.h")):
        if esp:
            ini += "board_build.variants_dir = variants\n"
        ini += f"board_build.variant = {name}\n"
    # Pantalla e-ink (Meshtastic la marca con USE_EINK): librería GxEPD2 y CHIRP_EINK
    eink = re.search(r"-D\s*USE_EINK\b", ini_text) is not None
    # Pantalla a color por SPI (sus pines en variant.h): CHIRP_TFT, controlador propio (gfx_tft.cpp)
    vh = ""
    if os.path.exists(os.path.join(dest, "variant.h")):
        with open(os.path.join(dest, "variant.h"), encoding="utf-8", errors="replace") as f:
            vh = f.read()
    tft = not eink and re.search(r"#define\s+(ST7735_CS|ST7789_CS|ST7789_NSS|ST7796_CS)\b", vh) is not None
    extra = (" -DCHIRP_EINK" if eink else "") + (" -DCHIRP_TFT" if tft else "")
    ini += (
        f"build_flags = ${{{base}.build_flags}} -Ivariants/{name} "
        f"-DCHIRP_BOARD_NAME=\\\"{name}\\\" {flags}{extra}\n"
    )
    if eink:
        ini += f"lib_deps = ${{{base}.lib_deps}} ${{eink.lib_deps}}\n"
    with open(os.path.join(dest, "chirptenna.ini"), "w", encoding="utf-8") as out:
        out.write(ini)
    print(f"    chirptenna.ini  (board={board}, defines={defines})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("name", nargs="?")
    ap.add_argument("--path", help="ruta bajo variants/<arch> en Meshtastic")
    ap.add_argument("--arch", default="nrf52840", help="nrf52840, esp32, esp32s3...")
    ap.add_argument("--env", help="entorno del platformio.ini de Meshtastic (ESP32)")
    ap.add_argument("-D", dest="defines", action="append", default=[])
    ap.add_argument("--all", action="store_true", help="todas las de tools/boards.json")
    ap.add_argument("--only", help="con --all, solo esta placa (la CI baja solo la que compila)")
    ap.add_argument("--repo", choices=list(REPOS), default="meshtastic")
    a = ap.parse_args()

    if a.all:
        with open(os.path.join(ROOT, "tools", "boards.json"), encoding="utf-8") as f:
            for b in json.load(f):
                if a.only and b["name"] != a.only:
                    continue
                fetch(b["name"], b.get("path", b["name"]), b.get("defines"), b.get("repo", "meshtastic"),
                      b.get("arch", "nrf52840"), b.get("env"), b.get("skip", ()))
    elif a.name:
        fetch(a.name, a.path or a.name, a.defines, a.repo, a.arch, a.env)
    else:
        ap.print_help()


if __name__ == "__main__":
    main()
