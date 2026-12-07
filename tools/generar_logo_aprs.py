# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Logo de Chirptenna APRS: el grillo de la familia Chirptenna (visto desde arriba, mismo cuerpo que en Chirptenna
y Chirptenna Wire) de radioaficionado: auriculares, un manipulador de CW delante y ondas saliendo de las antenas.
El nombre lleva «APRS» en verde.

Uso:  python tools/generar_logo_aprs.py      (escribe en docs/img/)
-> img/logo-aprs.svg/.png y img/logo-aprs-oscuro.svg/.png (icono + nombre), img/grillo-aprs.svg/.png (icono),
   img/icono-192.png, img/icono-512.png y img/favicon-32.png / favicon-16.png
Requiere numpy y matplotlib.
"""
import os

import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Ellipse, Circle, PathPatch, FancyBboxPatch, Arc
from matplotlib.path import Path

AQUI = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'docs', 'img')

# Colores de la familia Chirptenna
COBRE = '#c8892b'
COBRE_OSCURO = '#8a5a17'
VERDE = '#2f6b3a'
VERDE_CLARO = '#4f9a5c'
VERDE_OSCURO = '#1f4a28'
TEXTO = '#1f2a24'
TEXTO_OSC = '#f1efe6'
# Propios de APRS
NEGRO = '#26292c'            # auriculares y base del manipulador
BORDE = '#6b737c'            # borde de lo negro sobre fondo oscuro
APRS = {'claro': VERDE, 'oscuro': '#7cc489'}


def arco(s, n=200):
    """Curva de cada antena: la misma que en el resto de la familia (Bézier cúbica)."""
    p = np.array([(s*0.12, 1.25), (s*0.75, 2.35), (s*1.55, 3.05), (s*2.55, 3.45)])
    t = np.linspace(0, 1, n)[:, None]
    return (1 - t)**3*p[0] + 3*(1 - t)**2*t*p[1] + 3*(1 - t)*t**2*p[2] + t**3*p[3]


def antena(ax, s, k, simple):
    c = arco(s)
    ax.plot(*c.T, color=VERDE_OSCURO, lw=3.6*k, solid_capstyle='round', zorder=2)
    ax.add_patch(Circle(c[-1], 0.13, color=COBRE, zorder=3))
    # ondas: arcos centrados en la punta, hacia fuera
    d = c[-1] - c[-8]
    ang = np.degrees(np.arctan2(d[1], d[0]))
    radios = (0.42,) if simple else (0.4, 0.68)
    for r in radios:
        ax.add_patch(Arc(c[-1], 2*r, 2*r, angle=ang, theta1=-42, theta2=42, color=COBRE, lw=3.0*k,
                         capstyle='round', zorder=3))


def pata(ax, puntos, ancho):
    ax.plot(*np.array(puntos).T, color=VERDE_OSCURO, lw=ancho, solid_capstyle='round', solid_joinstyle='round', zorder=1)


def caja(ax, x, y, w, h, oscuro, z, pad=0.04):
    if oscuro:
        ax.add_patch(FancyBboxPatch((x - 0.03, y - 0.03), w + 0.06, h + 0.06, boxstyle=f'round,pad={pad}',
                                    color=BORDE, zorder=z - 0.05))
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle=f'round,pad={pad}', color=NEGRO, zorder=z))


def emisora(ax, k, oscuro, simple):
    """Emisora delante de la cabeza, entre las antenas (cabe entre y=1,95 y 2,6 sin tocarlas):
    pantalla, dial de cobre y, si no es el favicon, dos botones."""
    if not simple:       # cable de los auriculares (copa izquierda) a la emisora
        t = np.linspace(0, 1, 40)[:, None]
        p0, p1, p2 = np.array([-0.72, 1.08]), np.array([-1.0, 1.9]), np.array([-0.46, 2.12])
        c = (1 - t)**2*p0 + 2*(1 - t)*t*p1 + t**2*p2
        ax.plot(*c.T, color=NEGRO, lw=1.8*k, solid_capstyle='round', zorder=2.4)
    caja(ax, -0.42, 1.98, 0.84, 0.6, oscuro, 2.5)
    ax.add_patch(FancyBboxPatch((-0.33, 2.33), 0.36, 0.16, boxstyle='round,pad=0.02', color='#e0b84f', zorder=2.6))
    ax.add_patch(Circle((0.22, 2.2), 0.14, color=COBRE, zorder=2.6))
    ax.add_patch(Circle((0.22, 2.2), 0.05, color=NEGRO, zorder=2.7))
    if not simple:
        for x in (-0.27, -0.12):
            ax.add_patch(Circle((x, 2.13), 0.045, color=TEXTO_OSC, zorder=2.6))


def llave(ax, k, oscuro):
    """Manipulador bajo la pata delantera derecha: la punta de la pata cae sobre el pomo.
    Un cable lo une a la emisora."""
    t = np.linspace(0, 1, 40)[:, None]
    p0, p1, p2 = np.array([1.62, 2.02]), np.array([1.1, 2.55]), np.array([0.46, 2.3])
    cable = (1 - t)**2*p0 + 2*(1 - t)*t*p1 + t**2*p2
    ax.plot(*cable.T, color=NEGRO, lw=1.8*k, solid_capstyle='round', zorder=0.4)
    caja(ax, 1.42, 1.62, 0.42, 0.36, oscuro, 0.5, pad=0.03)
    ax.plot([1.63, 1.33], [1.8, 1.5], color=COBRE, lw=3.2*k, solid_capstyle='round', zorder=0.6)   # palanca
    ax.add_patch(Circle((1.3, 1.47), 0.15, color=NEGRO, zorder=0.7))                               # pomo
    ax.add_patch(Circle((1.3, 1.47), 0.15, fill=False, ec=COBRE, lw=1.4*k, zorder=0.8))


def auriculares(ax, k, oscuro):
    """Diadema por encima de la cabeza (sobre los ojos) y una copa a cada lado."""
    t = np.linspace(0, 1, 60)[:, None]
    p0, p1, p2 = np.array([-0.58, 1.05]), np.array([0, 1.95]), np.array([0.58, 1.05])
    banda = (1 - t)**2*p0 + 2*(1 - t)*t*p1 + t**2*p2
    if oscuro:
        ax.plot(*banda.T, color=BORDE, lw=5.6*k, solid_capstyle='round', zorder=7.4)
    ax.plot(*banda.T, color=NEGRO, lw=4.0*k, solid_capstyle='round', zorder=7.5)
    for s in (1, -1):
        if oscuro:
            ax.add_patch(Ellipse((s*0.58, 1.02), 0.34, 0.52, color=BORDE, zorder=7.6))
        ax.add_patch(Ellipse((s*0.58, 1.02), 0.3, 0.48, color=NEGRO, zorder=7.7))
        ax.add_patch(Ellipse((s*0.58, 1.02), 0.14, 0.26, color=COBRE, zorder=7.8))


def grillo(ax, k=1.0, oscuro=False, simple=False):
    for s in (1, -1):
        antena(ax, s, k, simple)
    for s in (1, -1):
        pata(ax, [(s*0.42, 0.45), (s*1.05, 0.95), (s*1.25, 1.45)], 6*k)
        pata(ax, [(s*0.5, 0.0), (s*1.25, -0.15), (s*1.6, 0.25)], 6*k)
        pata(ax, [(s*0.55, -0.55), (s*1.35, -1.25), (s*1.2, -2.55)], 12*k)
        pata(ax, [(s*1.2, -2.55), (s*1.55, -3.35)], 5*k)
        pata(ax, [(s*0.18, -2.95), (s*0.42, -3.6)], 3.5*k)
    ax.add_patch(Ellipse((0, -1.45), 1.35, 2.75, color=VERDE, zorder=3))
    alas = Path([(0, -0.35), (0.62, -1.2), (0.38, -2.75), (0, -2.85), (-0.38, -2.75), (-0.62, -1.2), (0, -0.35)],
                [Path.MOVETO] + [Path.LINETO]*5 + [Path.CLOSEPOLY])
    ax.add_patch(PathPatch(alas, color=VERDE_CLARO, zorder=4))
    for y in (-1.05, -1.6, -2.15):
        ax.plot([-0.42, 0.42], [y, y], color=VERDE, lw=2.2*k, zorder=5)
    ax.plot([0, 0], [-0.4, -2.8], color=VERDE, lw=2.2*k, zorder=5)
    ax.add_patch(Ellipse((0, 0.35), 1.25, 0.95, color=VERDE_OSCURO, zorder=6))
    ax.add_patch(Circle((0, 1.05), 0.48, color=VERDE, zorder=7))
    for s in (1, -1):
        ax.add_patch(Circle((s*0.25, 1.2), 0.11, color=TEXTO, zorder=8))
        ax.add_patch(Circle((s*0.22, 1.24), 0.035, color='white', zorder=9))
    auriculares(ax, k, oscuro)
    emisora(ax, k, oscuro, simple)
    if not simple:
        llave(ax, k, oscuro)


def lienzo_icono():
    fig, ax = plt.subplots(figsize=(4, 4))
    ax.set_xlim(-3.7, 3.7); ax.set_ylim(-3.9, 4.3); ax.set_aspect('equal'); ax.axis('off')
    fig.subplots_adjust(0, 0, 1, 1)
    return fig, ax


def guardar(fig, nombre, exts=('svg', 'png'), dpi=200):
    for ext in exts:
        fig.savefig(os.path.join(AQUI, f'{nombre}.{ext}'), transparent=True, dpi=dpi if ext == 'png' else None)
    plt.close(fig)


def logo_texto(nombre, oscuro):
    # 2,633 unidades por pulgada, como el logo de Wire: así el texto de 58 pt ocupa lo mismo y no se monta
    x0, x1, y0, y1 = -3.7, 25.0, -3.9, 4.15
    fig, ax = plt.subplots(figsize=((x1 - x0)/2.633, (y1 - y0)/2.633))
    grillo(ax, oscuro=oscuro)
    tema = 'oscuro' if oscuro else 'claro'
    kw = dict(fontsize=58, fontweight='bold', va='center', ha='left', family='DejaVu Sans')
    ax.set_xlim(x0, x1); ax.set_ylim(y0, y1); ax.set_aspect('equal'); ax.axis('off')
    fig.subplots_adjust(0, 0, 1, 1)
    r = fig.canvas.get_renderer()
    x = 3.9
    for palabra, color, hueco in (('Chirp', TEXTO_OSC if oscuro else TEXTO, 0.0), ('tenna', COBRE, 0.9),
                                  ('APRS', APRS[tema], 0.0)):
        t = ax.text(x, 0.35, palabra, color=color, **kw)
        bb = t.get_window_extent(r).transformed(ax.transData.inverted())
        x = bb.x1 + hueco          # «Chirptenna» junto y un espacio antes de «APRS»
    ax.text(3.95, -1.85, 'LoRa APRS · tracker & digipeater', color=VERDE_CLARO if oscuro else VERDE, fontsize=15,
            va='center', ha='left', family='DejaVu Sans')
    ax.set_xlim(x0, x1); ax.set_ylim(y0, y1); ax.set_aspect('equal'); ax.axis('off')
    fig.subplots_adjust(0, 0, 1, 1)
    guardar(fig, nombre)


def main():
    logo_texto('logo-aprs', oscuro=False)
    logo_texto('logo-aprs-oscuro', oscuro=True)
    fig, ax = lienzo_icono()
    grillo(ax, oscuro=True)      # cae sobre fondo claro u oscuro según el tema: lo negro siempre con borde
    guardar(fig, 'grillo-aprs')
    for px, k in ((512, 1.0), (192, 1.3)):
        fig, ax = lienzo_icono()
        grillo(ax, k=k, oscuro=True)
        guardar(fig, f'icono-{px}', exts=('png',), dpi=px/4)
    for px in (32, 16):          # favicon: sin manipulador y con una sola onda
        fig, ax = lienzo_icono()
        grillo(ax, k=1.9 if px == 32 else 2.3, oscuro=True, simple=True)
        guardar(fig, f'favicon-{px}', exts=('png',), dpi=px/4)
    print('Logo guardado en', AQUI)


if __name__ == '__main__':
    main()
