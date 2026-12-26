#!/usr/bin/env python3
# trunk-ignore-all(ruff/F821)
# trunk-ignore-all(flake8/F821): For SConstruct imports
#
# The platform merges the bootloader of the board's framework variant (nrf54l15dk) into firmware.hex.
# That one reads its DFU button on P1.13, which is BUSY or the battery divider here, and has its console
# on other pins. Use the build for this board instead (nRF54_Bootloader v0.3.0, s145 9.0.0).
import os
import shutil

Import("env")

# Rev G has the USB chip and button of the CH32V203 board, so it shares its bootloader
name = env["PIOENV"].replace("_e80", "_ch32v203") + "_bootloader.hex"
path = os.path.join(
    env.subst("$PROJECT_DIR"), "variants", "promicro_nrf54l15", "bootloader", name
)
if not os.path.isfile(path):
    raise FileNotFoundError(path)

# Se usa una copia en la carpeta de compilación: srec_cat no abre rutas de más de 260 letras en Windows
build_dir = env.subst("$BUILD_DIR")
os.makedirs(build_dir, exist_ok=True)
path = shutil.copy(path, os.path.join(build_dir, "bootloader.hex"))
env.Replace(DFUBOOTHEX=path, MERGEBOOTHEX='"%s" -intel' % path)
print("Bootloader: " + name)
