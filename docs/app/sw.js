// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Service worker de la app: funciona sin internet (la app y los trozos de mapa ya vistos).
const APP = 'chirptenna-app-v20';
const TILES = 'chirptenna-tiles-v1';
const MAX_TILES = 3000;
const SHELL = [
  './', 'index.html', 'ayuda.html', 'help.html', 'app.css', '../i18n.js', 'idiomas.js', 'aprs.js', 'admin.js', 'main.js', 'manifest.webmanifest',
  '../img/icono-192.png', '../img/icono-512.png', '../img/favicon-32.png',
  'https://unpkg.com/leaflet@1.9.4/dist/leaflet.css', 'https://unpkg.com/leaflet@1.9.4/dist/leaflet.js',
];

self.addEventListener('install', (e) => {
  e.waitUntil(caches.open(APP).then((c) => c.addAll(SHELL)).then(() => self.skipWaiting()));
});

self.addEventListener('activate', (e) => {
  e.waitUntil(caches.keys().then((ks) => Promise.all(ks.filter((k) => k !== APP && k !== TILES).map((k) => caches.delete(k))))
    .then(() => self.clients.claim()));
});

async function trimTiles() {
  const c = await caches.open(TILES);
  const keys = await c.keys();
  for (let i = 0; i < keys.length - MAX_TILES; i++) await c.delete(keys[i]);
}

self.addEventListener('fetch', (e) => {
  const url = new URL(e.request.url);
  if (e.request.method !== 'GET') return;
  // Mapa: primero la caché; si no está, de internet y se guarda
  if (url.hostname.endsWith('tile.openstreetmap.org')) {
    e.respondWith(caches.open(TILES).then(async (c) => {
      const hit = await c.match(e.request);
      if (hit) return hit;
      const r = await fetch(e.request);
      if (r.ok || r.type === 'opaque') { c.put(e.request, r.clone()); trimTiles(); }
      return r;
    }));
    return;
  }
  // La app: de internet si se puede (para tener siempre la última) y, sin conexión, la guardada
  if (url.origin === location.origin || url.hostname === 'unpkg.com') {
    e.respondWith(fetch(e.request).then((r) => {
      if (r.ok) { const cp = r.clone(); caches.open(APP).then((c) => c.put(e.request, cp)); }
      return r;
    }).catch(() => caches.match(e.request, { ignoreSearch: true })));
  }
});

// Tocar una notificación abre (o trae al frente) la app
self.addEventListener('notificationclick', (e) => {
  e.notification.close();
  e.waitUntil(self.clients.matchAll({ type: 'window' }).then((cs) => {
    for (const c of cs) if (c.url.includes('/app/')) return c.focus();
    return self.clients.openWindow('./#chat');
  }));
});
