#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
# 1. Mete en firmware.hex el cargador de esta placa: el de la plataforma es el de la placa de
#    Nordic, con otros botones y LED.
# 2. Genera el .uf2, solo con el firmware (userfirmware.hex): el cargador rechaza lo demás.
import os
import shutil
import struct

Import("env")

FAMILY = 0x9EEA6BF9  # la del cargador del nRF54LM20; no hay una oficial

name = env["PIOENV"] + "_bootloader.hex"
path = os.path.join(env.subst("$PROJECT_DIR"), "variants", "promicro_nrf54lm20a", "bootloader", name)
if not os.path.isfile(path):
    raise FileNotFoundError(path)
# Se usa una copia en la carpeta de compilación: srec_cat no abre rutas de más de 260 letras en Windows
build_dir = env.subst("$BUILD_DIR")
os.makedirs(build_dir, exist_ok=True)
path = shutil.copy(path, os.path.join(build_dir, "bootloader.hex"))
env.Replace(DFUBOOTHEX=path, MERGEBOOTHEX='"%s" -intel' % path)
print("Bootloader: " + name)


def hex_to_uf2(source, target, env):
    pages, base = {}, 0
    with open(target[0].get_abspath()) as f:
        for line in f:
            rec = bytes.fromhex(line.strip()[1:])
            n, addr, kind, data = rec[0], rec[1] << 8 | rec[2], rec[3], rec[4:-1]
            if sum(rec) & 0xFF or len(data) != n:
                raise ValueError("línea dañada en el .hex")
            if kind == 4:
                base = int.from_bytes(data, "big") << 16
            elif kind == 2:
                base = int.from_bytes(data, "big") << 4
            elif kind == 0:
                for i, b in enumerate(data):
                    a = base + addr + i
                    pages.setdefault(a & ~0xFF, bytearray(b"\xff" * 256))[a & 0xFF] = b
    out = env.subst("$BUILD_DIR/${PROGNAME}.uf2")
    with open(out, "wb") as f:
        for i, a in enumerate(sorted(pages)):
            head = struct.pack("<8I", 0x0A324655, 0x9E5D5157, 0x2000, a, 256, i, len(pages), FAMILY)
            f.write(head + bytes(pages[a]) + bytes(220) + struct.pack("<I", 0x0AB16F30))
    print("UF2: %s (%d bloques desde 0x%X)" % (os.path.basename(out), len(pages), min(pages)))


env.AddPostAction("$BUILD_DIR/userfirmware.hex", hex_to_uf2)
