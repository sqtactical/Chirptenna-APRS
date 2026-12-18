# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Pantallas a color (TFT) del manual, con las fuentes reales de U8g2. Repiten la disposición de las
páginas a color de src/display.cpp:

  Heltec Wireless Tracker 160x80, Heltec Mesh Node T114 240x135, Heltec Vision Master T190 320x170,
  LilyGO T-Deck 320x240 (teclado y trackball) y LilyGO T-LoRa Pager 480x222 (teclado y rueda).

    python tools/manual/pantallas_color.py <u8g2_fonts.c> [--lang en]
        ->  manual/img/color/*.png (español) o manual/img/color-en/*.png (inglés)
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pantallas_oled import Fuente, cargar_fuente, ICON_GPS, ICON_BT, ICON_WIFI, ICON_MSG  # noqa: E402

# ------------------------------------------------------------------ paleta
BG = (14, 17, 22)
PANEL = (28, 33, 42)
LINE = (52, 60, 72)
TXT = (232, 236, 242)
DIM = (138, 148, 162)
GREEN = (64, 200, 112)
AMBER = (242, 172, 44)
BLUE = (80, 156, 255)
RED = (236, 72, 72)
CYAN = (70, 200, 220)

LANG = "es"
EN = {
    "Última baliza": "Last beacon", "Siguiente baliza": "Next beacon", "Siguiente": "Next",
    "o al girar ·": "or on turn ·", "o al girar": "or on turn", "Última": "Last", "Sig.": "Next",
    "Estaciones oídas": "Stations heard", "Oídas": "Heard", "SO": "SW", "O": "W", "NO": "NW",
    "EA4XYZ-9   12 km SO   14:30": "EA4XYZ-9   12 km SW   14:30",
    "iGate: 127 subidos · 3 bajados": "iGate: 127 up · 3 down",
    "Bola: páginas   Intro: menú   M: mensajes   B: baliza": "Ball: pages   Enter: menu   M: messages   B: beacon",
    "Rueda: páginas   Intro: menú   M: mensajes   B: baliza": "Wheel: pages   Enter: menu   M: messages   B: beacon",
    "Intro: enviar   Borrar (vacío): cambiar estación": "Enter: send   Backspace (empty): change station",
    "Intro: enviar   Borrar (vacío): cambiar estación   Espacio mantenido: números":
        "Enter: send   Backspace (empty): change station   Hold space: numbers",
    "¿Me oyes desde el refugio?": "Can you hear me from the hut?", "Te oigo bien, -98 dBm": "Loud and clear, -98 dBm",
    "Bajamos a las 18h. Cambio y corto": "Heading down at 6pm. Over and out", "Recibido": "Roger",
    "Llego en 10 min": "There in 10 min", "QRV en el 2m": "QRV on 2m", "recibido": "received", "enviando": "sending",
    "Digi OK": "Digi OK",
}


def tr(s):
    return EN.get(s, s) if LANG == "en" else s


MODE_COL = {"TRK": GREEN, "DIGI": AMBER, "T+D": CYAN, "RX": BLUE, "BAT": RED}


def rssi_col(dbm):
    return GREEN if dbm > -100 else AMBER if dbm > -112 else RED


class Tft:
    def __init__(self, F, w, h):
        self.F, self.W, self.H = F, w, h
        self.img = Image.new("RGB", (w, h), BG)
        self.d = ImageDraw.Draw(self.img)
        self.font = None
        self.c = TXT

    def col(self, c):
        self.c = c

    def setFont(self, f):
        self.font = self.F[f]

    def box(self, x, y, w, h, c=None):
        if w > 0 and h > 0:
            self.d.rectangle([x, y, x + w - 1, y + h - 1], fill=c or self.c)

    def frame(self, x, y, w, h, c=None):
        self.d.rectangle([x, y, x + w - 1, y + h - 1], outline=c or self.c)

    def rbox(self, x, y, w, h, r, c=None):
        self.d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r, fill=c or self.c)

    def rframe(self, x, y, w, h, r, c=None, width=1):
        self.d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r, outline=c or self.c, width=width)

    def hline(self, x, y, w, c=None):
        self.box(x, y, w, 1, c or LINE)

    def disc(self, x, y, r, c=None):
        self.d.ellipse([x - r, y - r, x + r, y + r], fill=c or self.c)

    def circle(self, x, y, r, c=None, width=1):
        self.d.ellipse([x - r, y - r, x + r, y + r], outline=c or self.c, width=width)

    def tri(self, p, c=None):
        self.d.polygon(p, fill=c or self.c)

    def xbm(self, x, y, w, h, filas, c=None):
        for j, fila in enumerate(filas):
            for i in range(w):
                if fila >> i & 1:
                    self.img.putpixel((x + i, y + j), c or self.c)

    def textW(self, s):
        w, ult = 0, None
        for ch in tr(s).encode("latin-1"):
            gw, gh, gx, gy, dx, _ = self.font.glifo(ch)
            w += dx
            ult = (gw, gx, dx)
        if ult and ult[0]:
            w = w - ult[2] + ult[0] + ult[1]
        return w

    def text(self, x, y, s, c=None):
        c = c or self.c
        base = y + self.font.ascent + 1
        for ch in tr(s).encode("latin-1"):
            gw, gh, gx, gy, dx, px = self.font.glifo(ch)
            top = base - (gh + gy)
            for (i, j) in px:
                X, Y = x + gx + i, top + j
                if 0 <= X < self.W and 0 <= Y < self.H:
                    self.img.putpixel((X, Y), c)
            x += dx
        return x

    def right(self, xr, y, s, c=None):
        self.text(xr - self.textW(s), y, s, c)

    def center(self, y, s, c=None, x0=0, x1=None):
        x1 = self.W if x1 is None else x1
        self.text(x0 + (x1 - x0 - self.textW(s)) // 2, y, s, c)


# ------------------------------------------------------------------ piezas comunes
def bar(o, h, font, modo="TRK", sats=9, msgs=1, bt=True, wifi=None, igate=None, pct=82):
    """Barra de estado: etiqueta de modo de color, GPS, carta, BT, WiFi/iGate y batería."""
    o.box(0, 0, o.W, h, PANEL)
    o.setFont(font)
    mw = o.textW(modo) + 8
    o.rbox(2, 2, mw, h - 4, 3, MODE_COL[modo])
    o.text(6, (h - o.font.ascent) // 2 - 1, modo, BG)
    x, iy, ty = mw + 8, (h - 8) // 2, (h - o.font.ascent) // 2 - 1
    o.xbm(x, iy, 8, 8, ICON_GPS, GREEN)
    x = o.text(x + 10, ty, str(sats), TXT) + 6
    if msgs:
        o.xbm(x, iy + 1, 9, 7, ICON_MSG, AMBER)
        x += 11
        if msgs > 1:
            x = o.text(x, ty, str(msgs), AMBER)
        x += 5
    if bt:
        o.xbm(x, iy, 8, 8, ICON_BT, BLUE)
        x += 12
    if wifi is not None:
        o.xbm(x, iy + 1, 7, 6, ICON_WIFI, GREEN if wifi else DIM)
        x += 11
    if igate is not None:
        c = GREEN if igate else DIM
        o.rframe(x, iy - 2, 13, 12, 2, c)
        o.setFont("B08")
        o.text(x + 5, iy - 1, "I", c)
        o.setFont(font)
        x += 17
    bc = GREEN if pct > 40 else AMBER if pct > 15 else RED
    bx = o.W - 22
    o.frame(bx, iy - 1, 18, 10, DIM)
    o.box(bx + 18, iy + 2, 2, 4, DIM)
    o.box(bx + 2, iy + 1, (14 * pct + 50) // 100, 6, bc)
    o.right(bx - 4, ty, f"{pct}%", TXT)


def dots(o, n, idx, y=None):
    y = o.H - 5 if y is None else y
    for i in range(n):
        x = o.W - (n - i) * 8 - 2
        o.box(x, y, 6 if i == idx else 3, 3, TXT if i == idx else LINE)


def compass(o, cx, cy, r, deg, c=CYAN):
    o.circle(cx, cy, r, LINE, 2)
    for k in range(4):
        a = math.radians(k * 90)
        o.box(int(cx + (r - 3) * math.sin(a)) - 1, int(cy - (r - 3) * math.cos(a)) - 1, 2, 2, DIM)
    a = math.radians(deg)
    tip, base = r - 4, r * 0.5
    o.tri([(cx + tip * math.sin(a), cy - tip * math.cos(a)),
           (cx + base * math.sin(a + 2.5), cy - base * math.cos(a + 2.5)),
           (cx + base * math.sin(a - 2.5), cy - base * math.cos(a - 2.5))], c)


HEARD = [("EA4XYZ-9", "12 km", "SO", "14:30", -98), ("EB1QRS-7", "3.4 km", "N", "14:27", -86),
         ("EA1DIG-10", "28 km", "E", "14:21", -109), ("EC2ABC-5", "--", "", "13:58", -115),
         ("EA3WX-13", "41 km", "NE", "13:40", -104), ("ED1ZAA-1", "55 km", "SE", "13:12", -118),
         ("EA5JSQ-9", "7 km", "O", "12:50", -92), ("EB5AAA-7", "19 km", "NO", "12:31", -101)]


def heard_rows(o, top, step, n, font, cols):
    """Lista de oídas; cols = (x distancia derecha, x dirección, x hora derecha)."""
    o.setFont(font)
    for i, (c, d, r, h, s) in enumerate(HEARD[:n]):
        y = top + i * step
        if i % 2:
            o.box(0, y - 2, o.W, step, (20, 24, 31))
        o.disc(4, y + o.font.ascent // 2 + 1, 3, rssi_col(s))
        o.text(12, y, c, TXT)
        o.right(cols[0], y, d, DIM)
        if cols[1] is not None and r:
            o.text(cols[1], y, r, DIM)
        o.right(cols[2], y, h, TXT)


def beacons(o, y, step, lf, vf, label_next="Siguiente baliza", x1=None):
    x1 = o.W - 3 if x1 is None else x1
    o.setFont(lf)
    o.text(3, y + 1, "Última baliza", DIM)
    o.text(3, y + step + 1, label_next, DIM)
    o.setFont(vf)
    o.right(x1, y, "14:32", TXT)
    w = o.textW("14:47")
    o.right(x1, y + step, "14:47", GREEN)
    o.setFont(lf)
    o.right(x1 - w - 5, y + step + 1, "o al girar ·", DIM)


# ------------------------------------------------------------------ Wireless Tracker 160x80
def wt_inicio(o):
    bar(o, 13, "R08")
    o.setFont("B12")
    o.text(3, 16, "EA1ABC-7", TXT)
    o.setFont("B10")
    o.right(o.W - 3, 17, "47 km/h", CYAN)
    o.setFont("R08")
    o.text(3, 33, "433.775 MHz SF12", DIM)
    o.right(o.W - 3, 33, "062° NE", DIM)
    o.hline(0, 45, o.W)
    o.text(3, 49, "Última", DIM)
    o.text(84, 49, "Sig.", DIM)
    o.setFont("B10")
    o.text(36, 48, "14:32", TXT)
    o.right(o.W - 3, 48, "14:47", GREEN)
    o.box(0, 64, o.W, 16, PANEL)
    o.disc(5, 72, 3, rssi_col(-98))
    o.setFont("R08")
    o.text(12, 67, "EA4XYZ-9  12 km  14:30", TXT)


def wt_lista(o):
    bar(o, 13, "R08")
    heard_rows(o, 17, 12, 5, "R08", (112, None, o.W - 3))


# ------------------------------------------------------------------ T114 240x135
def t114_inicio(o):
    bar(o, 18, "B10")
    o.setFont("B18")
    o.text(4, 23, "EA1ABC-7", TXT)
    o.setFont("B12")
    o.right(o.W - 4, 26, "47 km/h", CYAN)
    o.setFont("R10")
    o.text(4, 47, "433.775 MHz  SF12", DIM)
    o.right(o.W - 4, 47, "062° NE", DIM)
    o.hline(0, 63, o.W)
    beacons(o, 68, 18, "R10", "B12", x1=o.W - 4)
    o.box(0, 108, o.W, 27, PANEL)
    o.disc(8, 121, 4, rssi_col(-98))
    o.setFont("R10")
    o.text(17, 114, "EA4XYZ-9   12 km   14:30", TXT)
    dots(o, 5, 0, o.H - 4)


def t114_lista(o):
    bar(o, 18, "B10")
    o.setFont("B10")
    o.text(4, 22, "Estaciones oídas", TXT)
    o.right(o.W - 4, 22, "8", DIM)
    o.hline(0, 37, o.W)
    heard_rows(o, 42, 15, 6, "R10", (150, 160, o.W - 4))


# ------------------------------------------------------------------ T190 320x170
def t190_inicio(o):
    bar(o, 20, "B10", wifi=True, igate=True)
    o.setFont("B18")
    o.text(6, 26, "EA1ABC-7", TXT)
    o.setFont("R10")
    o.text(6, 50, "433.775 MHz  SF12  ·  WIDE1-1", DIM)
    o.hline(0, 68, o.W)
    o.setFont("B24")
    o.text(6, 76, "47", CYAN)
    o.setFont("R10")
    o.text(48, 90, "km/h", DIM)
    o.text(6, 106, "Alt 712 m", DIM)
    compass(o, 280, 98, 26, 62)
    o.text(120, 78, "Última baliza", DIM)
    o.text(120, 98, "Siguiente", DIM)
    o.setFont("B12")
    o.text(206, 77, "14:32", TXT)
    o.text(206, 97, "14:47", GREEN)
    o.box(0, 126, o.W, 44, PANEL)
    o.setFont("R10")
    o.disc(10, 137, 4, rssi_col(-98))
    o.text(20, 131, "EA4XYZ-9   12 km SO   14:30", TXT)
    o.text(20, 149, "iGate: 127 subidos · 3 bajados", DIM)
    dots(o, 5, 0, o.H - 5)


def t190_lista(o):
    bar(o, 20, "B10", wifi=True, igate=True)
    o.setFont("B12")
    o.text(6, 25, "Estaciones oídas", TXT)
    o.right(o.W - 6, 25, "8", DIM)
    o.hline(0, 44, o.W)
    heard_rows(o, 50, 16, 7, "R10", (200, 214, o.W - 6))


# ------------------------------------------------------------------ T-Deck 320x240
def tdeck_inicio(o):
    bar(o, 22, "B10", wifi=True, igate=True, msgs=2)
    o.setFont("B18")
    o.text(8, 30, "EA1ABC-7", TXT)
    o.setFont("R10")
    o.text(8, 54, "433.775 MHz  SF12  ·  WIDE1-1", DIM)
    o.hline(0, 72, o.W)
    o.setFont("B24")
    o.text(8, 82, "47", CYAN)
    o.setFont("R10")
    o.text(50, 96, "km/h", DIM)
    o.text(8, 112, "Alt 712 m", DIM)
    compass(o, 282, 104, 28, 62)
    o.text(120, 84, "Última baliza", DIM)
    o.text(120, 104, "Siguiente", DIM)
    o.setFont("B12")
    o.text(208, 83, "14:32", TXT)
    o.text(208, 103, "14:47", GREEN)
    o.hline(0, 132, o.W)
    o.setFont("B10")
    o.text(8, 138, "Oídas", TXT)
    o.right(o.W - 8, 138, "8", DIM)
    heard_rows(o, 156, 15, 4, "R10", (208, 220, o.W - 8))
    o.box(0, o.H - 14, o.W, 14, PANEL)
    o.setFont("R08")
    o.text(6, o.H - 12, "Bola: páginas   Intro: menú   M: mensajes   B: baliza", DIM)


def chat(o, top, bottom, pad, font, maxw):
    """Conversación: burbujas a la izquierda (recibidos) y a la derecha (tuyos), con su hora."""
    msgs = [(False, "¿Me oyes desde el refugio?", "14:18", None),
            (True, "Te oigo bien, -98 dBm", "14:19", "ok"),
            (False, "Bajamos a las 18h. Cambio y corto", "14:21", None),
            (True, "Recibido", "14:22", "…")]
    o.setFont(font)
    y = top
    lh = o.font.ascent + 5
    for mine, t, h, st in msgs:
        w = o.textW(t) + 2 * pad
        x = o.W - w - 6 if mine else 6
        o.rbox(x, y, w, lh + 2 * pad - 4, 6, (34, 74, 52) if mine else PANEL)
        o.text(x + pad, y + pad - 2, t, TXT)
        o.setFont("R08")
        meta = h + ("  " + tr("recibido" if st == "ok" else "enviando") if mine else "")
        if mine:
            o.right(o.W - 8, y + lh + 2 * pad - 2, meta, GREEN if st == "ok" else DIM)
        else:
            o.text(8, y + lh + 2 * pad - 2, meta, DIM)
        o.setFont(font)
        y += lh + 2 * pad + 8
        if y > bottom:
            break


def tdeck_chat(o):
    bar(o, 22, "B10", wifi=True, igate=True, msgs=0)
    o.box(0, 22, o.W, 22, (22, 27, 35))
    o.setFont("B12")
    o.text(8, 26, "EB1QRS-7", TXT)
    o.setFont("R08")
    o.right(o.W - 8, 29, "3.4 km N · -86 dBm", DIM)
    chat(o, 48, 150, 5, "R10", o.W)
    o.rframe(4, 196, o.W - 8, 26, 6, GREEN, 2)
    o.setFont("R10")
    x = o.text(12, 202, "Llego en 10 min", TXT)
    o.box(x + 2, 201, 2, 15, GREEN)
    o.setFont("R08")
    o.right(o.W - 12, 205, "15/67", DIM)
    o.box(0, o.H - 14, o.W, 14, PANEL)
    o.text(6, o.H - 12, "Intro: enviar   Borrar (vacío): cambiar estación", DIM)


# ------------------------------------------------------------------ T-LoRa Pager 480x222
def pager_inicio(o):
    bar(o, 22, "B10", wifi=True, igate=True, msgs=2)
    o.setFont("B18")
    o.text(8, 30, "EA1ABC-7", TXT)
    o.setFont("R10")
    o.text(8, 54, "433.775 MHz  SF12  ·  WIDE1-1", DIM)
    o.hline(0, 72, 236)
    o.setFont("B24")
    o.text(8, 80, "47", CYAN)
    o.setFont("R10")
    o.text(50, 94, "km/h", DIM)
    o.text(8, 112, "Alt 712 m", DIM)
    compass(o, 200, 104, 26, 62)
    o.hline(0, 138, 236)
    o.setFont("R10")
    o.text(8, 146, "Última baliza", DIM)
    o.text(8, 166, "Siguiente", DIM)
    o.setFont("B12")
    o.right(228, 145, "14:32", TXT)
    o.right(228, 165, "14:47", GREEN)
    o.setFont("R08")
    o.right(228 - 44, 168, "o al girar", DIM)
    o.box(240, 22, 1, o.H - 36, LINE)
    o.setFont("B10")
    o.text(250, 28, "Estaciones oídas", TXT)
    o.right(o.W - 8, 28, "8", DIM)
    o.setFont("R10")
    for i, (c, d, r, h, s) in enumerate(HEARD[:7]):
        y = 50 + i * 21
        if i % 2:
            o.box(242, y - 3, o.W - 242, 21, (20, 24, 31))
        o.disc(253, y + 6, 3, rssi_col(s))
        o.text(262, y, c, TXT)
        o.right(400, y, d, DIM)
        o.right(o.W - 8, y, h, TXT)
    o.box(0, o.H - 14, o.W, 14, PANEL)
    o.setFont("R08")
    o.text(6, o.H - 12, "Rueda: páginas   Intro: menú   M: mensajes   B: baliza", DIM)


def pager_chat(o):
    bar(o, 22, "B10", wifi=True, igate=True, msgs=0)
    # izquierda: conversaciones
    o.box(0, 22, 150, o.H - 36, (20, 24, 31))
    o.setFont("R10")
    conv = [("EB1QRS-7", "Recibido", True), ("EA4XYZ-9", "QRV en el 2m", False), ("EA1DIG-10", "Digi OK", False)]
    for i, (c, last, sel) in enumerate(conv):
        y = 28 + i * 34
        if sel:
            o.box(0, y - 4, 150, 34, (34, 74, 52))
        o.setFont("B10")
        o.text(8, y, c, TXT)
        o.setFont("R08")
        o.text(8, y + 15, last, DIM)
    o.box(150, 22, 1, o.H - 36, LINE)
    # derecha: conversación con la estación elegida
    sub = Tft(o.F, o.W - 151, o.H - 22 - 14 - 34)
    sub.img.paste(BG, [0, 0, sub.W, sub.H])
    chat(sub, 4, sub.H - 20, 5, "R10", sub.W)
    o.img.paste(sub.img, (151, 22))
    o.rframe(156, o.H - 46, o.W - 162, 28, 6, GREEN, 2)
    o.setFont("R10")
    x = o.text(164, o.H - 40, "Llego en 10 min", TXT)
    o.box(x + 2, o.H - 41, 2, 15, GREEN)
    o.setFont("R08")
    o.right(o.W - 12, o.H - 37, "15/67", DIM)
    o.box(0, o.H - 14, o.W, 14, PANEL)
    o.text(6, o.H - 12, "Intro: enviar   Borrar (vacío): cambiar estación   Espacio mantenido: números", DIM)


# ------------------------------------------------------------------ salida
def guardar(o, ruta, k):
    m = 8 * k
    img = Image.new("RGB", (o.W * k + 2 * m, o.H * k + 2 * m), (40, 42, 46))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, img.width - 1, img.height - 1], radius=5 * k, fill=(40, 42, 46))
    img.paste(o.img.resize((o.W * k, o.H * k), Image.NEAREST), (m, m))
    img.save(ruta, optimize=True)


def main():
    global LANG
    if "--lang" in sys.argv:
        LANG = sys.argv[sys.argv.index("--lang") + 1]
    src = open(sys.argv[1], encoding="latin-1").read()
    raiz = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    out = os.path.join(raiz, "manual", "img", "color" + ("-en" if LANG == "en" else ""))
    os.makedirs(out, exist_ok=True)
    F = {k: Fuente(cargar_fuente(src, "u8g2_font_" + v)) for k, v in {
        "R08": "helvR08_tf", "B08": "helvB08_tf", "R10": "helvR10_tf", "B10": "helvB10_tf",
        "B12": "helvB12_tf", "B18": "helvB18_tf", "B24": "helvB24_tf"}.items()}
    pant = {
        "wt-inicio": (160, 80, wt_inicio, 4), "wt-lista": (160, 80, wt_lista, 4),
        "t114-inicio": (240, 135, t114_inicio, 3), "t114-lista": (240, 135, t114_lista, 3),
        "t190-inicio": (320, 170, t190_inicio, 2), "t190-lista": (320, 170, t190_lista, 2),
        "tdeck-inicio": (320, 240, tdeck_inicio, 2), "tdeck-chat": (320, 240, tdeck_chat, 2),
        "pager-inicio": (480, 222, pager_inicio, 2), "pager-chat": (480, 222, pager_chat, 2),
    }
    for n, (w, h, f, k) in pant.items():
        o = Tft(F, w, h)
        f(o)
        guardar(o, os.path.join(out, n + ".png"), k)
    print(len(pant), "maquetas en", out)


if __name__ == "__main__":
    main()
