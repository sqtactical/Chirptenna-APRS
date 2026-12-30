# SPDX-License-Identifier: AGPL-3.0-or-later
# Prueba en el PC, con el código real del firmware:  python tools/prueba_admin.py
#   prueba_admin.cpp   firma y sesión de la administración por radio, con un atacante
#   prueba_vault.cpp   claves guardadas en dos copias, cortando la corriente en cada escritura
#   prueba_ble.cpp     envío por Bluetooth sin perder trozos
# Vale g++, clang++ o Visual Studio (Build Tools).
import glob
import os
import shutil
import subprocess
import sys
import tempfile

AQUI = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(AQUI, "..", "src")
PRUEBAS = {"prueba_admin.cpp": ["crypto.cpp", "admin_link.cpp"], "prueba_vault.cpp": ["crypto.cpp"], "prueba_ble.cpp": []}


def compila(fuentes, exe, tmp):
    for cc in ("g++", "clang++"):
        if shutil.which(cc):
            return subprocess.call([cc, "-std=c++17", "-O2", "-Wall", "-Wextra", "-o", exe] + fuentes)
    vc = glob.glob(r"C:\Program Files*\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvarsall.bat")
    if not vc:
        sys.exit("No hay compilador de C++ (g++, clang++ o Visual Studio)")
    bat = os.path.join(tmp, "c.bat")
    with open(bat, "w") as f:
        f.write('@call "%s" x64 >nul 2>nul\n@cl /nologo /std:c++17 /O2 /W3 /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS /Fe"%s" /Fo"%s\\\\" %s\n'
                % (vc[-1], exe, tmp, " ".join('"%s"' % x for x in fuentes)))
    return subprocess.call(["cmd", "/c", bat])


mal = 0
for prueba, usa in PRUEBAS.items():
    ruta = os.path.join(AQUI, prueba)
    if not os.path.exists(ruta):
        continue
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "p.exe")
        if compila([ruta] + [os.path.join(SRC, u) for u in usa], exe, tmp):
            sys.exit("no compila: " + prueba)
        print(prueba, flush=True)
        mal |= subprocess.call([exe])
sys.exit(mal)
