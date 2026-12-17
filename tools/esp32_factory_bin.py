# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
# PlatformIO (post): junta bootloader, tabla de particiones, boot_app0 y firmware en un solo
# firmware.factory.bin que se graba en la dirección 0x0 (instalación desde la web o con
# esptool write_flash 0x0 ...). El firmware.bin normal sigue sirviendo para actualizar.
import os
import subprocess

Import("env")  # noqa: F821  (lo define PlatformIO)


def merge(source, target, env):
    build = env.subst("$BUILD_DIR")
    prog = env.subst("$PROGNAME")
    app = os.path.join(build, prog + ".bin")
    out = os.path.join(build, prog + ".factory.bin")
    mcu = env.BoardConfig().get("build.mcu", "esp32")
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
    parts = []
    for off, path in env.get("FLASH_EXTRA_IMAGES", []):
        parts += [env.subst(off), env.subst(path)]
    parts += [env.subst("$ESP32_APP_OFFSET") or "0x10000", app]
    cmd = [env.subst("$PYTHONEXE"), esptool, "--chip", mcu, "merge_bin", "-o", out,
           "--flash_mode", "keep", "--flash_freq", "keep", "--flash_size", "keep"] + parts
    print("Imagen completa:", out)
    subprocess.check_call(cmd)


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge)  # noqa: F821
