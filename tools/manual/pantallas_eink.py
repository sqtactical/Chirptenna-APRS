# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Pantallas e-ink del manual (Heltec Wireless Paper 250x122 y LilyGO T-Echo 200x200), con las fuentes
reales de U8g2, como pantallas_oled.py. Repiten la disposición de las páginas e-ink de src/display.cpp.

    python tools/manual/pantallas_eink.py <u8g2_fonts.c> [--lang en]
        ->  manual/img/eink/*.png (español) o manual/img/eink-en/*.png (inglés)
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pantallas_oled import Fuente, cargar_fuente, ICON_GPS, ICON_BT, ICON_WIFI, ICON_MSG  # noqa: E402


LANG = "es"
EN = {
    "Última baliza": "Last beacon", "Siguiente baliza": "Next beacon", "Siguiente": "Next",
    "(14:47 o al girar)": "(14:47 or on turn)", "Oído: EA4XYZ-9  12 km  14:30": "Heard: EA4XYZ-9  12 km  14:30",
    "Oído: EA4XYZ-9  12 km": "Heard: EA4XYZ-9  12 km", "a las 14:30": "at 14:30",
    "Estaciones oídas": "Stations heard", "SO": "SW", "De EB1QRS-7": "From EB1QRS-7",
    "Estoy en el refugio, bajamos": "At the hut, heading down", "a las 18h. Cambio y corto": "at 6pm. Over and out",
    "1 de 3   Larga: leer": "1 of 3   Long: read", "Batería": "Battery", "Encendido": "Uptime",
    "conectado": "connected", "Alt 712 m  062° NE": "Alt 712 m  062° NE",
}


def t(s):
    return EN.get(s, s) if LANG == "en" else s


class Eink:
    def __init__(self, F, w, h):
        self.F, self.W, self.H = F, w, h
        self.px = [[0] * w for _ in range(h)]
        self.color = 1
        self.font = None

    def set(self, x, y):
        if 0 <= x < self.W and 0 <= y < self.H:
            self.px[y][x] = self.color

    def box(self, x, y, w, h):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.set(i, j)

    def hline(self, x, y, w):
        self.box(x, y, w, 1)

    def frame(self, x, y, w, h):
        self.box(x, y, w, 1); self.box(x, y + h - 1, w, 1); self.box(x, y, 1, h); self.box(x + w - 1, y, 1, h)

    def dotted(self, x, y, w):
        for i in range(x, x + w, 2):
            self.set(i, y)

    def setFont(self, f):
        self.font = self.F[f]

    def textW(self, s):
        s = t(s)
        w, ult = 0, None
        for ch in s.encode("latin-1"):
            gw, gh, gx, gy, dx, _ = self.font.glifo(ch)
            w += dx
            ult = (gw, gx, dx)
        if ult and ult[0]:
            w = w - ult[2] + ult[0] + ult[1]
        return w

    def text(self, x, y, s):
        s = t(s)
        base = y + self.font.ascent + 1
        for ch in s.encode("latin-1"):
            gw, gh, gx, gy, dx, px = self.font.glifo(ch)
            top = base - (gh + gy)
            for (i, j) in px:
                self.set(x + gx + i, top + j)
            x += dx

    def textRight(self, xr, y, s):
        self.text(xr - self.textW(s), y, s)

    def textCenter(self, y, s):
        self.text((self.W - self.textW(s)) // 2, y, s)

    def xbm(self, x, y, w, h, filas, k=1):
        for j, fila in enumerate(filas):
            for i in range(w):
                if fila >> i & 1:
                    self.box(x + i * k, y + j * k, k, k)

    def circle(self, cx, cy, r):
        for a in range(0, 360 * 4):
            t = math.radians(a / 4)
            self.set(round(cx + r * math.sin(t)), round(cy - r * math.cos(t)))

    def triangle(self, p):
        xs = [q[0] for q in p]; ys = [q[1] for q in p]
        def lado(a, b, c):
            return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        for y in range(min(ys), max(ys) + 1):
            for x in range(min(xs), max(xs) + 1):
                d = [lado(p[i], p[(i + 1) % 3], (x, y)) for i in range(3)]
                if all(v >= 0 for v in d) or all(v <= 0 for v in d):
                    self.set(x, y)


def compass(o, cx, cy, r, deg):
    o.circle(cx, cy, r)
    a = math.radians(deg)
    tip, base = r - 3, r * 0.55
    o.triangle([(int(cx + tip * math.sin(a)), int(cy - tip * math.cos(a))),
                (int(cx + base * math.sin(a + 2.5)), int(cy - base * math.cos(a + 2.5))),
                (int(cx + base * math.sin(a - 2.5)), int(cy - base * math.cos(a - 2.5)))])


def barra(o, modo="TRK", sats=9, msgs=1, bt=True, wifi=None, igate=None, pct=82, BAR=16):
    o.setFont("B10")
    mw = o.textW(modo) + 6
    o.box(0, 0, mw, BAR - 2)
    o.color = 0; o.text(3, 1, modo); o.color = 1
    x = mw + 6
    o.xbm(x, 3, 8, 8, ICON_GPS); o.text(x + 10, 1, str(sats)); x += 10 + o.textW(str(sats)) + 6
    if msgs:
        o.xbm(x, 3, 9, 7, ICON_MSG); x += 11
        if msgs > 1:
            o.text(x, 1, str(msgs)); x += o.textW(str(msgs))
        x += 5
    if bt:
        o.xbm(x, 3, 8, 8, ICON_BT); x += 12
    if wifi is not None:
        (o.box if wifi else o.frame)(x, 0, 12, BAR - 2)
        o.color = 0 if wifi else 1; o.xbm(x + 2, 4, 7, 6, ICON_WIFI); o.color = 1; x += 15
    if igate is not None:
        (o.box if igate else o.frame)(x, 0, 9, BAR - 2)
        o.color = 0 if igate else 1
        o.box(x + 4, 3, 1, BAR - 8); o.hline(x + 3, 3, 3); o.hline(x + 3, BAR - 6, 3)
        o.color = 1; x += 12
    bx = o.W - 22
    o.frame(bx, 2, 19, 10); o.box(bx + 19, 5, 2, 4); o.box(bx + 2, 4, (15 * pct + 50) // 100, 6)
    o.textRight(bx - 3, 1, f"{pct}%")
    o.hline(0, BAR - 1, o.W)


def puntos(o, n, idx, y=None):
    y = o.H - 4 if y is None else y
    for i in range(n):
        x = o.W - (n - i) * 7
        if i == idx:
            o.box(x, y, 5, 4)
        else:
            o.frame(x + 1, y + 1, 3, 3)


def fila(o, y, izq, der, fd="B12", fi="R10", dy=1):
    o.setFont(fi); o.text(0, y + dy, izq)
    o.setFont(fd); o.textRight(o.W, y, der)


# ------------------------------------------------------------------ Wireless Paper 250x122
def wp_inicio(o, smart=True):
    barra(o, wifi=True, igate=True)
    o.setFont("B18"); o.text(0, 20, "EA1ABC-7")
    o.setFont("B12"); o.textRight(o.W, 23, "47 km/h")
    o.setFont("R10"); o.text(0, 43, "433.775 MHz  SF12"); o.textRight(o.W, 43, "062° NE")
    o.hline(0, 58, o.W)
    fila(o, 62, "Última baliza", "14:32")
    fila(o, 79, "Siguiente baliza", "(14:47 o al girar)" if smart else "(14:47)", fd="B12")
    o.hline(0, 97, o.W)
    o.setFont("R10"); o.text(0, 103, "Oído: EA4XYZ-9  12 km  14:30")
    puntos(o, 5, 0)


def wp_estaciones(o):
    barra(o, wifi=True, igate=True)
    o.setFont("B10"); o.text(0, 18, "Estaciones oídas"); o.textRight(o.W, 18, "8")
    o.hline(0, 32, o.W)
    rows = (("EA4XYZ-9", "12 km", "SO", "14:30"), ("EB1QRS-7", "3.4 km", "N", "14:27"),
            ("EA1DIG-10", "28 km", "E", "14:21"), ("EC2ABC-5", "--", "", "13:58"),
            ("EA3WX-13", "41 km", "NE", "13:40"), ("ED1ZAA-1", "55 km", "SE", "13:12"))
    o.setFont("R10")
    for i, (c, d, r, h) in enumerate(rows):
        y = 35 + i * 13
        o.text(0, y, c); o.textRight(150, y, d); o.text(160, y, r); o.textRight(o.W - 30, y, h)
    puntos(o, 5, 1)


def wp_mensajes(o):
    barra(o, msgs=1)
    o.setFont("B10"); o.text(0, 18, "De EB1QRS-7"); o.textRight(o.W, 18, "14:21")
    o.hline(0, 32, o.W)
    o.setFont("R12")
    for i, l in enumerate(("Estoy en el refugio, bajamos", "a las 18h. Cambio y corto")):
        o.text(0, 38 + i * 17, l)
    o.dotted(0, 92, o.W)
    o.setFont("R10"); o.text(0, 99, "1 de 3   Larga: leer")
    puntos(o, 5, 2)


def wp_sistema(o):
    barra(o, wifi=True, igate=True)
    o.setFont("R10")
    items = (("Batería", "3.98 V  82%"), ("Radio", "SX1262  22 dBm"), ("Bluetooth", "visible"),
             ("WiFi", "192.168.1.57"), ("iGate", "conectado"), ("Encendido", "2 d 3 h  v0.2.0b1"))
    for i, (a, b) in enumerate(items):
        y = 19 + i * 15
        o.text(0, y, a); o.setFont("B10"); o.textRight(o.W, y, b); o.setFont("R10")
    puntos(o, 5, 4)


def wp_apagada(o):
    """Tracker con la pantalla 'dormida': se queda la última imagen sin gastar."""
    barra(o, wifi=None, igate=None, msgs=0, bt=False)
    o.setFont("B18"); o.textCenter(22, "EA1ABC-7")
    o.setFont("R10"); o.textCenter(46, "Última baliza 14:32")
    o.textCenter(62, "40.41678  -3.70379")
    o.hline(30, 82, o.W - 60)
    o.textCenter(90, "En reposo · pulsa para despertar")


# ------------------------------------------------------------------ T-Echo 200x200
def te_inicio(o):
    barra(o, msgs=1, BAR=18)
    o.setFont("B18"); o.textCenter(24, "EA1ABC-7")
    o.setFont("R10"); o.textCenter(48, "433.775 MHz  SF12")
    o.hline(0, 64, o.W)
    o.setFont("B24"); o.text(0, 72, "47")
    w = o.textW("47"); o.setFont("R10"); o.text(w + 4, 84, "km/h")
    o.text(0, 104, "Alt 712 m  062° NE")
    compass(o, 172, 92, 24, 62)
    o.hline(0, 122, o.W)
    fila(o, 128, "Última baliza", "14:32")
    fila(o, 146, "Siguiente", "(14:47 o al girar)", fd="B10", dy=0)
    o.hline(0, 166, o.W)
    o.setFont("R10"); o.text(0, 172, "Oído: EA4XYZ-9  12 km")
    o.text(0, 186, "a las 14:30")
    puntos(o, 5, 0)


def te_estaciones(o):
    barra(o, msgs=1, BAR=18)
    o.setFont("B10"); o.text(0, 21, "Estaciones oídas"); o.textRight(o.W, 21, "8")
    o.hline(0, 36, o.W)
    rows = (("EA4XYZ-9", "12 km", "14:30"), ("EB1QRS-7", "3.4 km", "14:27"), ("EA1DIG-10", "28 km", "14:21"),
            ("EC2ABC-5", "--", "13:58"), ("EA3WX-13", "41 km", "13:40"), ("ED1ZAA-1", "55 km", "13:12"),
            ("EA5JSQ-9", "7 km", "12:50"), ("EB5AAA-7", "19 km", "12:31"))
    o.setFont("R10")
    for i, (c, d, h) in enumerate(rows):
        y = 40 + i * 18
        o.text(0, y, c); o.textRight(150, y, d); o.textRight(o.W, y, h)
        if i < len(rows) - 1:
            o.dotted(0, y + 15, o.W)
    puntos(o, 5, 1)


def guardar(o, ruta, k=3):
    m = 14 * k // 3
    img = Image.new("RGB", (o.W * k + 2 * m, o.H * k + 2 * m), (52, 54, 58))
    d = ImageDraw.Draw(img)
    papel, tinta = (226, 224, 214), (34, 34, 36)
    d.rectangle([m - 3, m - 3, m + o.W * k + 2, m + o.H * k + 2], fill=papel)
    for y in range(o.H):
        for x in range(o.W):
            if o.px[y][x]:
                d.rectangle([m + x * k, m + y * k, m + x * k + k - 1, m + y * k + k - 1], fill=tinta)
    img.save(ruta, optimize=True)


def main():
    global LANG
    args = sys.argv[1:]
    if "--lang" in args:
        i = args.index("--lang")
        LANG = args[i + 1]
        del args[i:i + 2]
    src = open(args[0], encoding="latin-1").read()
    raiz = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    out = args[1] if len(args) > 1 else os.path.join(raiz, "manual", "img", "eink" + ("-en" if LANG == "en" else ""))
    os.makedirs(out, exist_ok=True)
    F = {k: Fuente(cargar_fuente(src, "u8g2_font_" + v)) for k, v in {
        "R10": "helvR10_tf", "R12": "helvR12_tf", "B10": "helvB10_tf", "B12": "helvB12_tf",
        "B18": "helvB18_tf", "B24": "helvB24_tf"}.items()}
    pant = {
        "wp-inicio": (250, 122, wp_inicio), "wp-estaciones": (250, 122, wp_estaciones),
        "wp-mensajes": (250, 122, wp_mensajes), "wp-sistema": (250, 122, wp_sistema),
        "te-inicio": (200, 200, te_inicio), "te-estaciones": (200, 200, te_estaciones),
    }
    for n, (w, h, f) in pant.items():
        o = Eink(F, w, h)
        f(o)
        guardar(o, os.path.join(out, n + ".png"))
    print(len(pant), "maquetas en", out)


if __name__ == "__main__":
    main()
