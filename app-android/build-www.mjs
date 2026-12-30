// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Prepara www/ para el APK a partir de la app web de docs/app: la misma app, con Leaflet y
// los iconos dentro (funciona sin conexión salvo los mapas) y el puente nativo (native.js).
import { build } from 'esbuild';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const src = join(here, '..', 'docs', 'app');
const img = join(here, '..', 'docs', 'img');
const out = join(here, 'www');

rmSync(out, { recursive: true, force: true });
mkdirSync(join(out, 'img'), { recursive: true });
for (const f of ['index.html', 'ayuda.html', 'help.html', 'app.css', 'idiomas.js', 'aprs.js', 'admin.js', 'main.js']) cpSync(join(src, f), join(out, f));
cpSync(join(src, '..', 'i18n.js'), join(out, 'i18n.js'));
for (const f of ['icono-192.png', 'icono-512.png', 'favicon-32.png']) cpSync(join(img, f), join(out, 'img', f));
cpSync(join(here, 'node_modules', 'leaflet', 'dist'), join(out, 'vendor', 'leaflet'), { recursive: true });

const edit = (f, fn) => writeFileSync(join(out, f), fn(readFileSync(join(out, f), 'utf8')));
const must = (s, re) => { if (!re.test(s)) throw new Error(`build-www: no encuentro ${re} (¿ha cambiado docs/app?)`); return s; };

edit('index.html', (s) => {
  s = must(s, /<link rel="stylesheet" href="https:\/\/unpkg\.com\/leaflet@[^"]+\/dist\/leaflet\.css"[^>]*>/)
    .replace(/<link rel="stylesheet" href="https:\/\/unpkg\.com\/leaflet@[^"]+\/dist\/leaflet\.css"[^>]*>/, '<link rel="stylesheet" href="vendor/leaflet/leaflet.css">');
  s = must(s, /<script src="https:\/\/unpkg\.com\/leaflet@[^"]+\/dist\/leaflet\.js"[^>]*><\/script>/)
    .replace(/<script src="https:\/\/unpkg\.com\/leaflet@[^"]+\/dist\/leaflet\.js"[^>]*><\/script>/, '<script src="vendor/leaflet/leaflet.js"></script>');
  s = must(s, /<link rel="manifest"[^>]*>\s*/).replace(/<link rel="manifest"[^>]*>\s*/, '');
  s = must(s, /<script src="main\.js"><\/script>/).replace('<script src="main.js"></script>', '<script src="native.js"></script>\n<script src="main.js"></script>');
  s = must(s, /<script src="\.\.\/i18n\.js"><\/script>/).replace('../i18n.js', 'i18n.js');
  return s.replaceAll('../img/', 'img/');
});
edit('main.js', (s) => s.replaceAll('../img/', 'img/'));
for (const f of ['ayuda.html', 'help.html']) edit(f, (s) => s.replaceAll('../img/', 'img/'));

await build({
  entryPoints: [join(here, 'native.js')], outfile: join(out, 'native.js'),
  bundle: true, format: 'iife', target: 'es2020', minify: true, legalComments: 'none',
});
console.log('www/ listo');
