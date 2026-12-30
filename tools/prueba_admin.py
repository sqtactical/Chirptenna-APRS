# SPDX-License-Identifier: AGPL-3.0-or-later
# Prueba en el PC, con el código real del firmware:  python tools/prueba_admin.py
#   prueba_admin.cpp   firma y sesión de la administración por radio, con un atacante
#   prueba_vault.cpp   claves guardadas en dos copias, cortando la corriente en cada escritura
#   prueba_repeticion.cpp  repetir lo grabado no tiene al nodo transmitiendo ni deja fuera a nadie
#   prueba_ble.cpp     envío por Bluetooth sin perder trozos
#   prueba_aprs.cpp    paquetes hostiles, digi y límites de los ajustes
# Vale g++, clang++ o Visual Studio (Build Tools).
import glob
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

AQUI = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(AQUI, "..", "src")
PC = os.path.join(AQUI, "pc")
PRUEBAS = {
    "prueba_admin.cpp": ["crypto.cpp", "admin_link.cpp"],
    "prueba_repeticion.cpp": ["crypto.cpp", "admin_link.cpp"],
    "prueba_vault.cpp": ["crypto.cpp"],
    "prueba_ble.cpp": [],
    "prueba_aprs.cpp": ["aprs.cpp", "digi.cpp", "kiss.cpp"],
}


def orden(fuentes, exe, tmp):
    for cc in ("g++", "clang++"):
        if shutil.which(cc):
            return [cc, "-std=c++17", "-O2", "-Wall", "-Wextra", "-I", PC, "-o", exe] + fuentes
    vc = glob.glob(r"C:\Program Files*\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvarsall.bat")
    if not vc:
        sys.exit("No hay compilador de C++ (g++, clang++ o Visual Studio)")
    bat = os.path.join(tmp, "c.bat")
    with open(bat, "w") as f:
        f.write('@call "%s" x64 >nul 2>nul\n@cl /nologo /std:c++17 /O2 /W3 /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS /I"%s" /Fe"%s" /Fo"%s\\\\" %s\n'
                % (vc[-1], PC, exe, tmp, " ".join('"%s"' % x for x in fuentes)))
    return ["cmd", "/c", bat]


def prueba(nombre):
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "p.exe")
        fuentes = [os.path.join(AQUI, nombre)] + [os.path.join(SRC, u) for u in PRUEBAS[nombre]]
        c = subprocess.run(orden(fuentes, exe, tmp), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if c.returncode:
            return nombre, 1, "no compila\n" + c.stdout.decode("utf-8", "replace")
        r = subprocess.run([exe], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return nombre, r.returncode, r.stdout.decode("utf-8", "replace")


mal = 0
with ThreadPoolExecutor(3) as grupo:
    for nombre, codigo, texto in grupo.map(prueba, PRUEBAS):
        print("%s: %s\n%s" % (nombre, "MAL (%d)" % codigo if codigo else "bien", texto), flush=True)
        mal |= codigo != 0
sys.exit(mal)
