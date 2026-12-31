# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Imágenes del README: capturas de la app de verdad (docs/app) con datos de ejemplo, y la portada.

    python tools/capturas_readme.py [ruta/a/chrome-o-edge]            ->  docs/img/readme/
    python tools/capturas_readme.py --manual [ruta/a/chrome-o-edge]   ->  manual/img/app/ y app-en/

Sirve docs/ en local, abre la app en Chrome o Edge sin ventana, le mete estaciones y mensajes
inventados y la fotografía dentro de un marco de móvil. La portada junta esas capturas con las
pantallas del equipo de manual/img/ (pantallas_*.py). Necesita internet (Leaflet y el mapa de
OpenStreetMap) y Pillow.
"""
import functools
import http.server
import io
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor

from PIL import Image

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SALIDA = os.path.join(RAIZ, "docs", "img", "readme")
ANCHO, ALTO = 390, 800

# Datos de ejemplo: se inyectan después de main.js, así que ven sus variables
DATOS = r"""
(() => {
  const vista = new URLSearchParams(location.search).get('vista');
  const T = Date.now(), min = 60e3, tx = (es, en) => (I18N.lang === 'en' ? en : es);
  link.proto = 'chirp';
  link.t = { connected: () => true, write: async () => {}, close() {}, available: () => true };
  sos.alarm = () => {};
  ui.conn('on');
  const yo = [40.7893, -4.0052];
  dev.hello = { evt: 'hello', board: 'T-Beam', version: '0.3.0' };
  dev.status = { evt: 'status', call: 'EA1ABC-7', uptime: 15780, battery: { pct: 82, v: 3.98 }, air: { ch: 4.2, tx: .3 },
    gps: { on: true, fix: true, sats: 9, lat: yo[0], lon: yo[1], speed: 4, alt: 1860 }, counters: { rx: 214, tx: 31, digi: 0 } };
  ui.status(dev.status);
  const est = (call, tabla, sim, comment, hace, rssi, snr, pts, extra) => {
    const n = pts.length;
    const s = store.stations[call] = { call, table: tabla, sym: sim, comment, first: T - 5 * 3600e3, last: T - hace * min, n: 6 + n, rssi, snr, rssiT: T,
      lat: pts[n - 1][0], lon: pts[n - 1][1], track: pts.map((p, i) => [p[0], p[1], T - (hace + (n - 1 - i) * 6) * min]), ...extra };
    map.update(s);
  };
  est('EA1ABC-7', '/', '[', '', 1, null, null, [[40.7786,-4.0098],[40.7801,-4.0081],[40.7815,-4.0089],[40.7831,-4.0072],[40.7849,-4.0077],[40.7862,-4.0060],[40.7879,-4.0064],yo], { me: true, speed: 4 });
  est('EB1QRS-7', '/', '[', tx('En el refugio', 'At the hut'), 4, -98, 7.5, [[40.8048,-3.9900],[40.8027,-3.9921],[40.8012,-3.9909],[40.7990,-3.9932],[40.7968,-3.9940]], { speed: 3 });
  est('EA4XYZ-9', '/', '>', 'QRV 433.775', 2, -112, -3.2, [[40.7455,-4.0440],[40.7510,-4.0385],[40.7562,-4.0402],[40.7610,-4.0330],[40.7672,-4.0301],[40.7720,-4.0228]], { speed: 46, course: 38 });
  est('EA1DIG-10', 'L', '#', tx('Digi solar 1 dig', 'Solar digi'), 9, -87, 9.8, [[40.7961,-4.0258]], {});
  est('EA4IGT-10', 'L', '&', 'iGate LoRa', 12, -119, -9.5, [[40.7560,-3.9935]], {});
  est('EC2ABC-5', '/', 'b', tx('Ruta en bici', 'Bike ride'), 21, -121, -12, [[40.7672,-3.9790],[40.7699,-3.9832],[40.7690,-3.9885],[40.7732,-3.9920]], { speed: 18, via: 'EA1DIG-10', hops: 1, wide: 'W1-1' });
  est('EA4WX-13', '/', '_', '', 16, -104, 2.4, [[40.8105,-4.0150]], { wx: { tempC: 3, hum: 78, hPa: 1016, windKmh: 22 }, via: 'EA1DIG-10, EA4DGT-3', hops: 2, wide: 'W2-2' });
  const m = (peer, dir, text, h, x) => store.msgs.push({ k: peer + h + text, peer, dir, text, t: T - h * min, id: String(100 - h), state: dir === 'out' ? 'acked' : undefined, tries: 1, sentT: T - h * min, ...x });
  m('EB1QRS-7', 'in', tx('Buenas! Ya estamos arriba', 'Hi! We made it to the top'), 34); m('EB1QRS-7', 'out', tx('Genial, que tal el tiempo?', 'Great, how is the weather?'), 32);
  m('EB1QRS-7', 'in', tx('3 grados y mucho viento, pero despejado', '3 degrees and very windy, but clear'), 30); m('EB1QRS-7', 'out', tx('Salgo ahora del puerto, os veo en el mapa', 'Leaving now, see you on the map'), 26);
  m('EB1QRS-7', 'in', tx('Te vemos nosotros tambien. Cuidado con el hielo en la umbria', 'We see you too. Mind the ice'), 22); m('EB1QRS-7', 'out', tx('Recibido, voy con crampones', 'Roger, I have crampons'), 21);
  m('EB1QRS-7', 'in', tx('Estamos en el refugio, bajamos a las 18h', 'We are at the hut, heading down at 6pm'), 4); m('EB1QRS-7', 'out', tx('Llego en 10 min', 'There in 10 min'), 2);
  store.read['EB1QRS-7'] = T;
  store.prefs.trails = true; store.prefs.age = 86400;
  if (vista === 'chat') { ui.show('chat'); chat.openConv('EB1QRS-7'); }
  if (vista === 'mapa') { ui.show('map'); map.m.invalidateSize(); map.m.setView([40.7815, -3.9985], 12, { animate: false }); }
  if (vista === 'oidos') { ui.show('heard'); heard.render(); }
  if (vista === 'sos') {
    ui.show('map'); map.m.setView([40.7815, -4.0045], 12, { animate: false });
    store.sos['EB1QRS-7'] = { call: 'EB1QRS-7', t: T - 20e3, first: T - 50e3, n: 2, lat: 40.7968, lon: -3.9940, rssi: -98, snr: 7.5, via: '', comment: tx('EMERGENCIA', 'EMERGENCY'), ackT: 0 };
    sos.show('EB1QRS-7');
  }
  // PIN, claves y administración por radio
  const sd = (x) => sec.on({ pinDefault: false, mustPin: false, screen: true, code: false, pairing: 154, remote: false, maxAdmins: 4, maxNodes: 12,
    pub: 'mT4xQ9vLk2RzN7bWc5YpHs8dJf3GaE6uTi1oXrKqBvM', fp: 'K7QM 2XWD 9RTB', wifiKey: 'h7Kp2mWx9RtQ', admins: [],
    nodes: [{ call: 'EA1DIG-10', fp: 'T4NC 8HJE 0VPA' }, { call: 'EA1DIG-11', fp: '5GZR W3KD M6YS' }], ...x });
  dev.config = { callsign: 'EA1ABC', ssid: 7, tx: true, mode: 'tracker', radio: { freq: 433.775, bw: 125, sf: 12, cr: 5 } };
  const digi = 'EA1DIG-10';
  if (vista === 'pin') sd({ pinDefault: true, mustPin: true });
  if (vista === 'claves') { sd({ remote: true, admins: [{ call: 'EA1ABC-9', fp: 'B2HF 7QXN C4TJ' }, { call: 'EB1QRS-7', fp: '9MVD 3WPK E8ZR' }] }); page.open(keysView); }
  if (vista === 'admin' || vista === 'radio') {
    sd();
    adm.s = { state: 'open', node: digi, until: T + 141e3, wait: false, tries: 0, mine: null };
    if (vista === 'admin') adm.trials[digi] = { what: 'power=14', until: T + 548e3, radio: '' };
    adm.logs[digi] = [{ q: 'set power 14', text: tx('A PRUEBA 10 min power=14', 'TRIAL 10 min power=14'), sig: true, t: T - 52e3 },
      { q: 'status', text: 'Digi 0.3.0 3.92V 71% 12rep/h 3d4h', sig: true, t: T - 80e3 }];
    page.open(admView(digi));
    if (vista === 'radio') { page.cur.panel = 'radio'; page.render(); $('#pageBody .panel').scrollIntoView({ block: 'center' }); }
  }
  if (vista === 'telemetria') {
    const d = [];
    for (let i = 47; i >= 0; i--) {
      const h = new Date(T - i * 30 * min).getHours() + new Date(T - i * 30 * min).getMinutes() / 60, sol = Math.max(0, Math.sin((h - 8) / 11 * Math.PI));
      if (i === 20 || i === 21 || i === 22 || i === 23) continue;
      d.push([T - i * 30 * min - 4 * min, String(100 - i), 385 + Math.round(26 * sol - (h < 8 ? h : 0)), 4 + Math.round(13 * sol), 14 + (i * 7) % 11, 5 + (i * 5) % 8, 3 + (i * 3) % 5]);
    }
    store.telem[digi] = { n: ['Bat', 'Temp', 'RxPkt', 'Digi', 'Canal'], u: ['V', 'C', 'pkt', 'pkt', '%'], e: [0, .01, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0], d, s: [] };
    sd();
    page.open(teleView(digi));
  }
  $('#toast').hidden = true;
})();
"""

# La app, en un marco de móvil. Un iframe porque Chrome no baja de 500 px de ancho de ventana
MARCO = """<!DOCTYPE html><meta charset="utf-8"><style>html,body{{margin:0;background:transparent}}
.m{{position:absolute;left:12px;top:12px;width:{w}px;height:{h}px;padding:11px;border-radius:46px;background:#05060d;box-shadow:0 0 0 2px #3a3f5c,0 0 0 4px #14172a}}
iframe{{width:{w}px;height:{h}px;border:0;border-radius:36px;display:block;background:#0e1022}}</style>
<div class="m"><iframe src="/app/captura.html?vista={vista}&lang={lang}"></iframe></div>"""

PORTADA = """<!DOCTYPE html><meta charset="utf-8"><style>
html,body{{margin:0}}
body{{width:1280px;height:640px;overflow:hidden;position:relative;font-family:"Segoe UI",system-ui,sans-serif;color:#e8ecf2;
 background:radial-gradient(900px 520px at 78% 40%,#232a55 0,transparent 70%),radial-gradient(600px 420px at 8% 100%,#1f3a2c 0,transparent 70%),#0e1022}}
.t{{position:absolute;left:64px;top:62px;width:520px}} .t img{{width:470px;display:block}}
h1{{font-size:33px;line-height:1.22;margin:30px 0 0;font-weight:650;text-wrap:balance}}
.eq{{position:absolute;border:7px solid #05060d;border-radius:14px;box-shadow:0 0 0 1.5px #3a3f5c,0 18px 40px #0009;display:block}}
.mv{{position:absolute;filter:drop-shadow(0 22px 34px #000a)}}
</style>
<div class="t"><img src="/img/logo-aprs-oscuro.svg" alt=""><h1>{lema}</h1></div>
<img class="eq" style="left:64px;top:356px;width:300px" src="/_man/{color}/tdeck-inicio.png">
<img class="eq" style="left:396px;top:356px;width:196px" src="/_man/{oled}/inicio.png">
<img class="eq" style="left:396px;top:490px;width:196px" src="/_man/{color}/wt-inicio.png">
<img class="mv" style="left:950px;top:30px;width:290px" src="/img/readme/app-chat{suf}.png">
<img class="mv" style="left:668px;top:62px;width:290px" src="/img/readme/app-mapa{suf}.png">"""

LEMAS = {
    "portada": ("Tu posición, tus mensajes y tu SOS por radio, sin cobertura", "color", "oled"),
    "portada-en": ("Position, messages and SOS by radio, no phone signal", "color-en", "oled-en"),
}


def navegador():
    ruta = [a for a in sys.argv[1:] if a != "--manual"]
    if ruta:
        return ruta[0]
    pf = [os.environ.get(v, "") for v in ("ProgramFiles", "ProgramFiles(x86)")]
    cand = [os.path.join(p, r) for p in pf for r in (r"Google\Chrome\Application\chrome.exe", r"Microsoft\Edge\Application\msedge.exe")]
    cand += [shutil.which(n) or "" for n in ("google-chrome", "chromium", "chrome", "microsoft-edge")]
    for c in cand:
        if c and os.path.exists(c):
            return c
    sys.exit("no encuentro Chrome ni Edge: pásame su ruta")


class Web(http.server.SimpleHTTPRequestHandler):
    """docs/ tal cual, más las páginas de las capturas (que no se guardan en el repositorio)."""

    def do_GET(self):
        ruta, _, q = self.path.partition("?")
        if ruta == "/app/captura.html":
            s = io.open(os.path.join(RAIZ, "docs", "app", "index.html"), encoding="utf-8").read()
            fin = '<script src="main.js"></script>'
            assert s.count(fin) == 1
            # En un fichero aparte: la app no deja correr scripts escritos en la página
            return self.html(s.replace(fin, fin + '<script src="captura.js"></script>'))
        if ruta == "/app/captura.js":
            return self.html(DATOS, "text/javascript")
        if ruta == "/_marco.html":
            vista, _, lang = q.partition("-")
            return self.html(MARCO.format(w=ANCHO, h=ALTO, vista=vista, lang=lang or "es"))
        if ruta == "/_portada.html":
            lema, color, oled = LEMAS[q]
            return self.html(PORTADA.format(lema=lema, color=color, oled=oled, suf="-en" if q.endswith("-en") else ""))
        return super().do_GET()

    def translate_path(self, path):
        if path.startswith("/_man/"):
            return os.path.join(RAIZ, "manual", "img", *path[6:].split("/"))
        return super().translate_path(path)

    def html(self, s, tipo="text/html"):
        b = s.encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", tipo + "; charset=utf-8")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def log_message(self, *a):
        pass


def foto(exe, url, destino, w, h, escala):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        tmp = os.path.join(d, "f.png")
        subprocess.run([exe, "--headless=new", "--disable-gpu", "--no-first-run", "--hide-scrollbars", f"--user-data-dir={d}",
                        f"--force-device-scale-factor={escala}", "--default-background-color=00000000", f"--window-size={w},{h}",
                        "--virtual-time-budget=12000", f"--screenshot={tmp}", url],
                       check=True, timeout=90, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        im = Image.open(tmp)
        im.load()
    if im.mode == "RGBA":
        caja = im.getchannel("A").getbbox()
        if caja:
            im = im.crop(caja)
    if destino.endswith(".jpg"):
        im.convert("RGB").save(destino, quality=88, optimize=True, subsampling=0)
    else:  # 256 colores: en las capturas no se nota y pesan la tercera parte
        im.quantize(256, method=Image.Quantize.FASTOCTREE).save(destino, optimize=True)
    print(os.path.relpath(destino, RAIZ), im.size, os.path.getsize(destino) // 1024, "KB")


def main():
    exe = navegador()
    os.makedirs(SALIDA, exist_ok=True)
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Web, directory=os.path.join(RAIZ, "docs")))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{srv.server_port}"
    if "--manual" in sys.argv:
        fotos = [(v, s) for v in ("pin", "claves", "admin", "radio", "telemetria") for s in ("", "-en")]
        for _, s in fotos:
            os.makedirs(os.path.join(RAIZ, "manual", "img", "app" + s), exist_ok=True)
        with ThreadPoolExecutor(2) as ex:
            list(ex.map(lambda x: foto(exe, f"{base}/_marco.html?{x[0]}{x[1]}", os.path.join(RAIZ, "manual", "img", "app" + x[1], x[0] + ".png"), 640, ALTO + 50, 1.5), fotos))
        return srv.shutdown()
    vistas = [v + s for v in ("chat", "mapa", "oidos", "sos") for s in ("", "-en")]
    with ThreadPoolExecutor(2) as ex:
        list(ex.map(lambda v: foto(exe, f"{base}/_marco.html?{v}", os.path.join(SALIDA, f"app-{v}.png"), 640, ALTO + 50, 1.5), vistas))
        list(ex.map(lambda p: foto(exe, f"{base}/_portada.html?{p}", os.path.join(SALIDA, p + ".jpg"), 1280, 640, 1.5), LEMAS))
    # El configurador: la parte de arriba de la captura del manual
    for lang in ("", "-en"):
        im = Image.open(os.path.join(RAIZ, "manual", "img", "web" + lang, "web-config.png")).convert("RGB")
        im.crop((0, 0, im.width, 999)).save(os.path.join(SALIDA, f"web-config{lang}.jpg"), quality=88, optimize=True)
    srv.shutdown()


if __name__ == "__main__":
    main()
