# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Ilustraciones del manual: el grillo del logo (visto desde arriba, cabeza grande) en distintas
situaciones, más las caritas de las casillas PELIGRO / AVISO / NOTA / CONSEJO.

    python tools/manual/grillos.py      ->  manual/img/grillos/*.pdf (vectorial) y .png

Necesita numpy y matplotlib. Usa los colores y piezas de tools/generar_logo_aprs.py.
"""
import os
import sys

import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Arc, Circle, Ellipse, FancyBboxPatch, PathPatch, Polygon, Rectangle, Wedge
from matplotlib.path import Path

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(AQUI))
import generar_logo_aprs as L  # noqa: E402

RAIZ = os.path.dirname(os.path.dirname(AQUI))
SALIDA = os.path.join(RAIZ, "manual", "img", "grillos")
ROJO, AMBAR, AZUL, VERDE_OK = "#c0392b", "#e09a1a", "#2f6fa8", "#3c8d4f"
AMARILLO, AZUL_PCB, GRIS, GRIS_OSC, PIEL = "#f2c84b", "#1d3557", "#a8b0ad", "#5b6360", "#e8908a"
TINTA = L.TEXTO


# ------------------------------------------------------------------ el grillo
def antenas(ax, ondas=True, tips=None):
    for s in (1, -1):
        c = L.arco(s)
        ax.plot(*c.T, color=L.VERDE_OSCURO, lw=3.6, solid_capstyle="round", zorder=2)
        ax.add_patch(Circle(c[-1], 0.13, color=L.COBRE, zorder=3))
        if ondas:
            d = c[-1] - c[-8]
            ang = np.degrees(np.arctan2(d[1], d[0]))
            for r in (0.4, 0.68):
                ax.add_patch(Arc(c[-1], 2 * r, 2 * r, angle=ang, theta1=-42, theta2=42, color=L.COBRE, lw=3,
                                 capstyle="round", zorder=3))


def patas(ax, delantera=None):
    """delantera: punto (x, y) al que estira la pata delantera derecha (para sujetar cosas)."""
    for s in (1, -1):
        if s == 1 and delantera is not None:
            L.pata(ax, [(0.42, 0.45), (1.0, 0.85), delantera], 6)
        else:
            L.pata(ax, [(s * 0.42, 0.45), (s * 1.05, 0.95), (s * 1.25, 1.45)], 6)
        L.pata(ax, [(s * 0.5, 0.0), (s * 1.25, -0.15), (s * 1.6, 0.25)], 6)
        L.pata(ax, [(s * 0.55, -0.55), (s * 1.35, -1.25), (s * 1.2, -2.55)], 12)
        L.pata(ax, [(s * 1.2, -2.55), (s * 1.55, -3.35)], 5)
        L.pata(ax, [(s * 0.18, -2.95), (s * 0.42, -3.6)], 3.5)


def cuerpo(ax):
    ax.add_patch(Ellipse((0, -1.45), 1.35, 2.75, color=L.VERDE, zorder=3))
    alas = Path([(0, -0.35), (0.62, -1.2), (0.38, -2.75), (0, -2.85), (-0.38, -2.75), (-0.62, -1.2), (0, -0.35)],
                [Path.MOVETO] + [Path.LINETO] * 5 + [Path.CLOSEPOLY])
    ax.add_patch(PathPatch(alas, color=L.VERDE_CLARO, zorder=4))
    for y in (-1.05, -1.6, -2.15):
        ax.plot([-0.42, 0.42], [y, y], color=L.VERDE, lw=2.2, zorder=5)
    ax.plot([0, 0], [-0.4, -2.8], color=L.VERDE, lw=2.2, zorder=5)
    ax.add_patch(Ellipse((0, 0.35), 1.25, 0.95, color=L.VERDE_OSCURO, zorder=6))


def cabeza(ax, ojos="normal", cx=0.0, cy=1.3, k=1.0, z=7):
    ax.add_patch(Circle((cx, cy), 0.78 * k, color=L.VERDE, zorder=z))
    for s in (1, -1):
        ax.add_patch(Ellipse((cx + s * 0.5 * k, cy - 0.28 * k), 0.26 * k, 0.15 * k, color=PIEL, alpha=0.75,
                             zorder=z + 0.5))
        x, y = cx + s * 0.3 * k, cy + 0.12 * k
        if ojos == "feliz":
            ax.plot([x - 0.17 * k, x, x + 0.17 * k], [y - 0.06 * k, y + 0.12 * k, y - 0.06 * k], color=TINTA,
                    lw=2.6 * k, solid_capstyle="round", solid_joinstyle="round", zorder=z + 2)
        elif ojos == "susto":
            ax.add_patch(Circle((x, y), 0.22 * k, color="white", ec=TINTA, lw=1.8 * k, zorder=z + 1))
            ax.add_patch(Circle((x, y + 0.03 * k), 0.07 * k, color=TINTA, zorder=z + 2))
        elif ojos == "x":
            for a, b in ((-1, 1), (1, -1)):
                ax.plot([x - 0.15 * k, x + 0.15 * k], [y + a * 0.15 * k, y + b * 0.15 * k], color=TINTA, lw=2.6 * k,
                        solid_capstyle="round", zorder=z + 2)
        elif ojos == "dormido":
            ax.plot([x - 0.16 * k, x + 0.16 * k], [y, y], color=TINTA, lw=2.6 * k, solid_capstyle="round", zorder=z + 2)
        elif ojos == "serio":
            ax.add_patch(Circle((x, y), 0.17 * k, color=TINTA, zorder=z + 1))
            ax.add_patch(Circle((x - 0.05 * k, y + 0.06 * k), 0.06 * k, color="white", zorder=z + 2))
            ax.plot([x - 0.2 * k * s, x + 0.2 * k * s], [y + 0.32 * k, y + 0.22 * k], color=TINTA, lw=2.4 * k,
                    solid_capstyle="round", zorder=z + 2)
        else:
            ax.add_patch(Circle((x, y), 0.19 * k, color=TINTA, zorder=z + 1))
            ax.add_patch(Circle((x - 0.06 * k, y + 0.07 * k), 0.07 * k, color="white", zorder=z + 2))
    if ojos in ("feliz", "normal"):   # sonrisa
        ax.add_patch(Arc((cx, cy - 0.2 * k), 0.36 * k, 0.24 * k, theta1=200, theta2=340, color=TINTA, lw=2.2 * k,
                         zorder=z + 2))


def auriculares(ax, z=7.8):
    t = np.linspace(0, 1, 60)[:, None]
    p0, p1, p2 = np.array([-0.82, 1.3]), np.array([0, 2.75]), np.array([0.82, 1.3])
    b = (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2
    ax.plot(*b.T, color=L.NEGRO, lw=4.5, solid_capstyle="round", zorder=z)
    for s in (1, -1):
        ax.add_patch(Ellipse((s * 0.82, 1.25), 0.36, 0.6, color=L.NEGRO, zorder=z + 0.1))
        ax.add_patch(Ellipse((s * 0.82, 1.25), 0.17, 0.32, color=L.COBRE, zorder=z + 0.2))


def grillo(ax, ojos="normal", ondas=True, delantera=None, cascos=False):
    antenas(ax, ondas)
    patas(ax, delantera)
    cuerpo(ax)
    cabeza(ax, ojos)
    if cascos:
        auriculares(ax)


def gota(ax, x, y, s=0.3, z=12):
    p = Path([(x, y + s), (x + s * 0.55, y - s * 0.1), (x, y - s * 0.55), (x - s * 0.55, y - s * 0.1), (x, y + s)],
             [Path.MOVETO, Path.CURVE3, Path.CURVE3, Path.CURVE3, Path.CURVE3])
    ax.add_patch(PathPatch(p, color="#7fc4e8", zorder=z))


def bocadillo(ax, x, y, texto, w=None, color=TINTA, fs=11):
    ax.text(x, y, texto, ha="center", va="center", fontsize=fs, fontweight="bold", color=color, zorder=20,
            bbox=dict(boxstyle="round,pad=0.4", fc="white", ec=color, lw=1.5))


# ------------------------------------------------------------------ escenas
def portada(ax):
    """El grillo del logo, contento, con su emisora y su llave."""
    L.grillo(ax)   # el del logo, tal cual
    for i, (x, y) in enumerate(((-2.3, 2.2), (-2.9, 1.3), (2.6, 3.9))):
        ax.text(x, y, "♪" if i % 2 else "♫", fontsize=20, color=L.COBRE, ha="center")


def flasheo(ax):
    grillo(ax, "susto", delantera=(1.85, 1.6))
    ax.add_patch(FancyBboxPatch((2.0, -1.6), 1.7, 2.4, boxstyle="round,pad=0.06", color=AZUL_PCB, zorder=1))
    ax.add_patch(FancyBboxPatch((2.45, -0.75), 0.8, 0.8, boxstyle="round,pad=0.02", color="#c9ccd1", zorder=1.1))
    ax.add_patch(Circle((2.3, 0.5), 0.1, color=ROJO, zorder=1.1))
    for i in range(7):
        ax.add_patch(Circle((2.15, -1.4 + i * 0.3), 0.05, color=L.COBRE, zorder=1.1))
        ax.add_patch(Circle((3.55, -1.4 + i * 0.3), 0.05, color=L.COBRE, zorder=1.1))
    ax.add_patch(FancyBboxPatch((2.65, 0.75), 0.42, 0.3, boxstyle="round,pad=0.02", color=GRIS, zorder=1.2))
    t = np.linspace(0, 1, 50)[:, None]
    p0, p1, p2 = np.array([1.85, 1.6]), np.array([2.5, 2.8]), np.array([2.86, 1.1])
    c = (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2
    ax.plot(*c.T, color=L.NEGRO, lw=3.5, solid_capstyle="round", zorder=1.3)
    bocadillo(ax, 2.85, -2.45, "RESET ×2", color=L.COBRE_OSCURO)
    gota(ax, -0.95, 1.9)


def portatil(ax):
    """Configurando desde la web."""
    grillo(ax, "normal", ondas=False, delantera=(1.7, 2.0))
    ax.add_patch(FancyBboxPatch((1.4, 1.9), 2.6, 1.7, boxstyle="round,pad=0.06", color=GRIS_OSC, zorder=1))
    ax.add_patch(FancyBboxPatch((1.55, 2.05), 2.3, 1.4, boxstyle="round,pad=0.02", color="#f4f1e8", zorder=1.1))
    ax.add_patch(Rectangle((1.55, 3.2), 2.3, 0.25, color=L.VERDE, zorder=1.2))
    for i, w in enumerate((1.6, 1.1, 1.4)):
        ax.add_patch(Rectangle((1.75, 2.85 - i * 0.28), w, 0.12, color=GRIS, zorder=1.2))
    ax.add_patch(FancyBboxPatch((1.2, 1.55), 3.0, 0.3, boxstyle="round,pad=0.04", color=GRIS, zorder=1))
    bocadillo(ax, -2.6, -3.2, "EA1ABC", color=L.VERDE)


def boton(ax):
    """Contando pulsaciones."""
    grillo(ax, "serio", ondas=False, delantera=(1.95, 2.25))
    ax.add_patch(Circle((2.3, 2.6), 0.62, color=GRIS_OSC, zorder=1))
    ax.add_patch(Circle((2.3, 2.6), 0.45, color=ROJO, zorder=1.1))
    for i, n in enumerate("1234"):
        ax.text(-3.3 + i * 0.5, 1.4 - i * 0.55, n, fontsize=13 + 2 * i, fontweight="bold", color=L.COBRE,
                ha="center", va="center", rotation=10 - 6 * i)
    ax.text(-2.6, -1.6, "¿…5?", fontsize=12, fontweight="bold", color=ROJO, ha="center")


def tracker(ax):
    """De ruta por el monte con el tracker."""
    for (x, h, c) in ((-2.6, 3.0, "#9fb8a3"), (2.2, 3.8, "#b9cbbb")):
        ax.add_patch(Polygon([(x - 2.0, -3.9), (x, -3.9 + h), (x + 2.0, -3.9)], color=c, zorder=0))
        ax.add_patch(Polygon([(x - 0.45, -3.9 + h - 0.8), (x, -3.9 + h), (x + 0.45, -3.9 + h - 0.8)], color="white",
                             zorder=0.1))
    grillo(ax, "feliz")
    ax.add_patch(FancyBboxPatch((-0.55, -2.35), 1.1, 1.5, boxstyle="round,pad=0.12", color="#b5532c", zorder=5.5))
    ax.add_patch(FancyBboxPatch((-0.4, -1.75), 0.8, 0.5, boxstyle="round,pad=0.06", color="#8f3f1f", zorder=5.6))
    for s in (1, -1):
        ax.plot([s * 0.5, s * 0.45], [-0.95, 0.25], color="#5a2a14", lw=3, zorder=5.7)
    ax.plot([0.3, 0.55], [-0.9, 0.6], color=L.NEGRO, lw=2.5, zorder=5.8)   # antenita del tracker
    ax.add_patch(Circle((0.56, 0.62), 0.07, color=L.COBRE, zorder=5.9))


def digi(ax):
    """En lo alto de un mástil, repitiendo."""
    for x0, x1 in ((-0.9, -0.2), (0.9, 0.2)):
        ax.plot([x0, x1], [-4.2, 0.0], color=GRIS_OSC, lw=3, zorder=0)
    for y in np.arange(-3.7, -0.2, 0.7):
        f = (y + 4.2) / 4.2
        a = -0.9 + 0.7 * f
        ax.plot([a, -a], [y, y], color=GRIS_OSC, lw=2, zorder=0)
        ax.plot([a, -a + 0.15], [y, y + 0.7], color=GRIS, lw=1.2, zorder=0)
    ax.add_patch(Rectangle((-0.9, -0.2), 1.8, 0.25, color=GRIS_OSC, zorder=0.5))
    ax.add_patch(Circle((0.0, 0.2), 0.12, color=ROJO, zorder=0.6))
    grillo(ax, "feliz")
    for s in (1, -1):
        for r in (1.0, 1.4):
            ax.add_patch(Arc((s * 3.2, 1.6), r, r, angle=0 if s > 0 else 180, theta1=-50, theta2=50, color=L.COBRE,
                             lw=2.4, zorder=1))
    bocadillo(ax, 2.9, -2.6, "WIDE1-1", color=L.VERDE, fs=9)


def rx(ax):
    grillo(ax, "dormido", ondas=False, cascos=True)
    for i, (x, y) in enumerate(((1.4, 2.7), (2.0, 3.2), (2.7, 3.6))):
        ax.text(x, y, "♪" if i % 2 == 0 else "♫", fontsize=15 + 3 * i, color=L.COBRE, ha="center")
    ax.text(-2.6, 3.35, "cri-cri…", fontsize=11, style="italic", color=L.VERDE)


def sos(ax):
    grillo(ax, "susto", ondas=False)
    for a in range(-40, 221, 40):
        r = np.radians(a)
        ax.plot([np.cos(r) * 0.7, np.cos(r) * 1.15], [2.45 + np.sin(r) * 0.7, 2.45 + np.sin(r) * 1.15],
                color=AMARILLO, lw=3.5, solid_capstyle="round", zorder=10)
    ax.add_patch(Wedge((0, 2.05), 0.45, 0, 180, color=ROJO, zorder=10))
    ax.add_patch(FancyBboxPatch((-0.5, 1.92), 1.0, 0.16, boxstyle="round,pad=0.02", color=GRIS, zorder=10.1))
    ax.add_patch(Circle((-0.13, 2.27), 0.07, color="white", alpha=0.8, zorder=10.2))
    ax.text(2.7, 2.4, "SOS", ha="center", fontsize=22, fontweight="bold", color=ROJO, rotation=-12)


def frito(ax):
    grillo(ax, "x", ondas=False)
    for s in (1, -1):
        tip = L.arco(s)[-1]
        ax.add_patch(Polygon([(tip[0] - 0.3, tip[1]), (tip[0] - 0.05, tip[1] + 1.0), (tip[0] + 0.12, tip[1] + 0.55),
                              (tip[0] + 0.3, tip[1])], closed=True, color="#e8743b", zorder=4))
        ax.add_patch(Polygon([(tip[0] - 0.14, tip[1]), (tip[0], tip[1] + 0.55), (tip[0] + 0.14, tip[1])], closed=True,
                             color=AMARILLO, zorder=4.1))
        for i, r in enumerate((0.2, 0.27, 0.34)):
            ax.add_patch(Circle((tip[0] - s * 0.2 * i, tip[1] + 1.25 + i * 0.45), r, color="#b9bdbb", alpha=0.85,
                                zorder=3.5))
    bocadillo(ax, 0, -3.95, "¿más de 1 dBm? ¡¡NO!!", color=ROJO, fs=10)


def lupa(ax):
    """Buscando el fallo."""
    grillo(ax, "serio", ondas=False, delantera=(1.55, 1.95))
    ax.plot([1.55, 2.1], [1.95, 2.55], color="#6b4a2b", lw=6, solid_capstyle="round", zorder=9)
    ax.add_patch(Circle((2.55, 3.0), 0.6, color="#cfe8f5", alpha=0.6, zorder=9.1))
    ax.add_patch(Circle((2.55, 3.0), 0.6, fill=False, ec=GRIS_OSC, lw=4, zorder=9.2))
    ax.text(-3.0, 1.7, "¿?", fontsize=20, fontweight="bold", color=L.COBRE, ha="center")


# caritas para las casillas (solo la cabeza, con un accesorio)
def cara_peligro(ax):
    cabeza(ax, "x", 0, 0, 1.0)
    ax.add_patch(Polygon([(0.75, 0.55), (1.05, 1.3), (0.98, 0.95), (1.3, 1.05), (0.95, 0.3)], color=AMARILLO,
                         ec=ROJO, lw=1, zorder=12))


def cara_aviso(ax):
    cabeza(ax, "susto", 0, 0, 1.0)
    ax.text(0.95, 0.65, "!", fontsize=26, fontweight="bold", color=AMBAR, ha="center", va="center", zorder=12)


def cara_nota(ax):
    cabeza(ax, "normal", 0, 0, 1.0)
    ax.add_patch(Rectangle((0.55, 0.15), 0.6, 0.75, color="white", ec=AZUL, lw=1.5, zorder=12))
    for i in range(3):
        ax.plot([0.65, 1.05], [0.75 - i * 0.2, 0.75 - i * 0.2], color=AZUL, lw=1.2, zorder=12.1)


def cara_consejo(ax):
    cabeza(ax, "feliz", 0, 0, 1.0)
    ax.add_patch(Circle((0.95, 0.8), 0.3, color=AMARILLO, zorder=12))
    ax.add_patch(Rectangle((0.85, 0.42), 0.2, 0.14, color=GRIS_OSC, zorder=12))
    for a in (30, 90, 150):
        r = np.radians(a)
        ax.plot([0.95 + 0.4 * np.cos(r), 0.95 + 0.55 * np.cos(r)], [0.8 + 0.4 * np.sin(r), 0.8 + 0.55 * np.sin(r)],
                color=AMBAR, lw=2, solid_capstyle="round", zorder=12)


ESCENAS = {
    "portada": (portada, (-3.8, 3.8, -3.9, 4.4)),
    "flasheo": (flasheo, (-3.9, 4.0, -3.9, 4.3)),
    "portatil": (portatil, (-3.9, 4.3, -3.9, 4.3)),
    "boton": (boton, (-3.9, 3.6, -3.9, 4.4)),
    "tracker": (tracker, (-4.6, 4.4, -3.9, 4.3)),
    "digi": (digi, (-4.2, 4.2, -4.2, 4.3)),
    "rx": (rx, (-3.9, 3.6, -3.9, 4.3)),
    "sos": (sos, (-3.6, 3.8, -3.9, 4.3)),
    "frito": (frito, (-3.9, 3.9, -4.4, 6.4)),
    "lupa": (lupa, (-3.8, 3.6, -3.9, 4.3)),
    "cara-peligro": (cara_peligro, (-1.0, 1.65, -1.0, 1.65)),
    "cara-aviso": (cara_aviso, (-1.0, 1.65, -1.0, 1.65)),
    "cara-nota": (cara_nota, (-1.0, 1.65, -1.0, 1.65)),
    "cara-consejo": (cara_consejo, (-1.0, 1.65, -1.0, 1.65)),
}


def main():
    os.makedirs(SALIDA, exist_ok=True)
    for nombre, (f, (x0, x1, y0, y1)) in ESCENAS.items():
        alto = 4.0
        fig, ax = plt.subplots(figsize=(alto * (x1 - x0) / (y1 - y0), alto))
        ax.set_xlim(x0, x1)
        ax.set_ylim(y0, y1)
        ax.set_aspect("equal")
        ax.axis("off")
        fig.subplots_adjust(0, 0, 1, 1)
        f(ax)
        for ext in ("pdf", "png"):
            fig.savefig(os.path.join(SALIDA, f"{nombre}.{ext}"), transparent=True, dpi=150)
        plt.close(fig)
    print(len(ESCENAS), "ilustraciones en", SALIDA)


if __name__ == "__main__":
    main()
