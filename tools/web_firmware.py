#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""
Firmware que ofrece el instalador web (lo usa la CI al publicar la web).

  python tools/web_firmware.py docs/firmware 0.2.7

Escribe docs/firmware/manifest.json con lo que acaba de compilar la CI. Si hay publicada una
beta más nueva que esa versión, la descarga en docs/firmware/beta/, con su propio manifest.json,
y la apunta en el principal ("beta": "0.2.8-beta.2"). Si algo falla con la beta, la web se
publica sin ella.
"""
import json
import os
import re
import shutil
import struct
import subprocess
import sys

REPO = os.environ.get("GITHUB_REPOSITORY", "sqtactical/Chirptenna-APRS")
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PREFIX = "chirptenna-aprs-"


def write_manifest(d, version, **extra):
    """Una entrada por placa; file/bin/dat son los de español (webs antiguas en caché) y langs
    tiene los de cada idioma (chirptenna-aprs-<placa>.uf2 y …-<placa>-en.uf2). ESP32: "arch"
    (esp32, esp32s3) y "factory" (imagen completa para grabar desde la web)."""
    with open(os.path.join(ROOT, "tools", "boards.json"), encoding="utf-8") as f:
        arch = {b["name"]: b.get("arch", "nrf52840") for b in json.load(f)}
    boards = {}
    for f in sorted(x for x in os.listdir(d) if x.endswith((".uf2", ".factory.bin"))):
        stem = f[:-4] if f.endswith(".uf2") else f[:-len(".factory.bin")]
        name, lang = stem[len(PREFIX):], "es"
        if name.endswith("-en"):
            name, lang = name[:-3], "en"
        if f.endswith(".uf2"):
            e = {"file": f}
            if all(os.path.exists(os.path.join(d, stem + x)) for x in (".bin", ".dat")):
                e["bin"], e["dat"] = stem + ".bin", stem + ".dat"
        else:
            e = {"factory": f}
        b = boards.setdefault(name, {"name": name, "arch": arch.get(name, "nrf52840"), "langs": {}})
        b["langs"][lang] = e
        if lang == "es":
            b.update(e)
    with open(os.path.join(d, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump({"version": version, **extra, "boards": list(boards.values())}, f, indent=2)
    return len(boards)


def crc16(data):
    """El de Nordic (CCITT, 0xFFFF), como en adafruit-nrfutil."""
    crc = 0xFFFF
    for b in data:
        crc = (crc >> 8 & 0xFF) | (crc << 8 & 0xFF00)
        crc ^= b
        crc ^= (crc & 0xFF) >> 4
        crc ^= crc << 12 & 0xFFFF
        crc ^= (crc & 0xFF) << 5
    return crc & 0xFFFF


def uf2_to_bin(data):
    out, addr = bytearray(), None
    for i in range(0, len(data), 512):
        m0, m1, _, a, n = struct.unpack_from("<5I", data, i)
        if m0 != 0x0A324655 or m1 != 0x9E5D5157 or (addr is not None and a != addr):
            raise ValueError("UF2 dañado o con huecos")
        out += data[i + 32:i + 32 + n]
        addr = a + n
    return bytes(out)


def dfu_files(uf2, stable_dat):
    """.bin y .dat de la actualización por USB, que no van en la release. El .dat es el de la
    estable de la misma placa (chip y SoftDevice) con el CRC del firmware nuevo."""
    fw = uf2_to_bin(uf2)
    return fw, stable_dat[:-2] + struct.pack("<H", crc16(fw))


def ver(v):
    m = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)(?:-beta\.(\d+))?", v)
    # la final va detrás de sus betas
    return tuple(int(x) for x in m.groups()[:3]) + (int(m[4]) if m[4] else 1 << 30,) if m else None


def gh(*args):
    return subprocess.run(["gh", *args], check=True, capture_output=True, text=True, encoding="utf-8").stdout


def add_beta(d, stable):
    rels = json.loads(gh("api", f"repos/{REPO}/releases?per_page=50"))
    tags = [r["tag_name"] for r in rels
            if r["prerelease"] and not r["draft"] and r["tag_name"].startswith("v") and ver(r["tag_name"])]
    tag = max(tags, key=ver, default=None)
    if not tag or ver(tag) <= ver(stable):
        print("Sin beta más nueva que la", stable)
        return None
    b = os.path.join(d, "beta")
    os.makedirs(b)
    gh("release", "download", tag, "-R", REPO, "-D", b, "-p", PREFIX + "*.uf2", "-p", PREFIX + "*.factory.bin")
    for f in os.listdir(b):
        dat = os.path.join(d, f[:-4] + ".dat")
        if f.endswith(".uf2") and os.path.exists(dat):
            with open(os.path.join(b, f), "rb") as u, open(dat, "rb") as s:
                files = dfu_files(u.read(), s.read())
            for ext, data in zip((".bin", ".dat"), files):
                with open(os.path.join(b, f[:-4] + ext), "wb") as o:
                    o.write(data)
    n = write_manifest(b, tag[1:])
    if not n:
        raise ValueError("la beta no trae firmware")
    print("Beta", tag, "con", n, "placas")
    return tag[1:]


if __name__ == "__main__":
    folder, version = sys.argv[1:3]
    beta = None
    try:
        beta = add_beta(folder, version)
    except Exception as e:  # la estable se publica igual
        print("::warning::La web sale sin la beta:", e)
        shutil.rmtree(os.path.join(folder, "beta"), ignore_errors=True)
    print("Estable", version, "con", write_manifest(folder, version, **({"beta": beta} if beta else {})), "placas")
