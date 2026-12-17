# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Pantallas OLED del manual, píxel a píxel: decodifica las fuentes reales de U8g2 (u8g2_fonts.c) y repite
la lógica de dibujo de src/display.cpp con datos de ejemplo. Así el manual enseña lo mismo que el equipo.

    python tools/manual/pantallas_oled.py [ruta/a/u8g2_fonts.c] [--lang en]
        ->  manual/img/oled/*.png (español) o manual/img/oled-en/*.png (inglés)

Sin ruta, busca u8g2_fonts.c en .pio/libdeps (hace falta haber compilado una vez). Necesita Pillow.
Si cambias display.cpp, cambia también la función que dibuja esa pantalla aquí.
"""
import glob
import math
import os
import re
import sys

from PIL import Image, ImageDraw

RAIZ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SALIDA = os.path.join(RAIZ, "manual", "img", "oled")
W, H, BAR, ROW = 128, 64, 11, 13


# ------------------------------------------------------------------ fuentes U8g2
def cargar_fuente(src, nombre):
    m = re.search(r'const uint8_t ' + nombre + r'\[\d+\][^=]*=\s*((?:\s*"(?:[^"\\]|\\.)*")+)\s*;', src)
    raw = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1)))
    out = bytearray()
    i = 0
    while i < len(raw):
        c = raw[i]
        if c == "\\":
            n = raw[i + 1]
            if n in "01234567":
                j, k = i + 1, 0
                while j < len(raw) and k < 3 and raw[j] in "01234567":
                    j += 1
                    k += 1
                out.append(int(raw[i + 1:j], 8))
                i = j
                continue
            out.append({"n": 10, "t": 9, "r": 13, '"': 34, "\\": 92, "'": 39, "?": 63}[n])
            i += 2
            continue
        out.append(ord(c))
        i += 1
    return bytes(out)


class Fuente:
    def __init__(self, datos):
        d = self.d = datos
        self.b0, self.b1, self.bw, self.bh, self.bx, self.by, self.bd = d[2:9]
        self.ascent = d[13] if d[13] < 128 else d[13] - 256
        self.glifos = {}
        p = 23
        while d[p] != 0:
            self.glifos[d[p]] = p
            p += d[p + 1]
        self.cache = {}

    def glifo(self, ch):
        if ch in self.cache:
            return self.cache[ch]
        p = self.glifos.get(ch, self.glifos[ord("?")]) + 2
        d = self.d
        st = [p, 0]

        def get(n):
            v = 0
            for k in range(n):
                v |= ((d[st[0]] >> st[1]) & 1) << k
                st[1] += 1
                if st[1] == 8:
                    st[1] = 0
                    st[0] += 1
            return v

        def sget(n):
            return get(n) - (1 << (n - 1))

        w, h, x, y, dx = get(self.bw), get(self.bh), sget(self.bx), sget(self.by), sget(self.bd)
        px, total, pos = [], w * h, 0
        while pos < total:
            a, b = get(self.b0), get(self.b1)
            while True:
                pos += a
                for _ in range(b):
                    if pos < total:
                        px.append((pos % w, pos // w))
                    pos += 1
                if pos >= total or get(1) == 0:
                    break
        self.cache[ch] = (w, h, x, y, dx, px)
        return self.cache[ch]


# ------------------------------------------------------------------ idioma
# Firmware en inglés (-DCHIRP_LANG_EN): los mismos textos que los TR("es", "en") de src/
LANG = "es"
EN = {
    "Baliza en 1:42": "Beacon in 1:42", "Último oído": "Last heard", "hace 2m": "2m ago",
    "hace 4m": "4m ago", "SNR+6 directo": "SNR+6 direct", "repetidos": "repeated", "17 dupl.": "17 dupes",
    "Último repetido:": "Last repeated:", "EA4XYZ-9 hace 3m": "EA4XYZ-9 3m ago", "HR": "RH",
    "3h -1.4 baja": "3h -1.4 falling", "uso canal": "channel use", "tu TX 2.4%": "your TX 2.4%",
    "Baliza ahora": "Beacon now", "Modo": "Mode", "Potencia": "Power", "Baliza cada": "Beacon every",
    "Ruta": "Path", "1 salto": "1 hop", "Pantalla": "Display", "Brillo": "Brightness", "Medio": "Medium",
    "Girar pantalla": "Flip display", "Reiniciar": "Restart", "Salir": "Exit",
    "Pulsa para cancelar": "Press to cancel", "ENVIADO": "SENT", "SOS RECIBIDO": "SOS RECEIVED",
    "Pulsa: visto": "Press: seen", "SOS oído": "SOS heard", "Solo escucha": "Listen only",
    "BALIZA": "BEACON", "Enviar baliza": "Send beacon", "Enviada": "Sent",
    "Sin posición o TX": "No position or TX", "Apagado": "Off", "Siempre encendido": "Always on",
    "MODO": "MODE", "Cambiar de modo": "Change mode", "Emergencia": "Emergency",
    "Sin indicativo: ponlo en la web": "No callsign: set it in the web",
    "ahora": "now", "hace 14m": "14m ago", "Avisos msg": "Msg alerts",
    "Estoy en el refugio, bajamos a las 18h. Cambio y corto": "At the hut, heading down at 6pm. Over and out",
    "Ok, nos vemos en el parking": "Ok, see you at the car park",
    "Digi en marcha, me oyes?": "Digi is up, do you copy?", "Te oigo -98dBm": "Copy you -98dBm",
    "Responder": "Reply", "Recibido": "Copy", "Voy de camino": "On my way", "Llego en 10 min": "There in 10 min",
    "Enviando posición": "Sending position", "WiFi conectando": "WiFi connecting",
    "Estoy bien": "I'm OK", "Necesito ayuda": "Need help", "Cancelar": "Cancel", "RECIBIDO": "RECEIVED",
}
EN_RE = [(r"^en (\d+) s$", r"in \1 s"), (r"° SO$", "° SW"), (r"° O$", "° W"), (r"° NO$", "° NW")]


def tr(s):
    if LANG != "en":
        return s
    s = EN.get(s, s)
    for a, b in EN_RE:
        s = re.sub(a, b, s)
    return s


# ------------------------------------------------------------------ pantalla
class Oled:
    def __init__(self, fuentes):
        self.F = fuentes
        self.px = [[0] * W for _ in range(H)]
        self.color = 1
        self.font = None

    def set(self, x, y):
        if 0 <= x < W and 0 <= y < H:
            self.px[y][x] = self.color

    def box(self, x, y, w, h):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.set(i, j)

    def hline(self, x, y, w):
        self.box(x, y, w, 1)

    def frame(self, x, y, w, h):
        self.box(x, y, w, 1)
        self.box(x, y + h - 1, w, 1)
        self.box(x, y, 1, h)
        self.box(x + w - 1, y, 1, h)

    def setFont(self, f):
        self.font = self.F[f]

    def ascent(self):
        return self.font.ascent

    def textW(self, s):
        s = tr(s)
        w, ult = 0, None
        for ch in s.encode("latin-1"):
            gw, gh, gx, gy, dx, _ = self.font.glifo(ch)
            w += dx
            ult = (gw, gx, dx)
        if ult and ult[0]:
            w = w - ult[2] + ult[0] + ult[1]
        return w

    def text(self, x, y, s):  # setFontPosTop, como el firmware
        s = tr(s)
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
        self.text((W - self.textW(s)) // 2, y, s)

    def titleCenter(self, y, s, f):
        self.setFont(f)
        if self.textW(s) > W - 2:
            self.setFont("BODY")
        self.textCenter(y, s)

    def xbm(self, x, y, w, h, filas):
        for j, fila in enumerate(filas):
            for i in range(w):
                if fila >> i & 1:
                    self.set(x + i, y + j)

    # círculos y cajas redondeadas: mismo algoritmo que U8g2
    def _sec(self, x, y, x0, y0, opt, fill):
        if fill:
            for (sx, sy, bit) in ((1, -1, 1), (-1, -1, 2), (-1, 1, 4), (1, 1, 8)):
                if opt & bit:
                    for k in range(y + 1):
                        self.set(x0 + sx * x, y0 + sy * k)
                    for k in range(x + 1):
                        self.set(x0 + sx * y, y0 + sy * k)
        else:
            for (sx, sy, bit) in ((1, -1, 1), (-1, -1, 2), (-1, 1, 4), (1, 1, 8)):
                if opt & bit:
                    self.set(x0 + sx * x, y0 + sy * y)
                    self.set(x0 + sx * y, y0 + sy * x)

    def _circ(self, x0, y0, r, opt, fill):
        f, ddx, ddy, x, y = 1 - r, 1, -2 * r, 0, r
        self._sec(x, y, x0, y0, opt, fill)
        while x < y:
            if f >= 0:
                y -= 1
                ddy += 2
                f += ddy
            x += 1
            ddx += 2
            f += ddx
            self._sec(x, y, x0, y0, opt, fill)

    def circle(self, x0, y0, r):
        self._circ(x0, y0, r, 15, False)

    def disc(self, x0, y0, r):
        self._circ(x0, y0, r, 15, True)

    def rframe(self, x, y, w, h, r):
        xl, yu, xr, yl = x + r, y + r, x + w - r - 1, y + h - r - 1
        for (cx, cy, o) in ((xl, yu, 2), (xr, yu, 1), (xl, yl, 4), (xr, yl, 8)):
            self._circ(cx, cy, r, o, False)
        ww, hh = w - 2 * r - 2, h - 2 * r - 2
        if ww >= 1:
            self.box(xl + 1, y, ww, 1)
            self.box(xl + 1, y + h - 1, ww, 1)
        if hh >= 1:
            self.box(x, yu + 1, 1, hh)
            self.box(x + w - 1, yu + 1, 1, hh)

    def rbox(self, x, y, w, h, r):
        xl, yu, xr, yl = x + r, y + r, x + w - r - 1, y + h - r - 1
        for (cx, cy, o) in ((xl, yu, 2), (xr, yu, 1), (xl, yl, 4), (xr, yl, 8)):
            self._circ(cx, cy, r, o, True)
        ww, hh = w - 2 * r - 2, h - 2 * r - 2
        if ww >= 1:
            self.box(xl + 1, y, ww, r + 1)
            self.box(xl + 1, yl, ww, r + 1)
        if hh >= 1:
            self.box(x, yu + 1, w, hh)

    def triangle(self, p):
        (x1, y1), (x2, y2), (x3, y3) = p
        for y in range(min(y1, y2, y3), max(y1, y2, y3) + 1):
            for x in range(min(x1, x2, x3), max(x1, x2, x3) + 1):
                d1 = (x - x2) * (y1 - y2) - (x1 - x2) * (y - y2)
                d2 = (x - x3) * (y2 - y3) - (x2 - x3) * (y - y3)
                d3 = (x - x1) * (y3 - y1) - (x3 - x1) * (y - y1)
                if not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0)):
                    self.set(x, y)


ICON_GPS = [0x3C, 0x7E, 0x66, 0x7E, 0x3C, 0x18, 0x18, 0x00]
ICON_BT = [0x08, 0x18, 0x2A, 0x1C, 0x1C, 0x2A, 0x18, 0x08]
ICON_WIFI = [0x3E, 0x41, 0x1C, 0x22, 0x08, 0x08]  # 7x6, dentro de su recuadro (solo ESP32)
ICON_MSG = [0x1FF, 0x183, 0x145, 0x129, 0x111, 0x101, 0x1FF]  # carta 9x7


# ------------------------------------------------------------------ pantallas (= display.cpp)
def compass(o, cx, cy, r, deg):
    o.circle(cx, cy, r)
    a = math.radians(deg)
    tip, base = r - 2, r * 0.55
    o.triangle([(int(cx + tip * math.sin(a)), int(cy - tip * math.cos(a))),
                (int(cx + base * math.sin(a + 2.5)), int(cy - base * math.cos(a + 2.5))),
                (int(cx + base * math.sin(a - 2.5)), int(cy - base * math.cos(a - 2.5)))])


def barra(o, modo="TRK", sats=9, bt=False, pct=82, msgs=0, wifi=None, igate=None):
    o.setFont("BODY")
    mw = o.textW(modo) + 4
    o.box(0, 0, mw, BAR - 1)
    o.color = 0
    o.text(2, 0, modo)
    o.color = 1
    x = mw + 5
    if sats is not None:
        o.xbm(x, 1, 8, 8, ICON_GPS)
        b = str(sats)
        o.text(x + 9, 0, b)
        x += 9 + o.textW(b) + 4
    if msgs:  # carta: mensajes sin leer
        o.xbm(x, 1, 9, 7, ICON_MSG)
        x += 11
        if msgs > 1:
            o.text(x, 0, str(msgs))
            x += o.textW(str(msgs))
        x += 3
    if bt:
        o.xbm(x, 1, 8, 8, ICON_BT)
        x += 10
    # ESP32: recuadros de WiFi e iGate. None = desactivado, True = conectado (relleno),
    # False = conectando (solo el contorno)
    def badge(w, up):
        if up:
            o.box(x, 0, w, BAR - 1)
        else:
            o.frame(x, 0, w, BAR - 1)
        o.color = 0 if up else 1
    if wifi is not None:
        badge(11, wifi)
        o.xbm(x + 2, 2, 7, 6, ICON_WIFI)
        o.color = 1
        x += 13
    if igate is not None:
        badge(7, igate)
        for yy in range(2, BAR - 3):
            o.set(x + 3, yy)
        o.hline(x + 2, 2, 3)
        o.hline(x + 2, BAR - 4, 3)
        o.color = 1
        x += 9
    bx = W - 15
    o.frame(bx, 1, 13, 8)
    o.box(bx + 13, 3, 2, 4)
    o.box(bx + 2, 3, (9 * pct + 50) // 100, 4)
    o.textRight(bx - 2, 0, f"{pct}%")
    o.hline(0, BAR, W)


def puntos(o, n, idx):
    for i in range(n):
        x = W - (n - i) * 4
        if i == idx:
            o.box(x, 62, 3, 2)
        else:
            o.set(x + 1, 63)


def p_inicio(o, call="EA1ABC-7", linea="Baliza en 1:42", bt=False, wifi=None, igate=None):
    barra(o, bt=bt, wifi=wifi, igate=igate)
    o.titleCenter(14, call, "BIG")
    o.setFont("BODY")
    o.textCenter(34, "433.775 MHz SF12")
    o.textCenter(47, linea)
    puntos(o, 6, 0)


def franja_rx(o, s):
    """Franja de 2 s abajo al oír una estación (display.cpp, rxUntil)."""
    o.setFont("BODY")
    o.box(0, 47, W, 17)
    o.color = 0
    o.text(2, 51, s)
    o.color = 1


def p_movimiento(o):
    barra(o)
    o.setFont("HUGE")
    b = "47"
    o.text(0, 13, b)
    w = o.textW(b)
    o.setFont("BODY")
    o.text(w + 3, 21, "km/h")
    compass(o, 111, 30, 15, 62)
    o.text(0, 38, "Alt 712m 062°")
    o.text(0, 51, "40.41678 -3.70379")
    puntos(o, 6, 1)


def label(o, s, right=None):
    o.setFont("BODY")
    o.text(0, BAR + 2, s)
    if right:
        o.textRight(W, BAR + 2, right)


def p_ultimo(o):
    barra(o)
    label(o, "Último oído", "hace 2m")
    o.setFont("BIG")
    o.text(0, 24, "EA4XYZ-9")
    compass(o, 114, 42, 12, 225)
    o.setFont("BODY")
    o.text(0, 41, "12km -104dBm")
    o.text(0, 52, "SNR+6 directo")
    puntos(o, 6, 2)


def p_lista(o):
    barra(o)
    o.setFont("BODY")
    for i, (c, d, a) in enumerate((("EA4XYZ-9", "12km", "2m"), ("EB1QRS-7", "3.4km", "5m"),
                                   ("EA1DIG-10", "28km", "11m"), ("EC2ABC-5", "--", "1h"))):
        y = BAR + 2 + i * ROW
        o.text(0, y, c)
        o.textRight(100, y, d)
        o.textRight(W, y, a)
    puntos(o, 6, 3)


def p_digi(o):
    barra(o, modo="DIGI", sats=None)
    o.setFont("HUGE")
    o.text(0, 13, "128")
    w = o.textW("128")
    o.setFont("BODY")
    o.text(w + 4, 14, "repetidos")
    o.text(w + 4, 25, "17 dupl.")
    o.text(0, 39, "Último repetido:")
    o.text(0, 51, "EA4XYZ-9 hace 3m")
    puntos(o, 6, 3)


def p_meteo(o):
    barra(o, modo="DIGI", sats=None)
    o.setFont("HUGE")
    b, hb = "21.4°C", "56%"
    if o.textW(b) + o.textW(hb) + 16 > W:
        o.setFont("BIG")
    o.text(0, 13, b)
    o.textRight(W - 14, 13, hb)
    o.setFont("BODY")
    o.text(W - 12, 21, "HR")
    o.text(0, 39, "1016.2 hPa")
    o.text(0, 51, "3h -1.4 baja")
    puntos(o, 7, 4)


# Uso del canal por tramo de 72 s en la última hora (fijo, para que la imagen no cambie)
CANAL_HIST = [14, 18, 21, 17, 12, 9, 15, 22, 24, 19, 13, 8, 6, 9, 14, 20, 26, 23, 16, 11, 7, 5, 4, 8,
              12, 15, 13, 10, 7, 6, 9, 13, 17, 21, 19, 14, 10, 8, 11, 16, 22, 28, 24, 18, 15, 19, 23, 20, 16, 18]


def p_canal(o):
    barra(o)
    o.setFont("HUGE")
    b = "18%"
    o.text(0, 13, b)
    x = o.textW(b) + 5
    o.setFont("BODY")
    o.text(x, 14, "uso canal")
    o.text(x, 25, "tu TX 2.4%")
    y0, h = 59, 20
    for i, v in enumerate(CANAL_HIST):
        bh = max(1, round(h * min(v, 40) / 40))
        o.box(i * 2, y0 - bh + 1, 1, bh)
    for px in range(0, 100, 4):
        o.set(px + 1, y0 - (h * 25 // 40) + 1)
    o.textRight(W, 42, "25%")
    o.textRight(W, 52, "1h")
    puntos(o, 6, 4)


def p_sistema(o, linea="BT visible", red=False):
    barra(o, wifi=True if red else None, igate=True if red else None)
    o.setFont("BODY")
    o.text(0, 13, "Bat 3.98V  82%")
    o.text(0, 25, "SX1262 20dBm")
    o.text(0, 37, tr(linea))
    o.text(0, 49, "0d02h37m v0.1.1b4")
    puntos(o, 6, 5)


def menu(o, sel=2):
    items = [("Baliza ahora", ""), ("Responder", "EA4XYZ-9"), ("Modo", "Tracker"), ("Potencia", "20dBm"), ("Baliza cada", "Smart"),
             ("Ruta", "1 salto"), ("GPS", "On"), ("Pantalla", "1min"), ("Avisos msg", "On"), ("Brillo", "Medio"),
             ("Girar pantalla", ""), ("Bluetooth", "On"), ("Reiniciar", ""), ("Salir", "")]
    o.setFont("BODY")
    o.box(0, 0, W, BAR)
    o.color = 0
    o.text(2, 1, "MENU")
    o.textRight(W - 2, 1, f"{sel + 1}/{len(items)}")
    o.color = 1
    top = sel - 3 if sel > 3 else 0
    for r in range(4):
        i = top + r
        y = BAR + 1 + r * ROW
        if i == sel:
            o.box(0, y, W, ROW)
        o.color = 0 if i == sel else 1
        o.text(3, y + 2, items[i][0])
        if items[i][1]:
            o.textRight(W - 3, y + 2, items[i][1])
        o.color = 1


# Respuestas rápidas (drawReply): las de fábrica y «Cancelar»; corta = siguiente, larga = enviar
QUICK = ["OK", "Recibido", "Voy de camino", "Llego en 10 min", "Estoy bien", "Necesito ayuda", "Cancelar"]


def respuestas(o, sel=1, a="EB1QRS-7"):
    o.setFont("BODY")
    o.box(0, 0, W, BAR)
    o.color = 0
    o.text(2, 1, ("To " if LANG == "en" else "A ") + a)
    o.textRight(W - 2, 1, f"{sel + 1}/{len(QUICK)}")
    o.color = 1
    top = sel - 3 if sel > 3 else 0
    for r in range(4):
        i = top + r
        y = BAR + 1 + r * ROW
        if i == sel:
            o.box(0, y, W, ROW)
        o.color = 0 if i == sel else 1
        o.text(3, y + 2, QUICK[i])
        o.color = 1


def aviso(o, titulo, linea, dots):
    titulo, linea = tr(titulo), tr(linea)  # antes de partir la línea en dos
    def capTop(cy):
        return cy - o.ascent() // 2 - 1
    o.rframe(0, 0, W, 64, 4)
    o.rbox(0, 0, W, 17, 4)
    o.box(0, 10, W, 7)
    o.color = 0
    dots = min(dots, 6)
    dotsW = dots * 7 + 2 if dots else 0
    for i in range(dots):
        o.disc(W - 8 - i * 7, 8, 2)
    o.setFont("POPT")
    if o.textW(titulo) > W - 10 - dotsW:
        o.setFont("BODY")
    tx = 6 if dots else (W - o.textW(titulo)) // 2
    o.text(tx, capTop(8), titulo)
    o.color = 1
    o.setFont("TITLE")
    if o.textW(linea) <= W - 8:
        o.textCenter(capTop(40), linea)
        return
    o.setFont("POPT")
    if o.textW(linea) <= W - 8:
        o.textCenter(capTop(40), linea)
        return
    pal = linea.split(" ")
    k = max(i for i in range(1, len(pal)) if o.textW(" ".join(pal[:i])) <= W - 8)
    o.textCenter(capTop(31), " ".join(pal[:k]))
    o.textCenter(capTop(49), " ".join(pal[k:]))


def sos(o, invertida=True, cuenta=4):
    if invertida:
        o.box(0, 0, W, 64)
        o.color = 0
    o.setFont("HUGE")
    o.textCenter(2, "SOS")
    if cuenta:
        o.setFont("BIG")
        o.textCenter(26, f"en {cuenta} s")
        o.setFont("BODY")
        o.textCenter(51, "Pulsa para cancelar")
    else:
        o.setFont("BIG")
        o.textCenter(28, "ENVIADO")
    o.color = 1


def cardinal(deg):
    return ["N", "NE", "E", "SE", "S", "SO", "O", "NO"][int((deg + 22.5) / 45) % 8]


SOSRX = dict(call="EA4XYZ-9", km=3.2, brg=225, lat=40.38512, lon=-3.74120)


def sos_rx(o, invertida=True, s=SOSRX):
    """Aviso de SOS recibido (display.cpp, drawSosRx)."""
    if invertida:
        o.box(0, 0, W, 64)
        o.color = 0
    o.setFont("POPT")
    o.textCenter(0, "SOS RECIBIDO")
    o.titleCenter(13, s["call"], "BIG")
    o.setFont("BODY")
    o.textCenter(31, f"{s['km']:.1f}km {s['brg']:03.0f}° {cardinal(s['brg'])}")
    o.textCenter(42, f"{s['lat']:.5f} {s['lon']:.5f}")
    o.textCenter(53, "Pulsa: visto")
    o.color = 1


def p_sos_rx(o, s=SOSRX):
    """Página del SOS oído, ya visto (display.cpp, pageSosRx)."""
    barra(o)
    label(o, "SOS oído", "hace 4m")
    o.setFont("BIG")
    o.text(0, 24, s["call"])
    compass(o, 117, 40, 10, s["brg"])
    o.setFont("BODY")
    o.text(0, 41, f"{s['km']:.1f}km {s['brg']:03.0f}° {cardinal(s['brg'])}")
    o.text(0, 52, f"{s['lat']:.5f} {s['lon']:.5f}")
    puntos(o, 7, 0)


# ------------------------------------------------------------------ mensajes (display.cpp)
MSGS = [(True, "EA4XYZ-9", "Estoy en el refugio, bajamos a las 18h. Cambio y corto", "2m"),
        (True, "EB1QRS-7", "Ok, nos vemos en el parking", "14m"),
        (False, "EA1DIG-10", "Digi en marcha, me oyes?", "1h"),
        (False, "EC2ABC-5", "Te oigo -98dBm", "3h")]


def recortar(o, s, ancho):
    """fitEllipsis: si no cabe, acaba en «...»."""
    if o.textW(s) <= ancho:
        return s
    while s and o.textW(s + "...") > ancho:
        s = s[:-1]
    return s + "..."


def partir(o, s, ancho, max_lineas):
    """wrapText: por palabras; si sobra, la última línea acaba en «...»."""
    lineas, act = [], ""
    for p in s.split(" "):
        prueba = (act + " " + p).strip()
        if o.textW(prueba) <= ancho:
            act = prueba
        else:
            lineas.append(act)
            act = p
    lineas.append(act)
    if len(lineas) > max_lineas:
        lineas = lineas[:max_lineas - 1] + [recortar(o, lineas[max_lineas - 1] + "...", ancho)]
    return lineas


def p_mensajes(o):
    barra(o, msgs=2)
    o.setFont("BODY")
    for i, (nuevo, de, m, h) in enumerate(MSGS):
        y = BAR + 2 + i * 12
        if nuevo:
            o.disc(2, y + 4, 2)
        c = de.split("-")[0]
        o.text(7, y, c)
        o.textRight(W, y, h)
        x = 7 + o.textW(c) + 5
        o.text(x, y, recortar(o, tr(m), W - o.textW(h) - 3 - x))
    puntos(o, 7, 4)


def aviso_msg(o, i=0, cuando="ahora"):
    _, de, m, _ = MSGS[i]
    o.rframe(0, 0, W, 64, 4)
    o.rbox(0, 0, W, 15, 4)
    o.box(0, 8, W, 7)
    o.color = 0
    o.xbm(4, 4, 9, 7, ICON_MSG)
    o.setFont("BODY")
    o.text(17, 3, de)
    o.textRight(W - 4, 3, cuando)
    o.color = 1
    for k, l in enumerate(partir(o, tr(m), W - 8, 4)):
        o.text(4, 17 + k * 11, l)


def lector(o, i=0, hace="hace 2m"):
    _, de, m, _ = MSGS[i]
    o.setFont("BODY")
    o.box(0, 0, W, BAR)
    o.color = 0
    o.xbm(2, 2, 9, 7, ICON_MSG)
    o.text(14, 1, de)
    o.textRight(W - 2, 1, hace)
    o.color = 1
    for k, l in enumerate(partir(o, tr(m), W, 4)):
        o.text(0, BAR + 2 + k * 10, l)
    puntos(o, len(MSGS), i)


PANTALLAS = {
    "mensajes": p_mensajes,
    "mensaje-aviso": aviso_msg,
    "mensaje-lector": lector,
    "mensaje-lector-2": lambda o: lector(o, 1, "hace 14m"),
    "inicio-carta": lambda o: (barra(o, msgs=2), o.titleCenter(14, "EA1ABC-7", "BIG"), o.setFont("BODY"),
                               o.textCenter(34, "433.775 MHz SF12"), o.textCenter(47, "Baliza en 1:42"),
                               puntos(o, 7, 0)),
    "sosrx": sos_rx,
    "sosrx-normal": lambda o: sos_rx(o, invertida=False),
    "sosrx-pagina": p_sos_rx,
    "inicio": p_inicio,
    "inicio-rx": lambda o: p_inicio(o, "EA1ABC-7", "Solo escucha"),
    "inicio-bt": lambda o: p_inicio(o, bt=True),
    "inicio-oido": lambda o: (p_inicio(o), franja_rx(o, "RX EA4XYZ-9 12km")),
    "movimiento": p_movimiento,
    "ultimo": p_ultimo,
    "lista": p_lista,
    "digi": p_digi,
    "meteo": p_meteo,
    "canal": p_canal,
    "sistema": p_sistema,
    "esp-inicio-red": lambda o: p_inicio(o, wifi=True, igate=True),
    "esp-inicio-conectando": lambda o: p_inicio(o, wifi=True, igate=False),
    "esp-inicio-wifi": lambda o: p_inicio(o, wifi=True),
    "esp-sistema-wifi": lambda o: p_sistema(o, "WiFi 192.168.1.50", red=True),
    "esp-sistema-igate": lambda o: p_sistema(o, "iGate APRS-IS OK", red=True),
    "esp-aviso-enviando": lambda o: aviso(o, "BALIZA", "Enviando posición", 0),
    "menu": menu,
    "respuestas": respuestas,
    "aviso-recibido": lambda o: aviso(o, "RECIBIDO", "EB1QRS-7", 0),
    "aviso-baliza-pulsando": lambda o: aviso(o, "BALIZA", "Enviar baliza", 2),
    "aviso-baliza": lambda o: aviso(o, "BALIZA", "Enviada", 2),
    "aviso-baliza-no": lambda o: aviso(o, "BALIZA", "Sin posición o TX", 2),
    "aviso-gps-pulsando": lambda o: aviso(o, "GPS", "On / Off", 3),
    "aviso-gps": lambda o: aviso(o, "GPS", "Apagado", 3),
    "aviso-gps-siempre": lambda o: aviso(o, "GPS", "Siempre encendido", 3),
    "aviso-modo-pulsando": lambda o: aviso(o, "MODO", "Cambiar de modo", 4),
    "aviso-modo": lambda o: aviso(o, "MODO", "Tracker + Digi", 4),
    "aviso-modo-sin-indicativo": lambda o: aviso(o, "MODO", "Sin indicativo: ponlo en la web", 4),
    "aviso-sos-pulsando": lambda o: aviso(o, "SOS", "Emergencia", 5),
    "sos": sos,
    "sos-normal": lambda o: sos(o, invertida=False),
    "sos-enviado": lambda o: sos(o, invertida=False, cuenta=0),
    "arranque": lambda o: aviso(o, "Chirptenna", "LoRa APRS  v0.1.1b4", 0),
}


def guardar(o, ruta, escala=4):
    """Como se ve un OLED de 0,96": píxeles blancos con un poco de separación, marco negro redondeado."""
    m = 6 * escala
    img = Image.new("RGB", (W * escala + 2 * m, H * escala + 2 * m), (24, 26, 30))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, img.width - 1, img.height - 1], radius=4 * escala, fill=(24, 26, 30))
    on, off = (235, 244, 255), (10, 12, 16)
    d.rectangle([m - 2, m - 2, m + W * escala + 1, m + H * escala + 1], fill=off)
    for y in range(H):
        for x in range(W):
            if o.px[y][x]:
                d.rectangle([m + x * escala, m + y * escala, m + x * escala + escala - 2, m + y * escala + escala - 2],
                            fill=on)
    img.save(ruta, optimize=True)


def main():
    global LANG
    args = sys.argv[1:]
    if "--lang" in args:
        i = args.index("--lang")
        LANG = args[i + 1]
        del args[i:i + 2]
    salida = SALIDA + ("-" + LANG if LANG != "es" else "")
    if args:
        ruta = args[0]
    else:
        cands = glob.glob(os.path.join(RAIZ, ".pio", "libdeps", "*", "U8g2", "src", "clib", "u8g2_fonts.c"))
        if not cands:
            sys.exit("No encuentro u8g2_fonts.c: compila una vez (pio run) o pasa la ruta")
        ruta = cands[0]
    src = open(ruta, encoding="latin-1").read()
    fuentes = {k: Fuente(cargar_fuente(src, v)) for k, v in {
        "BODY": "u8g2_font_6x10_tf", "TITLE": "u8g2_font_helvB12_tf", "POPT": "u8g2_font_helvB10_tf",
        "BIG": "u8g2_font_helvB14_tf", "HUGE": "u8g2_font_helvB18_tf"}.items()}
    os.makedirs(salida, exist_ok=True)
    for nombre, f in PANTALLAS.items():
        o = Oled(fuentes)
        f(o)
        guardar(o, os.path.join(salida, nombre + ".png"))
    print(len(PANTALLAS), "pantallas en", salida)


if __name__ == "__main__":
    main()
