// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// App de Chirptenna APRS (PWA para Android): chat, mapa con colas, oídos, raw y config.
// Habla con el equipo por Bluetooth (Nordic UART) con el mismo protocolo JSON que la web:
// ver src/comms.h. Con otros firmwares (CA2RXU, APRS LoRa+ de EA7JRS…) hace de app de TNC:
// KISS por Bluetooth LE (el servicio de aprs.fi) o TNC2 en texto por el Nordic UART.
'use strict';

const APP_VERSION = '0.6.0-beta.1';
const $ = (s, el = document) => el.querySelector(s);
const $$ = (s, el = document) => [...el.querySelectorAll(s)];
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
const now = () => Date.now();
// Idioma: T() y el catálogo, en ../i18n.js e idiomas.js. El castellano es el texto fuente y la clave.
const EN = I18N.lang === 'en';
// Fechas y horas al estilo del móvil si va en el mismo idioma que la app
const LOC = (navigator.language || '').toLowerCase().startsWith(I18N.lang) ? navigator.language : EN ? 'en-GB' : 'es';
const dec = (s) => (EN ? String(s) : String(s).replace('.', ','));
const viaTxt = (v) => (v ? T('vía {0}', v) : T('directo'));
// Errores que vienen de los plugins nativos (en castellano) o del sistema (se dejan como están)
function errTxt(e) {
  const s = e?.message || String(e), m = /^sin respuesta de (\S+) \(¿misma red WiFi, servidor TNC activado\?\)$/.exec(s);
  return m ? T('sin respuesta de {0} (¿misma red WiFi, servidor TNC activado?)', m[1]) : T(s);
}

const NUS = {
  service: '6e400001-b5a3-f393-e0a9-e50e24dcca9e',
  rx: '6e400002-b5a3-f393-e0a9-e50e24dcca9e',  // app -> equipo
  tx: '6e400003-b5a3-f393-e0a9-e50e24dcca9e',  // equipo -> app (notificaciones)
};
// TNC KISS por Bluetooth LE (el de aprs.fi): CA2RXU, APRS LoRa+, Chirptenna con KISS…
const KISS = {
  service: '00000001-ba2a-46c9-ae49-01b0961f68bb',
  rx: '00000002-ba2a-46c9-ae49-01b0961f68bb',
  tx: '00000003-ba2a-46c9-ae49-01b0961f68bb',
};
// Servicio de control de APRS LoRa+ (EA7JRS): solo para reconocerlo, la app no lo usa
const LORAPLUS = '4c6f5261-2b00-4ea7-a000-000000000001';
const NO_COMPAT = T('Característica no compatible con este firmware');
const TOCALL = 'APZCHT';
const MAX_CONV = 500, MAX_MSGS = 4000;  // mensajes guardados: de cada conversación y en total
const MAX_RAW = 500, MAX_TRACK = 400, TRACK_KEEP_MS = 48 * 3600e3;
// El firmware espera 45, 90 y 180 s entre envíos y 6 min tras el último: sin acuse en 12 min, no llegó
const ACK_TIMEOUT_MS = 12 * 60e3;
// Canal general: boletines APRS (BLN0). No llevan acuse y los ve todo el que esté al alcance.
const GENERAL = '#GENERAL', BLN = 'BLN0';
// El mismo SOS vuelve a avisar si ya lo diste por visto hace más de 10 min (como el firmware)
const SOS_REALERT_MS = 10 * 60e3, SOS_BAR_MS = 30 * 60e3;
const QUICK_DEFAULT = ['QRV', T('Recibido'), '73', T('Llego en 10 min'), T('Me copias?')];

// ------------------------------------------------------------------ datos guardados
const KEYS = ['msgs', 'stations', 'raw', 'read', 'prefs', 'sos', 'telem'];
const store = {
  msgs: [],        // { k, peer, from?, dir:'in'|'out', text, t, id, state, via, tries, sentT }
  stations: dict(), // call -> { call, lat, lon, table, sym, comment, last, first, rssi, snr, n, via, hops, wide, viaT, course, speed, alt, wx, track:[[lat,lon,t]] }
  raw: [],         // { t, kind, text, meta, sos }
  read: dict(),    // peer -> último mensaje leído (t)
  telem: dict(),   // telemetría, ver admin.js
  sos: dict(),     // call -> { call, t, first, n, lat, lon, rssi, snr, via, comment, ackT }
  prefs: { notify: false, auto: true, trails: true, age: 86400, moving: false, siren: true, sort: 'last' },
  load() {
    for (const k of KEYS) {
      try {
        const v = JSON.parse(localStorage.getItem('ca.' + k));
        if (!v || typeof v !== 'object') continue;
        if (k === 'prefs') this.prefs = { ...this.prefs, ...v };
        else if (Array.isArray(this[k])) { if (Array.isArray(v)) this[k] = v.filter((x) => x && typeof x === 'object'); }
        else this[k] = dict(v);
      } catch {}
    }
    this.clean();
  },
  // Un dato guardado que no vale se tira: no puede impedir que la app arranque
  clean() {
    const n = (x) => typeof x === 'number' && isFinite(x);
    const place = (o) => { if (!(n(o.lat) && n(o.lon) && Math.abs(o.lat) <= 90 && Math.abs(o.lon) <= 180)) delete o.lat, delete o.lon; };
    for (const [c, s] of Object.entries(this.stations)) {
      if (!s || s.call !== c || !n(s.last)) { delete this.stations[c]; continue; }
      s.track = Array.isArray(s.track) ? s.track.filter((p) => Array.isArray(p) && p.every(n) && Math.abs(p[0]) <= 90 && Math.abs(p[1]) <= 180) : [];
      place(s);
    }
    for (const [c, x] of Object.entries(this.sos)) { if (!x || x.call !== c || !n(x.t)) delete this.sos[c]; else place(x); }
    for (const [c, x] of Object.entries(this.telem)) if (!Array.isArray(x?.d) || !Array.isArray(x?.s)) delete this.telem[c];
    this.msgs = this.msgs.filter((m) => typeof m.peer === 'string' && typeof m.text === 'string' && n(m.t));
    this.raw = this.raw.filter((r) => typeof r.text === 'string' && ['rx', 'tx', 'log'].includes(r.kind));
    const p = this.prefs;
    for (const k of ['keys', 'wifiKeys', 'nodeRadio']) p[k] = dict(p[k]);
    for (const [c, k] of Object.entries(p.keys)) if (typeof k?.pub !== 'string') delete p.keys[c];
    // Hasta la 0.5 había una sola clave de WiFi, que se mandaba a cualquier dirección
    if (p.wifiKey && p.wifiHost) wifiKeys.set(p.wifiHost, p.wifiKey);
    delete p.wifiKey;
  },
  // Mensajes de sobra: fuera los más viejos de esa conversación y, si aún son muchos, de todas
  trim(peer) {
    let over = this.msgs.reduce((a, m) => a + (m.peer === peer), 0) - MAX_CONV;
    if (over > 0) this.msgs = this.msgs.filter((m) => m.peer !== peer || over-- <= 0);
    if (this.msgs.length > MAX_MSGS) this.msgs.splice(0, this.msgs.length - MAX_MSGS);
  },
  _t: null,
  save() {
    clearTimeout(this._t);
    this._t = setTimeout(() => this.flush(), 800);
  },
  flush() {
    clearTimeout(this._t);
    for (const k of KEYS) {
      if (k === 'telem' && !this.telemDirty) continue;  // es lo que más ocupa y cambia poco
      try { localStorage.setItem('ca.' + k, JSON.stringify(this[k])); } catch (e) {
        console.warn('guardar', k, e);
        if (!this.full) { this.full = true; toast(T('No queda sitio para guardar los datos de la app: lo nuevo se perderá al cerrarla. Exporta lo que quieras y pulsa «Borrar datos» en Config → App.'), true); }
      }
    }
    this.telemDirty = false;
  },
};

// La clave de la WiFi de cada equipo, por su dirección: la de uno no se manda nunca a otro
const wifiKeys = {
  id: (h) => String(h || '').trim().toLowerCase().replace(/^\w+:\/\//, '').replace(/\/.*$/, '').replace(/:81$/, ''),
  get(h) { return store.prefs.wifiKeys[this.id(h)] || ''; },
  set(h, k) {
    h = this.id(h);
    if (!h || (store.prefs.wifiKeys[h] || '') === k) return;
    if (k) store.prefs.wifiKeys[h] = k; else delete store.prefs.wifiKeys[h];
    store.save();
    if (h === this.id(store.prefs.wifiHost)) $('#wifiKey').value = k;
  },
};

// ------------------------------------------------------------------ iconos (símbolos APRS)
const ICON = {
  car: '<path d="M5 17h14l-1.5-6h-11zM7 11l2-4h6l2 4"/><circle cx="8" cy="17" r="2"/><circle cx="16" cy="17" r="2"/>',
  bike: '<circle cx="6" cy="17" r="3"/><circle cx="18" cy="17" r="3"/><path d="M6 17l4-8h5l3 8M10 9l-1-3"/>',
  moto: '<circle cx="5" cy="17" r="3"/><circle cx="19" cy="17" r="3"/><path d="M5 17l5-6h5l4 6M14 7h3l1 4"/>',
  walk: '<circle cx="12" cy="5" r="2"/><path d="M12 8v6l-3 6M12 14l3 6M8 11h8"/>',
  truck: '<path d="M3 6h11v10H3zM14 10h4l3 3v3h-7"/><circle cx="7" cy="17" r="2"/><circle cx="17" cy="17" r="2"/>',
  house: '<path d="M4 11l8-7 8 7v9H4zM10 20v-6h4v6"/>',
  digi: '<path d="M12 21V11M9 7a4 4 0 0 1 6 0M6 4a8 8 0 0 1 12 0"/>',
  igate: '<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18"/>',
  wx: '<path d="M7 18h10a4 4 0 0 0 0-8 6 6 0 0 0-11.6 1.5A3.3 3.3 0 0 0 7 18z"/>',
  boat: '<path d="M3 15l2 5h14l2-5zM12 3v12M12 4l6 9h-6"/>',
  plane: '<path d="M12 3v18M4 13l8-4 8 4M8 21l4-2 4 2"/>',
  balloon: '<circle cx="12" cy="9" r="6"/><path d="M10 15l1 3h2l1-3M11 18h2v3h-2z"/>',
  phone: '<rect x="7" y="3" width="10" height="18" rx="2"/><path d="M11 18h2"/>',
  sos: '<path d="M12 3l10 18H2z"/><path d="M12 10v5M12 18v.5"/>',
  group: '<circle cx="9" cy="8" r="3"/><circle cx="17" cy="9" r="2.5"/><path d="M3 20a6 6 0 0 1 12 0M14 20a5 5 0 0 1 8-4"/>',
  dot: '<circle cx="12" cy="12" r="4"/>',
};
const SYM_ICON = {
  '[': 'walk', 'e': 'walk', '>': 'car', 'j': 'car', 'a': 'car', '!': 'car', 'k': 'truck', 'R': 'truck', 'v': 'truck',
  'u': 'truck', 'U': 'truck', 'f': 'truck', '=': 'truck', 'b': 'bike', '<': 'moto', 's': 'boat', 'Y': 'boat', 'C': 'boat',
  "'": 'plane', '^': 'plane', 'X': 'plane', 'O': 'balloon', '-': 'house', 'h': 'house', 'K': 'house', '_': 'wx', 'W': 'wx',
  '#': 'digi', 'r': 'digi', 'y': 'digi', '`': 'digi', '&': 'igate', '$': 'phone',
};
const svg = (name, extra = '') => `<svg viewBox="0 0 24 24" aria-hidden="true"${extra}>${ICON[name] || ICON.dot}</svg>`;
function iconOf(s) {
  if (!s) return null;
  if (s.emergency && now() - s.emergency < SOS_BAR_MS) return 'sos';
  if (s.table === '\\' && s.sym === '!') return 'sos';
  return s.sym ? SYM_ICON[s.sym] || 'dot' : null;
}
function hue(s) { let h = 0; for (const c of s) h = (h * 31 + c.charCodeAt(0)) % 360; return h; }
function color(call) { return `hsl(${hue(call.split('-')[0])} 50% 40%)`; }
function avatar(call, cls = '') {
  if (call === GENERAL) return `<div class="avatar ${cls}">${svg('group')}</div>`;
  const s = store.stations[call];
  const ic = iconOf(s);
  const bg = ic === 'sos' ? 'var(--sos)' : color(call);
  return `<div class="avatar ${cls}" style="background:${bg}">${ic ? svg(ic) : esc(call.replace(/^(EA|EB|EC|ED|EE|EF|EG|EH|AM|AN|AO)\d?/, '').slice(0, 2) || call.slice(0, 2))}</div>`;
}

// ------------------------------------------------------------------ transporte
// La misma app corre en Chrome (Web Bluetooth) y dentro del APK de Capacitor (BLE nativo,
// con servicio en primer plano para seguir escuchando con la pantalla apagada). Cada
// transporte da lo mismo: elegir equipo, abrir, escribir bytes, cerrar.
const NATIVE = !!window.Capacitor?.isNativePlatform?.() && !!window.ChirpNative;

// Qué habla el equipo, por sus servicios: Chirptenna (JSON por el Nordic UART), TNC KISS
// (servicio de aprs.fi) o TNC2 en texto por el Nordic UART con las características al revés
// (CA2RXU y APRS LoRa+ sin KISS). Se mira qué característica notifica y en cuál se escribe.
function pickProto(list) {
  const f = (u) => list.find((s) => s.uuid === u);
  const ends = (s) => {
    const n = s?.chars.find((c) => c.notify), w = s?.chars.find((c) => (c.write || c.wnr) && !c.notify);
    return n && w ? { svc: s.uuid, n, w } : null;
  };
  const nus = ends(f(NUS.service)), kiss = ends(f(KISS.service));
  let r = null;
  if (nus && nus.n.uuid === NUS.tx) r = { proto: 'chirp', ...nus };
  else if (kiss) r = { proto: 'kiss', ...kiss };
  else if (nus) r = { proto: 'tnc2', ...nus };
  if (r) r.fw = r.proto === 'chirp' ? 'Chirptenna' : f(LORAPLUS) ? 'APRS LoRa+' : '';
  return r;
}
// El equipo (desde la 0.3.0) no deja leer ni escribir nada sin emparejar. e.pair: ha fallado eso
function pairErr() { const e = new Error(T('no ha aceptado este móvil')); e.pair = true; return e; }
const NO_SVC = T('el equipo no ofrece Chirptenna, TNC KISS ni TNC2 por Bluetooth LE (¿Bluetooth clásico?)');

const webBle = {
  dev: null, w: null, n: null, h: null,
  available: () => 'bluetooth' in navigator,
  async pick() {
    return navigator.bluetooth.requestDevice({
      filters: [{ namePrefix: 'Chirptenna' }, { services: [NUS.service] }, { services: [KISS.service] }],
      optionalServices: [NUS.service, KISS.service, LORAPLUS],
    });
  },
  async open(d, onData, onDrop) {
    if (this.dev !== d) { this.dev = d; d.addEventListener('gattserverdisconnected', () => onDrop()); }
    const gatt = await d.gatt.connect();
    const list = [];
    for (const s of await gatt.getPrimaryServices()) {
      const cs = await s.getCharacteristics().catch(() => []);
      list.push({ uuid: s.uuid, chars: cs.map((c) => ({ uuid: c.uuid, c, notify: c.properties.notify, write: c.properties.write, wnr: c.properties.writeWithoutResponse })) });
    }
    const r = pickProto(list);
    if (!r) { gatt.disconnect(); throw new Error(NO_SVC); }
    this.w = r.w;
    if (this.n && this.h) this.n.removeEventListener('characteristicvaluechanged', this.h);
    this.n = r.n.c;
    this.h = (e) => onData(e.target.value);
    this.n.addEventListener('characteristicvaluechanged', this.h);
    // Aquí sale la ventana del PIN la primera vez. Hay navegadores que dan el primer intento por fallido
    for (let i = 0; ; i++) {
      try { await this.n.startNotifications(); break; } catch (e) {
        if (r.proto !== 'chirp') throw e;
        if (i || !gatt.connected) throw pairErr();
        await new Promise((ok) => setTimeout(ok, 2500));
      }
    }
    // Web Bluetooth no dice la MTU: trozos de 20 bytes, la mínima
    return { chunk: 20, proto: r.proto, fw: r.fw, name: d.name || '' };
  },
  // whole: un paquete TNC2 entero en una escritura (larga si hace falta)
  write(chunk, whole) { return whole || !this.w.wnr ? this.w.c.writeValueWithResponse(chunk) : this.w.c.writeValueWithoutResponse(chunk); },
  connected() { return !!this.dev?.gatt?.connected && !!this.w; },
  close() { this.dev?.gatt?.disconnect(); },
};

const nativeBle = {
  id: null, up: false, inited: false,
  available: () => true,
  async init() {
    if (this.inited) return;
    await ChirpNative.BleClient.initialize({ androidNeverForLocation: true });
    await ChirpNative.BleClient.setDisplayStrings({
      scanning: T('Buscando equipos…'), cancel: T('Cancelar'), availableDevices: T('Equipos Chirptenna'), noDeviceFound: T('No aparece ningún equipo'),
    }).catch(() => {});
    this.inited = true;
  },
  async pick() {
    await this.init();
    if (!(await ChirpNative.BleClient.isEnabled())) await ChirpNative.BleClient.requestEnable().catch(() => {});
    // Cualquier equipo que anuncie el Nordic UART o el TNC KISS (Chirptenna anuncia uno de los dos)
    const d = await ChirpNative.BleClient.requestDevice({ services: [NUS.service, KISS.service], optionalServices: [LORAPLUS] });
    return { id: d.deviceId, name: d.name };
  },
  async open(d, onData, onDrop) {
    await this.init();
    const B = ChirpNative.BleClient;
    this.id = d.id;
    let cut;
    const dropped = new Promise((_, ko) => (cut = ko));
    dropped.catch(() => {});
    await B.connect(d.id, () => { this.up = false; cut(new Error(T('se ha cortado la conexión'))); onDrop(); }, { timeout: 15000 });
    this.up = true;
    const pick = async () => pickProto((await B.getServices(d.id)).map((s) => ({
      uuid: s.uuid.toLowerCase(),
      chars: s.characteristics.map((c) => ({ uuid: c.uuid.toLowerCase(), notify: !!(c.properties.notify || c.properties.indicate), write: !!c.properties.write, wnr: !!c.properties.writeWithoutResponse })),
    })));
    let r = await pick();
    // Android se guarda los servicios del equipo: tras actualizar el firmware pueden ser otros
    if (!r) { await B.discoverServices(d.id).catch(() => {}); r = await pick(); }
    if (!r) { this.close(); throw new Error(NO_SVC); }
    this.svc = r.svc; this.w = r.w;
    await this.listen(d.id, r, onData, dropped);
    const mtu = await B.getMtu(d.id).catch(() => 23);
    return { chunk: Math.max(20, Math.min(180, mtu - 3)), proto: r.proto, fw: r.fw, name: d.name || '' };
  },
  // Activar los avisos es lo primero que exige estar emparejado: Android saca la ventana del PIN y
  // lo repite solo. Si no, se le pide el emparejamiento y se prueba otra vez
  async listen(id, r, onData, dropped) {
    const B = ChirpNative.BleClient;
    const known = r.proto === 'chirp' && await B.isBonded(id).catch(() => false);
    // El plazo largo es para escribir el PIN. Si se corta, el plugin no atiende otra cosa hasta que vence
    const wait = known || r.proto !== 'chirp' ? 15000 : 60000;
    const go = () => Promise.race([B.startNotifications(id, r.svc, r.n.uuid, (v) => onData(v), { timeout: wait }), dropped]);
    if (r.proto !== 'chirp') return go();
    try { return await go(); } catch (e) {
      try {
        if (!this.up) throw e;
        if (!(await B.isBonded(id).catch(() => false))) await Promise.race([B.createBond(id, { timeout: 60000 }), dropped]);
        else await Promise.race([B.discoverServices(id), dropped]);  // no era el PIN: servicios de otro firmware
        return await go();
      } catch {
        this.close();
        const x = pairErr();
        x.known = known;  // ya estaba emparejado: puede ser solo mala cobertura
        throw x;
      }
    }
  },
  write(chunk, whole) {
    const v = new DataView(chunk.buffer, chunk.byteOffset, chunk.byteLength), B = ChirpNative.BleClient;
    return whole || !this.w.wnr ? B.write(this.id, this.svc, this.w.uuid, v) : B.writeWithoutResponse(this.id, this.svc, this.w.uuid, v);
  },
  connected() { return this.up; },
  close() { this.up = false; if (this.id) ChirpNative.BleClient.disconnect(this.id).catch(() => {}); },
};

// WiFi (solo ESP32): el mismo protocolo JSON por WebSocket, ws://<ip>:81/. Un navegador no
// deja abrirlo desde una web https (contenido mixto), así que en la práctica es para el APK.
// Android 17 bloquea la red local sin el permiso ACCESS_LOCAL_NETWORK (las conexiones no
// responden): se pide antes de abrir la WiFi, también para el WebSocket de Chirptenna.
async function localNet() {
  if (!NATIVE || !window.ChirpNative?.TcpSocket) return;
  const r = await ChirpNative.TcpSocket.localNetwork().catch(() => ({ granted: true }));
  if (!r.granted) throw new Error(T('Android no deja a la app usar la red local: permite «Dispositivos cercanos» en Ajustes → Apps → Chirptenna APRS → Permisos'));
}

const wifiWs = {
  ws: null,
  available: () => NATIVE || location.protocol === 'http:',
  async pick() {
    const host = (store.prefs.wifiHost || '').trim();
    if (!host) throw new Error(T('pon la IP del equipo en Config → Conexión'));
    return { host, key: wifiKeys.get(host) };
  },
  async open(d, onData, onDrop) {
    await localNet();
    return new Promise((resolve, reject) => {
      const h = d.host.replace(/^wss?:\/\//, '').replace(/\/.*$/, '');
      const url = `ws://${/:\d+$/.test(h) ? h : h + ':81'}/${d.key ? '?key=' + encodeURIComponent(d.key) : ''}`;
      let ws, opened = false;
      try { ws = new WebSocket(url); } catch (e) { return reject(e); }
      ws.binaryType = 'arraybuffer';
      const tm = setTimeout(() => { if (!opened) ws.close(); }, 8000);
      ws.onopen = () => { opened = true; clearTimeout(tm); this.ws = ws; resolve({ chunk: 4096, proto: 'chirp', fw: 'Chirptenna', name: h }); };
      ws.onmessage = (e) => onData(typeof e.data === 'string' ? new TextEncoder().encode(e.data) : new Uint8Array(e.data));
      ws.onclose = () => {
        clearTimeout(tm);
        if (this.ws === ws) this.ws = null;
        if (opened) onDrop();
        else reject(new Error(T('sin respuesta de {0} (¿misma red WiFi, API HTTP activada, clave?)', h)));
      };
      ws.onerror = () => {};
    });
  },
  write(chunk) { this.ws.send(chunk); },
  connected() { return this.ws?.readyState === 1; },
  close() { const w = this.ws; this.ws = null; w?.close(); },
};

// TNC por TCP (solo en el APK, con el plugin nativo): iGates de CA2RXU y APRS LoRa+, el
// tracker APRS LoRa+ o el puerto 8001 de Chirptenna en ESP32. KISS o TNC2, según se elija.
const b64 = {
  dec: (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0)),
  enc: (u8) => { let s = ''; for (const x of u8) s += String.fromCharCode(x); return btoa(s); },
};
const tcpSock = {
  up: false, lst: [],
  available: () => NATIVE && !!window.ChirpNative?.TcpSocket,
  async pick() {
    const host = (store.prefs.wifiHost || '').trim().replace(/^\w+:\/\//, '').replace(/\/.*$/, '');
    if (!host) throw new Error(T('pon la IP del equipo en Config → Conexión'));
    const m = /^(.*):(\d+)$/.exec(host);
    return { host: m ? m[1] : host, port: m ? +m[2] : +store.prefs.tcpPort || 8001, proto: store.prefs.tcpProto === 'tnc2' ? 'tnc2' : 'kiss' };
  },
  async open(d, onData, onDrop) {
    const S = ChirpNative.TcpSocket;
    await localNet();
    for (const l of this.lst) l.remove?.();
    this.lst = [
      await S.addListener('data', (e) => onData(b64.dec(e.data))),
      await S.addListener('close', () => { if (this.up) { this.up = false; onDrop(); } }),
    ];
    await S.connect({ host: d.host, port: d.port, timeout: 8000 });
    this.up = true;
    raw.add('log', T('Conectada al TNC {0} ({1}). Llegará lo que oiga el equipo por radio; un iGate no manda nada hasta que oye un paquete. Para que lleguen también los mensajes de internet, activa en el iGate «Enable APRS Bridge» (CA2RXU) o «Puente TNC ↔ APRS-IS» (APRS LoRa+).', `${d.host}:${d.port}`, d.proto === 'kiss' ? 'KISS' : 'TNC2'));
    raw.add('log', T('Para que un iGate transmita tus mensajes y balizas, activa en su web la transmisión LoRa y, si usas su mismo indicativo, «Accept own frames» («Aceptar mis propios paquetes»). Las dos vienen apagadas y el iGate no avisa de lo que descarta.'));
    return { chunk: 4096, proto: d.proto, fw: '', name: `${d.host}:${d.port}` };
  },
  write(chunk) { return ChirpNative.TcpSocket.write({ data: b64.enc(chunk) }); },
  connected() { return this.up; },
  close() { this.up = false; ChirpNative.TcpSocket.close().catch(() => {}); },
};

const link = {
  t: NATIVE ? nativeBle : webBle, dev: null, chunk: 20, enc: new TextEncoder(), wanted: false, writing: Promise.resolve(),
  opening: false, pairFails: 0, got: 0, dropT: 0,
  proto: null, fw: '', name: '',  // proto: chirp (JSON), kiss o tnc2 (otros firmwares)

  // Bluetooth o WiFi, según Config → Conexión
  useVia() {
    this.t = store.prefs.via !== 'wifi' ? (NATIVE ? nativeBle : webBle) : store.prefs.wifiKind === 'tcp' ? tcpSock : wifiWs;
  },

  async connect() {
    this.useVia();
    if (!this.t.available()) {
      if (this.t === webBle && (/iPhone|iPad|iPod/.test(navigator.userAgent) || (/Macintosh/.test(navigator.userAgent) && navigator.maxTouchPoints > 1)))
        return toast(T('En iPhone y iPad ni Safari ni Chrome pueden usar el Bluetooth desde una web.') + ' ' + T('Abre esta app con Bluefy, un navegador gratuito de la App Store.'), true);
      return toast(this.t === tcpSock
        ? T('El TNC por TCP solo funciona en la app para Android.')
        : this.t === wifiWs
        ? T('Por WiFi solo funciona en la app para Android: el navegador no deja abrir ws:// desde una web https.')
        : T('Este navegador no tiene Web Bluetooth. Usa Chrome en Android (o en el ordenador), o la app para Android.'), true);
    }
    sos.unlockAudio();  // el sonido del SOS necesita un toque previo del usuario
    try {
      this.dev = await this.t.pick();
    } catch (e) {
      if (e.name === 'NotFoundError' && this.t === webBle) toast(T('¿No aparece el equipo? Desconéctalo de la web o de otro móvil (solo admite una conexión), enciende el Bluetooth y la ubicación, y revisa los permisos de Chrome'), true);  // lista vacía o cerrada
      else if (e.name !== 'NotFoundError' && !/cancel/i.test(e.message || '')) toast(T('No se pudo conectar: {0}', errTxt(e)), true);
      return;
    }
    dev.hello = dev.config = dev.status = null;  // puede ser otro equipo
    if (NATIVE && this.t === nativeBle) { store.prefs.lastDev = this.dev; store.save(); }
    this.wanted = true;
    this.everUp = false;  // si la primera conexión falla se avisa en vez de reintentar
    await this.open();
  },

  // En el APK (o por WiFi) se vuelve a conectar sola al último equipo al abrirla
  resume() {
    if (!store.prefs.auto) return;
    this.useVia();
    if (this.t === wifiWs || this.t === tcpSock) {
      if (!this.t.available() || !store.prefs.wifiHost) return;
      this.t.pick().then((d) => { this.dev = d; this.wanted = true; this.everUp = true; this.open(); }).catch(() => {});
      return;
    } else if (NATIVE && store.prefs.lastDev?.id) this.dev = store.prefs.lastDev;
    else return;
    this.wanted = true;
    this.everUp = true;  // al abrir la app el equipo puede estar apagado: reintenta sin avisar
    this.open();
  },

  async open() {
    ui.conn('busy', T('Conectando…'));
    this.opening = true;  // si se corta a medias, lo cuenta el catch de abajo
    const dec = new TextDecoder();
    let buf = '';
    try {
      const r = await this.t.open(this.dev, (v) => {
        this.got++;
        const u8 = v instanceof Uint8Array ? v : new Uint8Array(v.buffer, v.byteOffset, v.byteLength);
        if (this.proto === 'kiss') return kiss.feed(u8);
        buf += dec.decode(u8, { stream: true });
        let i;
        while ((i = buf.indexOf('\n')) >= 0) {
          const line = buf.slice(0, i);
          buf = buf.slice(i + 1);
          if (this.proto === 'chirp') dev.onLine(line); else tnc.onLine(line);
        }
        if (buf.length > 8192) buf = '';
      }, () => this.onDrop());
      // Cortado justo al final: onDrop() no hace caso mientras se abre, y se quedaría «conectada» sin estarlo
      if (!this.t.connected()) throw new Error(T('se ha cortado la conexión'));
      Object.assign(this, { chunk: r.chunk, proto: r.proto, fw: r.fw || '', name: r.name || '' });
      kiss.reset();
      if (r.proto !== 'chirp' && !tnc.call()) {
        raw.add('log', T('Falta tu indicativo (Config → Conexión → «Tu indicativo»): sin él la app no sabe qué mensajes son para ti y no los enseña en el chat.'));
        toast(T('Pon tu indicativo en Config → Conexión para ver tus mensajes'), true);
      }
      if (this.proto !== 'chirp') { dev.hello = dev.config = dev.status = null; }
      this.opening = false;
      this.pairFails = 0;
      ui.conn('on');
      this.everUp = true;
      if (this.dropT) raw.add('log', T('Conexión recuperada a los {0} s', Math.round((now() - this.dropT) / 1000)));
      auto.sync(true);
      await dev.onConnected();
    } catch (e) {
      this.opening = false;
      this.t.close();  // si queda abierta a medias, retry() la da por buena y no vuelve a conectar nunca
      ui.conn('off');
      if (e.pair && this.wanted && (!e.known || !this.everUp || ++this.pairFails >= 4)) {
        this.wanted = false;
        this.pairFails = 0;
        page.open(pairView(this.dev?.name));
      } else if (this.wanted && store.prefs.auto && this.everUp) this.retry();
      else { this.wanted = false; toast(T('No se pudo conectar: {0}', errTxt(e)), true); }
    }
  },

  retryT: null,
  retry() {
    clearTimeout(this.retryT);
    ui.conn('busy', T('Reconectando…'));
    this.retryT = setTimeout(() => { if (this.wanted && !this.connected()) this.open(); }, 4000);
  },

  onDrop() {
    if (this.opening) return;
    if (this.wanted && !this.dropT) { this.dropT = now(); raw.add('log', T('Se ha cortado la conexión con tu equipo')); }
    dev.onDisconnected();
    if (this.wanted && store.prefs.auto) this.retry();
    else { ui.conn('off'); auto.sync(false); }
  },

  connected() { return this.t.connected(); },

  disconnect() {
    this.wanted = false;
    this.dropT = 0;
    clearTimeout(this.retryT);
    this.t.close();
    cfg.beaconDone(false);
    sec.off();
    adm.reset();
    ui.conn('off');
    auto.sync(false);
  },

  // Bytes en trozos que quepan en la MTU (o enteros: whole); en cola para no mezclarlos
  write(data, whole) {
    if (!this.connected()) return Promise.resolve(false);
    this.writing = this.writing.then(async () => {
      try {
        if (whole) await this.t.write(data, true);
        else for (let i = 0; i < data.length; i += this.chunk) await this.t.write(data.slice(i, i + this.chunk));
        return true;
      } catch (e) { console.warn('BLE', e); return false; }
    });
    return this.writing;
  },

  // Una orden JSON (solo Chirptenna)
  send(obj) {
    if (this.proto !== 'chirp') return Promise.resolve(false);
    return this.write(this.enc.encode(JSON.stringify(obj) + '\n'));
  },

  chirp() { return this.proto === 'chirp'; },
  // Nombre para la interfaz: «APRS LoRa+ · TNC KISS», «TNC2 (LoRa Tracker)»…
  label() {
    const p = this.proto === 'kiss' ? 'TNC KISS' : 'TNC2';
    return this.fw ? `${this.fw} · ${p}` : `${p}${this.name ? ` (${this.name})` : ''}`;
  },
};

// ------------------------------------------------------------------ solo en el APK
// Servicio en primer plano (la conexión sigue viva con la pantalla apagada), avisos del
// sistema por canales (el de SOS suena aunque el móvil esté en silencio de notificaciones
// normales si el usuario lo permite) y botón atrás de Android.
const native = {
  fgOn: false, fgType: 0, notifId: 100,
  async init() {
    if (!NATIVE) return;
    const { LocalNotifications: N, App } = ChirpNative;
    // En el APK los avisos vienen activados (el permiso se pide al conectar el equipo)
    if (!store.prefs.nativeInit) { store.prefs.nativeInit = true; store.prefs.notify = true; store.save(); $('#optNotify').checked = true; }
    await N.createChannel({ id: 'sos', name: T('SOS recibidos'), description: T('Emergencias de otras estaciones'), importance: 5, visibility: 1, vibration: true, lights: true, lightColor: '#FF0000' }).catch(() => {});
    await N.createChannel({ id: 'msgs', name: T('Mensajes'), description: T('Mensajes APRS para ti'), importance: 4, visibility: 0, vibration: true }).catch(() => {});
    N.addListener('localNotificationActionPerformed', (a) => {
      const x = a.notification?.extra || {};
      if (x.sos) sos.show(x.sos);
      else if (x.peer) { ui.show('chat'); chat.openConv(x.peer); }
    });
    App.addListener('backButton', () => {
      if (!$('#sos').hidden) return sos.ack();
      if (page.cur) return page.back();
      if (!$('#sheet').hidden) return map.closeSheet();
      if (ui.tab === 'chat' && chat.open) { chat.open = null; return chat.render(); }
      if (ui.tab !== 'chat') return ui.show('chat');
      App.minimizeApp();  // no se cierra: sigue escuchando en segundo plano
    });
    App.addListener('appStateChange', ({ isActive }) => { if (isActive && chat.open && ui.tab === 'chat') chat.render(); });
  },
  async permission() {
    if (!NATIVE) return false;
    const r = await ChirpNative.LocalNotifications.requestPermissions().catch(() => ({}));
    return r.display === 'granted';
  },
  // loc: la baliza automática necesita la ubicación con la pantalla apagada. El tipo del servicio
  // solo se puede cambiar con la app a la vista (al volver se llama otra vez)
  async keepAlive(on, loc) {
    if (!NATIVE) return;
    const hidden = document.visibilityState !== 'visible';
    const type = !on ? 0 : loc && !hidden ? 24 : 16;  // connectedDevice (16) + location (8)
    if (on === this.fgOn && (type === this.fgType || hidden)) return;
    const F = ChirpNative.ForegroundService;
    try {
      if (on) {
        await F.requestPermissions().catch(() => {});
        await F.createNotificationChannel({ id: 'link', name: T('Conexión con el equipo'), description: T('Aviso fijo mientras la app escucha en segundo plano'), importance: 2 }).catch(() => {});
        await F.startForegroundService({
          id: 1, title: 'Chirptenna APRS', body: type & 8 ? T('Conectada al equipo: escuchando y mandando tu baliza') : T('Conectada al equipo: escuchando mensajes y SOS'),
          smallIcon: 'ic_stat_chirp', notificationChannelId: 'link', silent: true, serviceType: type,
          buttons: [{ id: 1, title: T('Desconectar') }],
        });
        F.removeAllListeners?.();
        F.addListener('buttonClicked', () => link.disconnect());
      } else await F.stopForegroundService();
      this.fgOn = on;  // solo si ha ido bien: si no, se vuelve a intentar
      this.fgType = type;
    } catch (e) { console.warn('servicio', e); }
  },
  notify(title, body, tag, urgent, extra) {
    ChirpNative.LocalNotifications.schedule({ notifications: [{
      id: ++this.notifId % 100000, title, body, channelId: urgent ? 'sos' : 'msgs', smallIcon: 'ic_stat_chirp',
      autoCancel: !urgent, ongoing: false, extra: extra || {}, group: tag,
    }] }).catch((e) => console.warn('aviso', e));
  },
};

// ------------------------------------------------------------------ el equipo
const dev = {
  hello: null, config: null, status: null, pollT: null, fresh: null, silent: 0, seen: 0,

  myCall() {
    if (link.proto && !link.chirp()) return tnc.call();
    if (this.status?.call) return this.status.call.toUpperCase();
    const c = this.config;
    if (!c?.callsign) return '';
    return (c.ssid ? `${c.callsign}-${c.ssid}` : c.callsign).toUpperCase();
  },

  myPos() {
    if (link.proto && !link.chirp() && tnc.gps && now() - tnc.gps.t < 120e3) return tnc.gps;
    const g = this.status?.gps;
    if (g?.fix) return { lat: g.lat, lon: g.lon };
    const c = this.config;
    if (c?.mode === 'digi' && c.digi?.lat) return { lat: c.digi.lat, lon: c.digi.lon };
    return phonePos;
  },

  async onConnected() {
    clearInterval(this.pollT);
    if (!link.chirp()) {
      ui.devLine();
      if (!tnc.call()) toast(T('Conectado como TNC. Pon tu indicativo en Config → Conexión para enviar mensajes.'));
      return;
    }
    this.fresh = {};
    this.silent = 0;
    this.seen = link.got;
    await link.send({ cmd: 'hello' });
    await link.send({ cmd: 'get' });
    await link.send({ cmd: 'status' });
    clearInterval(this.pollT);
    this.pollT = setInterval(() => this.poll(), 15000);
  },

  // Cada 15 s se pide el estado. Se cuentan las preguntas sin respuesta y no el tiempo: con la
  // pantalla apagada Android retrasa los temporizadores
  poll() {
    this.silent = link.got === this.seen ? this.silent + 1 : 0;
    this.seen = link.got;
    if (this.silent >= 3) {  // hay conexión, pero el equipo no contesta: otra desde cero
      raw.add('log', T('El equipo no contesta: vuelvo a conectar'));
      clearInterval(this.pollT);
      link.t.close();
      return link.onDrop();
    }
    if (!this.fresh.hello) link.send({ cmd: 'hello' });  // se perdió la respuesta
    if (!this.fresh.config) link.send({ cmd: 'get' });
    return link.send({ cmd: 'status' });
  },

  // Tras un corte: ¿ha sido el Bluetooth o se ha reiniciado el equipo?
  afterDrop(m) {
    const t = link.dropT;
    if (!t) return;
    link.dropT = 0;
    if (m.uptime == null || m.uptime * 1000 > now() - t + 5000) return;
    raw.add('log', T('El equipo se ha reiniciado hace {0} s ({1})', m.uptime, m.sys?.reset || '?'));
  },

  onDisconnected() {
    clearInterval(this.pollT);
    sec.off();
    adm.reset();
    cfg.beaconDone(false);
    ui.devLine();
  },

  onLine(line) {
    line = line.trim();
    if (!line.startsWith('{')) return;
    let m;
    try { m = JSON.parse(line); } catch { return; }
    switch (m.evt) {
      case 'hello':
        this.hello = m; if (this.fresh) this.fresh.hello = true; ui.devLine(); cfg.limits();
        if (m.admin) link.send({ cmd: 'sec' }); else sec.off();
        break;
      case 'sec': sec.on(m); break;
      case 'adm': adm.on(m); break;
      case 'config': this.config = m.config; if (this.fresh) this.fresh.config = true; sec.remember(); cfg.fill(m.config); if (!this.hello?.admin) cfg.saved(true); ui.devLine(); chat.render(); break;
      case 'status': this.status = m; this.afterDrop(m); ui.status(m); this.ownPosition(); conn.seen(m); sec.learnKey(); break;
      case 'saved': cfg.saved(true); break;
      case 'rx': onRx(m.pkt, m.rssi, m.snr); break;
      case 'tx': onTx(m.pkt, m.kind); break;
      case 'log': raw.add('log', m.msg); break;
      case 'ok':
        if (m.msg === 'baliza' || m.msg === 'beacon') cfg.beaconDone(true);
        if (!/^(raw|mensaje|message|baliza|beacon)$/.test(m.msg) && !sec.saved) toast('✔ ' + T(m.msg || 'hecho')); break;
      case 'error':
        if (m.msg === 'baliza' || m.msg === 'beacon') {
          cfg.beaconDone(false);
          toast(T('Baliza no enviada: {0}', this.whyNoBeacon()), true);
          break;
        }
        toast('✖ ' + T(m.msg || 'error'), true);
        if (sec.saved) sec.fail();
        cfg.saved(false);
        if (m.msg === 'mensaje' || m.msg === 'message' || m.msg === 'raw') chat.failLast();
        break;
    }
  },

  // El equipo solo dice que no ha podido mandarla: el motivo se saca de su último estado
  whyNoBeacon() {
    const s = this.status, g = s?.gps, fixed = this.config?.digi?.lat || this.config?.digi?.lon;
    if (s?.tx === false) return T('el equipo está en solo escucha (sin indicativo o con la transmisión apagada)');
    if (s?.bandOk === false) return T('la frecuencia configurada no es de la banda de su radio');
    if (s?.battery?.low) return T('el equipo tiene la batería baja y no transmite');
    if (g && !g.fix && !(s.mode === 'digi' && fixed)) {
      if (s.mode === 'digi') return T('el digi no tiene posición: ponla en su configuración');
      if (!g.on) return T('el GPS del equipo está apagado');
      if (!g.present) return T('el equipo no recibe nada de su GPS. Mira en su web, en modo avanzado, «Baudios GPS»: 115200 en el Heltec Wireless Tracker, 38400 en el T-LoRa Pager');
      return T('el GPS del equipo aún no tiene posición ({0} satélites). Sácalo a cielo abierto', g.sats ?? 0);
    }
    return T('el equipo no ha podido transmitir');
  },

  // Nuestra posición (GPS del equipo) también va al mapa, con su cola
  ownPosition() {
    const g = this.status?.gps, me = this.myCall();
    if (!g?.fix || !me) return;
    const s = station(me);
    s.me = true;
    trackPoint(s, g.lat, g.lon, now());
    Object.assign(s, { lat: g.lat, lon: g.lon, last: now(), speed: g.speed, alt: g.alt });
    if (this.config?.tracker) { s.table = this.config.tracker.table; s.sym = this.config.tracker.symbol; }
    map.update(s);
    store.save();
  },
};

let phonePos = null;
const phone = {
  watching: false,
  set(p) { phonePos = { lat: p.coords.latitude, lon: p.coords.longitude, t: p.timestamp }; map.phone(phonePos); return phonePos; },
  watch() {
    if (this.watching || !('geolocation' in navigator)) return;
    this.watching = true;
    navigator.geolocation.watchPosition((p) => this.set(p), () => {}, { enableHighAccuracy: false, maximumAge: 60000 });
  },
  why: '',  // por qué falló la última fix()
  // Posición de ahora, para la baliza: la del seguimiento puede ser vieja o aproximada. Si el
  // GPS no la da (bajo techo), se prueba con la de las redes
  async fix() {
    this.why = T('este móvil no da su posición a la app');
    if (!('geolocation' in navigator)) return null;
    const get = (o) => new Promise((ok, ko) => navigator.geolocation.getCurrentPosition(ok, ko, o));
    let p;
    try {
      p = await get({ enableHighAccuracy: true, maximumAge: 10000, timeout: 20000 })
        .catch((e) => { if (e.code === 1) throw e; return get({ enableHighAccuracy: false, maximumAge: 60000, timeout: 10000 }); });
    } catch (e) {
      this.why = e.code === 1 ? T('la app no tiene permiso de ubicación (Ajustes → Apps → Chirptenna APRS → Permisos)')
        : T('el móvil no ha dado su posición: mira que la ubicación esté encendida');
      return null;
    }
    const pos = this.set(p);
    if (!store.prefs.phoneGeo) { store.prefs.phoneGeo = true; store.save(); }
    this.watch();
    return pos;
  },
};

// ------------------------------------------------------------------ paquetes
function station(call) {
  return (store.stations[call] ??= { call, first: now(), n: 0, track: [] });
}

function trackPoint(s, lat, lon, t) {
  const tr = s.track;
  const last = tr[tr.length - 1];
  // Un punto nuevo si se ha movido más de 15 m (las repeticiones de los digis no cuentan)
  if (last && Aprs.distanceKm(last[0], last[1], lat, lon) < 0.015) { last[2] = t; return; }
  tr.push([+lat.toFixed(6), +lon.toFixed(6), t]);
  while (tr.length > MAX_TRACK || (tr.length && t - tr[0][2] > TRACK_KEEP_MS)) tr.shift();
}

function onRx(pkt, rssi, snr) {
  const p = Aprs.parse(pkt);
  const me = dev.myCall();
  const mine = !!(p && me && p.src.toUpperCase() === me);
  // Con un TNC (CA2RXU, APRS LoRa+) el equipo pasa al móvil también lo que transmite él: sin
  // digi en el camino es suyo, se apunta como TX y su posición es la nuestra
  const own = mine && link.proto && !link.chirp() && !Aprs.via(p);
  raw.add(own ? 'tx' : 'rx', pkt, own ? T('el equipo') : rssi == null ? (link.proto === 'kiss' ? 'KISS' : 'TNC2') : `${Math.round(rssi)} dBm · SNR ${snr.toFixed(1)}`, !!p?.emergency);
  if (!p) return;
  if (p.type === 'telem' || p.msg?.telem) tele.onPacket(p);
  if (p.msg && !own) chat.onPacket(p);
  // Con nuestro TOCALL es el eco de la baliza que montó la app: no es el GPS del equipo
  if (own && p.lat != null) tnc.ownPos(p.lat, p.lon, p.speed, p.table, p.sym, p.dest === TOCALL);
  if (own && p.lat != null && p.dest !== TOCALL) auto.mark(p);
  const r = Aprs.route(p), via = Aprs.via(p);
  const t = now();
  // Lo repetido (también nuestras balizas) lo ha transmitido el último digi: se le oye a él
  if (!r.is && r.last && r.last.toUpperCase() !== me && r.last !== (p.object || p.src)) onDigi(r.last, p.object || p.src, rssi, snr, t);
  if (mine) return;  // nuestra propia baliza (o repetida por un digi)
  const call = p.object || p.src;
  // Objeto dado de baja por quien lo puso: fuera del mapa
  if (p.object && p.alive === false && store.stations[call]?.object && store.stations[call].by === p.src) return map.drop(call);
  const s = station(call);
  // La misma baliza llega directa y repetida por los digis: durante un minuto vale el camino más
  // corto, con su señal (la de una copia repetida es la del último digi, no la de la estación)
  s.n++;
  s.last = t;
  const pasos = r.is ? Infinity : r.hops;
  if (s.viaT == null || t - s.viaT > 60000 || pasos <= hopsOf(s)) Object.assign(s, { via, hops: r.hops, wide: r.wide, rssi, snr, viaT: t });
  s.object = !!p.object;
  if (p.object) s.by = p.src;
  if (p.lat != null) {
    trackPoint(s, p.lat, p.lon, t);
    Object.assign(s, { lat: p.lat, lon: p.lon, table: p.table, sym: p.sym });
    s.course = p.course; s.speed = p.speed;
    if (p.alt != null) s.alt = p.alt;
  }
  if (p.comment && p.type !== 'msg') s.comment = p.comment.slice(0, 80);
  if (p.type === 'status') s.status = p.comment;
  if (p.wx) s.wx = p.wx;
  if (p.emergency) { s.emergency = t; sos.onPacket(p, s, rssi, snr); }
  map.update(s);
  heard.dirty();
  if (map.sel === call) map.sheet(call);
  store.save();
}

// El digi como fila propia de «Oídos»: oído directo, con la señal de lo que ha repetido.
// Lo que repite se cuenta aparte de lo que emite él (n)
function onDigi(call, of, rssi, snr, t) {
  const s = station(call);
  s.rep = { n: (s.rep?.n || 0) + 1, of };
  Object.assign(s, { last: t, via: '', hops: 0, wide: '', rssi, snr, viaT: t });
  map.update(s);
  heard.dirty();
  if (map.sel === call) map.sheet(call);
  store.save();
}

function onTx(pkt, kind) {
  raw.add('tx', pkt, kind === 'app' ? T('desde la app') : kind === 'adm' ? T('administración') : kind === 'query' ? T('respuesta') : kind, kind === 'sos');
  const p = Aprs.parse(pkt);
  if (p && (p.type === 'telem' || p.msg?.telem)) tele.onPacket(p);
  if (kind === 'sos') toast(T('🆘 Tu equipo está transmitiendo SOS'), true);
  if (kind === 'msg' || kind === 'raw' || kind === 'app') chat.onTx(p);
}

// ------------------------------------------------------------------ otros firmwares (TNC)
// Con un TNC (KISS o TNC2) el equipo solo pasa paquetes: lo que con Chirptenna hace el
// firmware (indicativo, acuses, reintentos de los mensajes) lo hace aquí la app.
const ax25 = {
  // «EA5JSQ-7» -> 7 bytes; h: repetido (el * de TNC2); last: último de la cabecera
  addr(s, out, h, last) {
    const m = /^([A-Z0-9]{1,6})(?:-(\d{1,2}))?$/.exec(s.toUpperCase());
    if (!m || +(m[2] || 0) > 15) return false;
    const c = m[1].padEnd(6);
    for (let i = 0; i < 6; i++) out.push(c.charCodeAt(i) << 1);
    out.push(0x60 | (h ? 0x80 : 0) | (+(m[2] || 0) << 1) | (last ? 1 : 0));
    return true;
  },
  encode(tnc2) {
    const gt = tnc2.indexOf('>'), colon = tnc2.indexOf(':');
    if (gt <= 0 || colon < gt) return null;
    const hdr = tnc2.slice(gt + 1, colon).split(',').filter(Boolean);
    const out = [];
    if (!this.addr(hdr[0], out, false, false) || !this.addr(tnc2.slice(0, gt), out, false, hdr.length === 1)) return null;
    for (let i = 1; i < hdr.length; i++) if (!this.addr(hdr[i].replace(/\*$/, ''), out, hdr[i].endsWith('*'), i === hdr.length - 1)) return null;
    out.push(0x03, 0xf0);
    for (const b of new TextEncoder().encode(tnc2.slice(colon + 1))) out.push(b);
    return out;
  },
  decode(b) {
    const calls = [];
    let i = 0;
    for (; i + 7 <= b.length; i += 7) {
      let c = '';
      for (let j = 0; j < 6; j++) c += String.fromCharCode(b[i + j] >> 1);
      c = c.trim();
      const ssid = (b[i + 6] >> 1) & 15;
      calls.push({ c: ssid ? `${c}-${ssid}` : c, h: !!(b[i + 6] & 0x80) });
      if (b[i + 6] & 1) { i += 7; break; }
    }
    if (calls.length < 2 || b[i] !== 0x03) return null;
    const info = new TextDecoder().decode(b.slice(i + 2));
    const path = calls.slice(2).map((x) => x.c + (x.h ? '*' : ''));
    return `${calls[1].c}>${[calls[0].c, ...path].join(',')}:${info.replace(/[\r\n]+$/, '')}`;
  },
};

const kiss = {
  f: null, esc: false, txt: '',
  reset() { this.f = null; this.esc = false; this.txt = ''; },
  // Tramas KISS (FEND … FEND); lo que llega fuera de ellas puede ser NMEA (CA2RXU lo manda así)
  feed(u8) {
    for (const x of u8) {
      if (x === 0xc0) {
        // FEND abre la trama; el siguiente la cierra (dos seguidos: sigue abierta)
        if (this.f?.length) {
          const f = this.f;
          this.f = null;
          if (f.length > 1 && (f[0] & 0x0f) === 0) {
            try { const pkt = ax25.decode(new Uint8Array(f.slice(1))); if (pkt) onRx(pkt, null, null); } catch (e) { console.warn('KISS', e); }
          }
        } else this.f = [];
        this.esc = false;
      } else if (this.f) {
        if (this.esc) { this.f.push(x === 0xdc ? 0xc0 : x === 0xdd ? 0xdb : x); this.esc = false; }
        else if (x === 0xdb) this.esc = true;
        else if (this.f.length < 1024) this.f.push(x);
      } else if (x === 0x0a) { tnc.onLine(this.txt); this.txt = ''; }
      else if (this.txt.length < 200) this.txt += String.fromCharCode(x);
    }
  },
  frame(tnc2) {
    const a = ax25.encode(tnc2);
    if (!a) return null;
    const out = [0xc0, 0x00];
    for (const x of a) {
      if (x === 0xc0) out.push(0xdb, 0xdc);
      else if (x === 0xdb) out.push(0xdb, 0xdd);
      else out.push(x);
    }
    out.push(0xc0);
    return new Uint8Array(out);
  },
};

const tnc = {
  pend: [], gps: null, retryT: null,
  // Lo que se espera el acuse antes de cada reenvío, como el firmware
  GAPS: [45e3, 90e3, 180e3],
  call() { return (store.prefs.tncCall || '').trim().toUpperCase(); },
  head() { const p = store.prefs.tncPath ?? 'WIDE1-1'; return `${this.call()}>${TOCALL}${p ? ',' + p : ''}`; },

  onLine(line) {
    line = line.replace(/\r/g, '').trim();
    if (!line) return;
    if (line[0] === '$') return this.nmea(line);
    if (/^[A-Za-z0-9-]{1,9}>[^:]+:/.test(line)) onRx(line, null, null);
  },

  // La posición del equipo, si manda NMEA ($GxRMC) por Bluetooth
  nmea(s) {
    const f = s.split(',');
    if (!/^\$G.RMC$/.test(f[0]) || f[2] !== 'A') return;
    const dm = (v, h, n) => { const d = +v.slice(0, n) + +v.slice(n) / 60; return h === 'S' || h === 'W' ? -d : d; };
    const lat = dm(f[3], f[4], 2), lon = dm(f[5], f[6], 3);
    if (!isFinite(lat) || !isFinite(lon)) return;
    this.ownPos(lat, lon, +f[7] * 1.852 || 0);
    this.gps.course = f[8] ? +f[8] : -1;
    auto.tick();
  },

  // Nuestra posición (NMEA o la baliza del propio equipo): distancias y nuestro punto del mapa
  // keep: no la apunta como GPS del equipo (la baliza de la app con la posición del móvil)
  ownPos(lat, lon, speed, table, sym, keep) {
    if (!keep) this.gps = { lat, lon, t: now(), speed: speed || 0 };
    const me = this.call();
    if (!me) return;
    const st = station(me);
    st.me = true;
    trackPoint(st, lat, lon, now());
    Object.assign(st, { lat, lon, last: now(), speed: speed || 0 });
    if (sym) { st.table = table; st.sym = sym; }
    map.update(st);
    store.save();
  },

  async send(pkt) {
    let ok = false;
    if (link.proto === 'kiss') {
      const f = kiss.frame(pkt);
      if (!f) { toast(T('Indicativo o path no válidos para AX.25'), true); return false; }
      ok = await link.write(f);
    } else {
      // TNC2: por Bluetooth, un paquete por escritura; por TCP, una línea por paquete
      ok = await link.write(new TextEncoder().encode(link.t === tcpSock ? pkt + '\r\n' : pkt), true);
    }
    if (ok) onTx(pkt, 'app');
    else raw.add('log', T('No se pudo enviar: {0}', pkt));
    return ok;
  },

  // Baliza con otros firmwares: la monta la app (posición sin comprimir, con mensajería «=»)
  // con la posición del GPS del equipo si la manda por NMEA o, si no, la del móvil
  async beacon() {
    if (this.fixing) return false;  // ya hay una esperando la posición
    if (!this.call()) { toast(T('Pon tu indicativo en Config → Conexión para mandar la baliza'), true); return false; }
    let pos = this.gps && now() - this.gps.t < 120e3 ? this.gps : null;
    const own = !!pos;
    // «Solo la del equipo»: si el móvil no va con él, la suya pondría el equipo donde no está
    if (!pos && store.prefs.tncPos === 'dev') {
      toast(T('Baliza no enviada: el equipo no ha dado su posición en los últimos 2 minutos (Config → Conexión → Posición de la baliza)'), true);
      return false;
    }
    if (!pos) {
      this.fixing = true;
      toast(T('Buscando la posición del móvil…'));
      try { pos = await phone.fix(); } finally { this.fixing = false; }
      if (!pos) { toast(T('Baliza no enviada: {0}', phone.why), true); return false; }
      if (!link.connected() || link.chirp()) { toast(T('Baliza no enviada: el equipo se ha desconectado'), true); return false; }
    }
    const ok = await this.sendPos(pos);
    if (ok) {
      const src = own ? T('la posición del equipo') : T('la posición del móvil');
      // Un iGate descarta sin avisar lo que no va a transmitir: por TCP solo se sabe que lo tiene
      toast(link.t === tcpSock ? T('Baliza entregada al equipo con {0}. Si es un iGate y no sale por radio, mira en su web la transmisión LoRa y «Accept own frames».', src)
        : T('Baliza enviada con {0}', src));
    } else toast(T('Baliza no enviada'), true);
    return ok;
  },

  async sendPos(pos) {
    const sym = store.prefs.tncSym || '/[';
    // Grados y minutos con dos decimales (DDMM.mmN / DDDMM.mmE), redondeando en centésimas de minuto
    const dm = (v, w, h) => {
      const c = Math.round(Math.abs(v) * 6000);
      return String(Math.floor(c / 6000)).padStart(w, '0') + ((c % 6000) / 100).toFixed(2).padStart(5, '0') + h[v < 0 ? 1 : 0];
    };
    // En marcha, rumbo y velocidad en nudos (CCC/VVV) antes del comentario
    const kn = Math.round((pos.speed || 0) / 1.852);
    const cse = pos.speed >= 5 && pos.course >= 0 ? `${String(Math.round(pos.course) % 360 || 360).padStart(3, '0')}/${String(Math.min(kn, 999)).padStart(3, '0')}` : '';
    const info = '=' + dm(pos.lat, 2, 'NS') + sym[0] + dm(pos.lon, 3, 'EW') + sym[1] + cse + (store.prefs.tncCmt || '').slice(0, 43 - cse.length);
    const ok = await this.send(`${this.head()}:${info}`);
    if (ok) {
      this.ownPos(pos.lat, pos.lon, pos.speed, sym[0], sym[1], true);
      auto.mark(pos);
    }
    return ok;
  },

  bulletin(text) { return this.send(`${this.head()}::${BLN.padEnd(9)}:${text}`); },
  ack(to, id) { return this.send(`${this.head()}::${to.padEnd(9)}:ack${id}`); },

  msg(o) {
    store.prefs.tncSeq = ((store.prefs.tncSeq || 0) % 9999) + 1;
    store.save();
    this.pend.push({ o, id: String(store.prefs.tncSeq), n: 0, next: 0 });
    this.tick();
  },

  tick() {
    clearTimeout(this.retryT);
    const t = now();
    this.pend = this.pend.filter((p) => p.o.state !== 'acked' && p.o.state !== 'rej' && p.n <= this.GAPS.length);
    for (const p of this.pend) {
      if (t < p.next || !link.connected()) continue;
      const first = !p.n;
      this.send(`${this.head()}::${p.o.peer.padEnd(9)}:${p.o.text}{${p.id}`).then((ok) => { if (!ok && first) chat.failLast(); });
      p.next = t + (this.GAPS[p.n] || 0);
      p.n++;
    }
    if (this.pend.length) this.retryT = setTimeout(() => this.tick(), 5000);
  },
};

// Baliza automática con otros firmwares: cada cierto tiempo o según el movimiento. En el APK la
// posición del móvil viene del plugin PhoneGps, que sigue con la pantalla apagada (el WebView no);
// en el navegador, solo con la página a la vista. Apagada si no se pide.
const auto = {
  up: false, every: 0, pos: null, last: null, retryAt: 0, busy: false, t: null, note: '', chain: Promise.resolve(),
  MIN_GAP: 30, STOPPED: 1800, MAX_ACC: 200,

  mode() { return store.prefs.tncAuto || ''; },
  wants() { return this.up && !!this.mode() && !!link.proto && !link.chirp() && !!tnc.call(); },
  usesPhone() { return this.wants() && store.prefs.tncPos !== 'dev'; },

  // Se llama al conectar, al desconectar y al cambiar los ajustes; de una en una
  sync(up = this.up) {
    this.up = up;
    this.chain = this.chain.then(() => this.apply()).catch((e) => console.warn('baliza automática', e));
    return this.chain;
  },

  async apply() {
    let every = this.usesPhone() ? (this.mode() === 'move' ? 5 : 30) : 0;
    this.note = '';
    const G = NATIVE ? ChirpNative.PhoneGps : null;
    if (every && G && !(await G.check()).granted) {
      every = 0;
      this.note = T('La app no tiene permiso de ubicación: solo se usará la posición del equipo.');
    }
    await native.keepAlive(this.up, every > 0);
    if (every !== this.every) {
      if (G) {
        if (every) {
          this.lst ??= await G.addListener('pos', (p) => this.onPos(p));
          await G.start({ every });
        } else await G.stop();
      } else if ('geolocation' in navigator) {
        navigator.geolocation.clearWatch(this.watchId);
        if (every) {
          this.watchId = navigator.geolocation.watchPosition((p) => {
            const c = p.coords;
            this.onPos({ lat: c.latitude, lon: c.longitude, speed: (c.speed || 0) * 3.6, course: c.heading ?? -1, acc: c.accuracy });
          }, () => {}, { enableHighAccuracy: true, maximumAge: 5000 });
        }
      }
      this.every = every;
      if (!every) this.pos = null;
    }
    clearInterval(this.t);
    if (this.wants()) { this.t = setInterval(() => this.tick(), 15000); this.tick(); }
    this.render();
  },

  onPos(p) {
    if (!(p.acc <= this.MAX_ACC)) return;  // aproximada: pondría la estación a cientos de metros
    this.pos = { lat: p.lat, lon: p.lon, speed: p.speed || 0, course: p.course ?? -1, t: now() };
    phone.set({ coords: { latitude: p.lat, longitude: p.lon }, timestamp: now() });
    this.tick();
  },

  // Ha salido una baliza (nuestra, a mano, o del propio equipo): desde ahí se cuenta
  mark(p) { this.last = { lat: p.lat, lon: p.lon, course: p.speed >= 5 ? p.course ?? -1 : -1, t: now() }; },

  due(p) {
    const l = this.last;
    if (!l) return true;
    const dt = (now() - l.t) / 1000;
    if (dt < this.MIN_GAP) return false;
    if (this.mode() !== 'move') return dt >= +this.mode() * 60;
    const v = p.speed || 0, km = Aprs.distanceKm(l.lat, l.lon, p.lat, p.lon);
    if (v < 5 && km < 0.1) return dt >= this.STOPPED;
    if (dt >= Math.max(120, Math.min(600, 120 * 90 / Math.max(v, 1)))) return true;  // 2 min a 90 km/h, 10 min a pie
    if (v < 5 || km < 0.05 || !(p.course >= 0) || !(l.course >= 0)) return false;
    const turn = Math.abs(((p.course - l.course + 540) % 360) - 180);
    return turn >= 25 + 240 / v;  // en las curvas, antes: más giro cuanto más despacio
  },

  async tick() {
    if (this.busy || !this.wants() || !link.connected() || now() < this.retryAt) return;
    const fresh = (p) => p && now() - p.t < 120e3;
    const own = fresh(tnc.gps);
    const pos = own ? tnc.gps : store.prefs.tncPos !== 'dev' && fresh(this.pos) ? this.pos : null;
    if (!pos) return;  // sin posición no se manda nada
    if (!this.due(pos)) return;
    this.busy = true;
    try {
      if (await tnc.sendPos(pos)) this.retryAt = 0;
      else this.retryAt = now() + 60e3;
    } finally { this.busy = false; }
    this.render();
  },

  render() {
    const h = $('#autoHint');
    if (!h) return;
    h.textContent = !this.mode() ? ''
      : this.note || (this.last && this.wants() ? T('Última baliza: {0}.', new Date(this.last.t).toLocaleTimeString(LOC, { hour: '2-digit', minute: '2-digit' })) + ' ' : '')
        + (this.mode() === 'move' ? T('En marcha, cada 2 a 10 min según la velocidad y en los giros; parado, cada 30 min.') : T('Cada {0} min.', this.mode()))
        + ' ' + T('Solo con la app conectada. No la uses si el equipo ya manda sus propias balizas con este indicativo.');
  },
};

// Texto que admite APRS: ASCII imprimible sin | ~ { (las tildes se quitan)
const aprsText = (s) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/[^\x20-\x7e]|[|~{]/g, '');

// ------------------------------------------------------------------ chat
const chat = {
  open: null,

  convs() {
    const by = dict({ [GENERAL]: { peer: GENERAL, last: null, unread: 0 } });
    for (const m of store.msgs) {
      const c = (by[m.peer] ??= { peer: m.peer, last: null, unread: 0 });
      if (!c.last || m.t >= c.last.t) c.last = m;
      if (m.dir === 'in' && m.t > (store.read[m.peer] || 0)) c.unread++;
    }
    const gen = by[GENERAL];
    delete by[GENERAL];
    return [gen, ...Object.values(by).sort((a, b) => b.last.t - a.last.t)];
  },

  onPacket(p) {
    const me = dev.myCall();
    const m = p.msg;
    const src = p.src.toUpperCase();
    // Canal general: boletines BLNx de cualquiera
    if (m.bulletin && /^BLN/.test(m.to)) {
      if (me && src === me) return;  // el nuestro, repetido por un digi
      if (store.msgs.some((x) => x.peer === GENERAL && x.from === src && x.text === m.text && now() - x.t < 6 * 3600e3)) return;
      this.add({ peer: GENERAL, from: src, dir: 'in', text: m.text, id: '', via: Aprs.via(p) });
      return;
    }
    const to = m.to.toUpperCase();
    // Con un TNC (un iGate de CA2RXU, por ejemplo) se enseñan también los mensajes a otro SSID
    // de tu indicativo: los del propio iGate (EA1ABC-10 si tú eres EA1ABC-7). Esos los acusa él.
    const base = (c) => c.replace(/-\d+$/, '');
    const mine = !!me && to === me;
    const sibling = !!me && !mine && link.proto && !link.chirp() && base(to) === base(me);
    if ((!mine && !sibling) || m.telem || ADM_RE.test(m.text)) return;  // las órdenes firmadas no son charla
    if (m.ack || m.rej) {  // acuse de uno nuestro
      if (!mine) return;
      const o = [...store.msgs].reverse().find((x) => x.dir === 'out' && x.peer === src && x.id === m.id);
      if (o && o.state !== 'acked') { o.state = m.ack ? 'acked' : 'rej'; o.ackT = now(); store.save(); this.render(); }
      return;
    }
    // Con un TNC el acuse lo manda la app (también a las repeticiones: el nuestro se perdió)
    // (salvo que el equipo, con el mismo indicativo, ya los acuse él)
    if (mine && m.id && !store.prefs.tncDevAck && link.proto && !link.chirp() && link.connected()) tnc.ack(src, m.id);
    // Repetición (no nos llegó nuestro acuse, o la copia de un digi): no se duplica
    if (store.msgs.some((x) => x.dir === 'in' && x.peer === src && x.text === m.text && x.id === m.id && now() - x.t < 3600e3)) return;
    const seen = mine && adm.onMessage(src, m.text);  // respuesta a «Pedir estado»: ya se ha enseñado
    this.add({ peer: src, dir: 'in', text: m.text, id: m.id, via: Aprs.via(p), ...(sibling ? { toCall: to } : {}) }, seen);
  },

  add(msg, seen) {
    msg.k = now() + Math.random();
    msg.t = now();
    store.msgs.push(msg);
    store.trim(msg.peer);
    const label = msg.peer === GENERAL ? `General · ${msg.from}` : msg.peer;
    if (this.open === msg.peer && document.visibilityState === 'visible' && ui.tab === 'chat' || seen) store.read[msg.peer] = now();
    else notify(T('Mensaje de {0}', label), msg.text, 'msg-' + msg.peer, false, { peer: msg.peer });
    store.save();
    this.render();
  },

  // El equipo ha transmitido un mensaje (o un boletín): lo casamos con el nuestro pendiente
  onTx(p) {
    if (!p?.msg || p.msg.ack || p.msg.rej) return;
    const peer = p.msg.bulletin ? GENERAL : p.msg.to.toUpperCase();
    const o = [...store.msgs].reverse().find((x) => x.dir === 'out' && x.peer === peer && x.text === p.msg.text && (x.state === 'pending' || (x.id && x.id === p.msg.id)));
    if (!o) return;
    o.id = p.msg.id;
    o.tries = (o.tries || 0) + 1;
    if (o.state === 'pending') o.state = 'sent';
    o.sentT ??= now();
    store.save();
    this.render();
  },

  failLast() {
    const o = [...store.msgs].reverse().find((x) => x.dir === 'out' && x.state === 'pending');
    if (o) { o.state = 'failed'; store.save(); this.render(); }
  },

  async send(peer, text) {
    text = aprsText(text).trim().slice(0, 67);
    if (!text) return;
    if (!link.connected()) return toast(T('Conecta el equipo para enviar'), true);
    const me = dev.myCall();
    if (!link.chirp()) {
      if (!me) return toast(T('Pon tu indicativo en Config → Conexión para enviar con este firmware'), true);
    } else if (!me || dev.config?.tx === false) return toast(T('El equipo está en «solo escucha» o sin indicativo'), true);
    const o = { k: now() + Math.random(), peer, dir: 'out', text, t: now(), state: 'pending' };
    store.msgs.push(o);
    store.trim(peer);
    store.save();
    this.render();
    if (!link.chirp()) {
      if (peer === GENERAL) { if (!(await tnc.bulletin(text))) this.failLast(); }
      else tnc.msg(o);
    } else if (peer === GENERAL) {
      const path = dev.config?.path ? ',' + dev.config.path : '';
      await link.send({ cmd: 'raw', tnc2: `${me}>${TOCALL}${path}::${BLN.padEnd(9)}:${text}` });
    } else {
      await link.send({ cmd: 'msg', to: peer, text });
    }
  },

  // Pregunta corta (?APRSS…): sin número, así el equipo no la repite
  ask(peer, text) {
    store.msgs.push({ k: now() + Math.random(), peer, dir: 'out', text, t: now(), state: 'pending', q: true });
    store.read[peer] = now();
    store.save();
    this.render();
    const path = dev.config?.path ? ',' + dev.config.path : '';
    return link.send({ cmd: 'raw', tnc2: `${dev.myCall()}>${TOCALL}${path}::${peer.padEnd(9)}:${text}` });
  },

  openConv(peer) {
    peer = peer.toUpperCase();
    this.open = peer;
    store.read[peer] = now();
    store.save();
    ui.show('chat');
    this._scrollNext = true;
    this.render();
  },

  stateTxt(m) {
    if (m.dir !== 'out') return (m.toCall ? T('para {0}', esc(m.toCall)) + ' · ' : '') + viaTxt(esc(m.via));
    if (m.state === 'pending') return T('enviando…');
    if (m.state === 'failed') return `<span class="bad">✖ ${T('no enviado')}</span>`;
    if (m.peer === GENERAL || m.q) return '✓ ' + T('enviado');
    if (m.state === 'acked') return `<span class="ok">✓✓ ${T('recibido')}</span>`;
    if (m.state === 'rej') return `<span class="bad">${T('rechazado')}</span>`;
    if (now() - (m.sentT || m.t) > ACK_TIMEOUT_MS) return `<span class="bad">✖ ${T('sin acuse')}</span>`;
    return `✓ ${T('enviado')}${m.tries > 1 ? ` (${m.tries})` : ''}`;
  },

  render() {
    const list = this.convs();
    const unread = list.reduce((a, c) => a + c.unread, 0);
    $('#unread').hidden = !unread;
    $('#unread').textContent = unread;
    document.title = unread ? `(${unread}) Chirptenna APRS` : 'Chirptenna APRS';
    $('#chatList').hidden = !!this.open;
    $('#chatView').hidden = !this.open;
    if (!this.open) return this.renderList(list);
    const peer = this.open, gen = peer === GENERAL;
    const s = store.stations[peer];
    $('#chatAvatar').innerHTML = avatar(peer, 'sm');
    $('#chatWith').textContent = gen ? 'General' : peer;
    $('#chatInfo').textContent = gen ? T('Boletines (BLN): sin acuse, para todos los que te oigan')
      : s ? [T('oído {0}', hace(s.last)), distTxt(s), s.via ? viaTxt(s.via) : ''].filter(Boolean).join(' · ') : T('sin oír todavía');
    $('#btnChatMap').hidden = gen || !s || s.lat == null;
    const box = $('#bubbles');
    const atEnd = box.scrollHeight - box.scrollTop - box.clientHeight < 40;
    let day = '';
    const msgs = store.msgs.filter((m) => m.peer === peer);
    box.innerHTML = (gen ? `<p class="chatnote">${T('Lo que escribas aquí sale como boletín APRS: lo reciben todos los equipos al alcance, sin confirmación de entrega.')}</p>` : '') +
      msgs.map((m) => {
        const d = new Date(m.t).toLocaleDateString(LOC);
        const sep = d !== day ? `<div class="daysep">${d === new Date().toLocaleDateString(LOC) ? T('Hoy') : d}</div>` : '';
        day = d;
        const time = new Date(m.t).toLocaleTimeString(LOC, { hour: '2-digit', minute: '2-digit' });
        const from = gen && m.dir === 'in' ? `<span class="from" style="color:${color(m.from)}">${esc(m.from)}</span>` : '';
        return `${sep}<div class="bubble ${m.dir === 'out' ? 'me' : ''}">${from}${esc(m.text)}<span class="meta">${time} · ${this.stateTxt(m)}</span></div>`;
      }).join('');
    if (atEnd || this._scrollNext) box.scrollTop = box.scrollHeight;
    this._scrollNext = false;
    const q = (dev.config?.msg?.quick || []).filter(Boolean);
    $('#quick').innerHTML = (q.length ? q : QUICK_DEFAULT).map((t) => `<button type="button">${esc(t)}</button>`).join('');
  },

  renderList(list) {
    $('#convEmpty').hidden = list.length > 1;
    const row = (c) => {
      const gen = c.peer === GENERAL, m = c.last;
      let preview = m ? (m.dir === 'out' ? T('Tú:') + ' ' : gen ? m.from + ': ' : '') + m.text : T('Mensajes para todos (boletines)');
      let status = '';
      if (m?.dir === 'out' && !gen) {
        if (m.state === 'acked') status = '<span class="ok">✓✓</span>';
        else if (m.state === 'failed' || m.state === 'rej' || (m.state === 'sent' && now() - (m.sentT || m.t) > ACK_TIMEOUT_MS)) status = `<span class="bad">${T('sin acuse')}</span>`;
      }
      return `<button class="conv${c.unread ? ' unread' : ''}${gen ? ' general' : ''}" data-peer="${esc(c.peer)}">
          ${avatar(c.peer)}
          <span class="txt"><b>${gen ? 'General' : esc(c.peer)}</b><span>${esc(preview)}</span></span>
          <span class="when"><span>${m ? hhmm(m.t) : ''}</span>${c.unread ? `<i class="badge">${c.unread}</i>` : status}</span>
        </button>`;
    };
    $('#convs').innerHTML = row(list[0]) + (list.length > 1 ? `<span class="label">${T('Conversaciones')}</span>` : '') + list.slice(1).map(row).join('');
  },

  init() {
    $('#convs').addEventListener('click', (e) => { const c = e.target.closest('.conv'); if (c) this.openConv(c.dataset.peer); });
    $('#btnBack').addEventListener('click', () => { this.open = null; this.render(); });
    $('#btnChatMap').addEventListener('click', () => map.focus(this.open));
    $('#newChat').addEventListener('submit', (e) => {
      e.preventDefault();
      const to = $('#newTo').value.trim().toUpperCase();
      if (!/^[A-Z0-9]{3,6}(-\d{1,2})?$/.test(to)) return toast(T('Indicativo no válido'), true);
      $('#newTo').value = '';
      this.openConv(to);
    });
    const txt = $('#msgText');
    txt.addEventListener('input', () => {
      const clean = aprsText(txt.value);
      if (clean !== txt.value) txt.value = clean;
      $('#msgCount').textContent = 67 - txt.value.length;
    });
    $('#composer').addEventListener('submit', (e) => {
      e.preventDefault();
      if (!this.open) return;
      this._scrollNext = true;
      this.send(this.open, txt.value);
      txt.value = '';
      $('#msgCount').textContent = 67;
    });
    $('#quick').addEventListener('click', (e) => {
      const b = e.target.closest('button');
      if (!b || !this.open) return;
      this._scrollNext = true;
      this.send(this.open, b.textContent);
    });
    setInterval(() => this.render(), 30000);  // las horas y los que se quedan sin acuse
  },
};

// ------------------------------------------------------------------ SOS
const sos = {
  current: null, audio: null, osc: null, sirenT: null, vibT: null,

  unlockAudio() {
    try { this.audio ??= new (window.AudioContext || window.webkitAudioContext)(); this.audio.resume(); } catch {}
  },

  onPacket(p, s, rssi, snr) {
    const call = s.call;
    const e = store.sos[call];
    const t = now();
    const alert = !e || (e.ackT && t - e.ackT > SOS_REALERT_MS) || (!e.ackT && this.current !== call);
    const x = store.sos[call] = { ...(e || { first: t, n: 0 }), call, t, rssi, snr, via: Aprs.via(p), comment: p.comment || s.comment || '' };
    x.n++;
    if (p.lat != null) { x.lat = p.lat; x.lon = p.lon; }
    if (alert) x.ackT = 0;
    store.save();
    this.bar();
    // Primero el aviso y la sirena: un dato raro en los detalles no puede dejarlo mudo
    if (alert) notify('🆘 ' + T('SOS de {0}', call), x.lat != null ? `${x.lat.toFixed(5)}, ${x.lon.toFixed(5)}` : T('sin posición'), 'sos-' + call, true, { sos: call });
    if (alert || this.current === call) this.show(call);
  },

  show(call) {
    const x = store.sos[call];
    if (!x) return;
    const wasOpen = this.current;
    this.current = call;
    $('#sosTitle').textContent = call;
    $('#sos').hidden = false;
    if (!wasOpen) this.alarm(true);
    $('#sosWhen').textContent = `${cap(hace(x.t))} · ${x.n === 1 ? T('1 aviso') : T('{0} avisos', x.n)} · ${viaTxt(x.via)}`;
    const me = dev.myPos();
    const tiles = [];
    if (x.lat != null) {
      if (me) {
        const d = Aprs.distanceKm(me.lat, me.lon, x.lat, x.lon), b = Aprs.bearing(me.lat, me.lon, x.lat, x.lon);
        tiles.push([T('Distancia'), `${d < 10 ? dec(d.toFixed(1)) : Math.round(d)} km ${DIRS[Math.round(b / 45) % 8]} (${Math.round(b)}°)`]);
      }
      tiles.push(['Locator', Aprs.locator(x.lat, x.lon)], [T('Latitud'), x.lat.toFixed(5)], [T('Longitud'), x.lon.toFixed(5)]);
    } else tiles.push([T('Posición'), T('sin posición')]);
    if (x.rssi != null) tiles.push([T('Señal'), `${Math.round(x.rssi)} dBm · SNR ${x.snr?.toFixed(1)}`]);
    $('#sosTiles').innerHTML = tiles.map(([k, v]) => `<div class="tile"><span>${k}</span><b>${esc(v)}</b></div>`).join('');
    $('#sosComment').textContent = x.comment;
    $('#sosMap').hidden = x.lat == null;
    $('#sosCopy').hidden = x.lat == null;
    $('#sosMsg').hidden = /^SOS[0-9A-F]{3}$/.test(call);  // sin indicativo: no puede recibir mensajes
  },

  // Sirena (dos tonos) y vibración hasta que se pulsa «Visto»
  alarm(on) {
    clearInterval(this.sirenT); clearInterval(this.vibT);
    try { this.osc?.stop(); } catch {}
    this.osc = null;
    navigator.vibrate?.(0);
    if (!on) return;
    const vib = () => navigator.vibrate?.([600, 200, 600, 200, 600]);
    vib();
    this.vibT = setInterval(vib, 3000);
    if (!store.prefs.siren || !this.audio) return;
    try {
      const ctx = this.audio;
      ctx.resume();
      const osc = ctx.createOscillator(), gain = ctx.createGain();
      osc.type = 'square';
      gain.gain.value = 0.15;
      osc.connect(gain).connect(ctx.destination);
      osc.start();
      this.osc = osc;
      let hi = false;
      const step = () => { hi = !hi; osc.frequency.setValueAtTime(hi ? 960 : 640, ctx.currentTime); };
      step();
      this.sirenT = setInterval(step, 450);
    } catch {}
  },

  ack() {
    const x = store.sos[this.current];
    if (x) x.ackT = now();
    this.current = null;
    $('#sos').hidden = true;
    this.alarm(false);
    store.save();
    this.bar();
  },

  // Franja roja bajo la cabecera mientras haya un SOS de la última media hora
  bar() {
    const list = Object.values(store.sos).filter((x) => now() - x.t < SOS_BAR_MS).sort((a, b) => b.t - a.t);
    const b = $('#sosBar');
    b.hidden = !list.length;
    document.body.classList.toggle('has-sosbar', !!list.length);
    if (list.length) {
      b.textContent = `${T('SOS de {0}', list[0].call)} · ${hace(list[0].t)}${list.length > 1 ? ' · ' + T('y {0} más', list.length - 1) : ''} — ${T('toca para ver')}`;
      b.dataset.call = list[0].call;
    }
  },

  init() {
    $('#sosOk').addEventListener('click', () => this.ack());
    $('#sosMap').addEventListener('click', () => { const c = this.current; this.ack(); map.focus(c); });
    $('#sosMsg').addEventListener('click', () => { const c = this.current; this.ack(); chat.openConv(c); });
    $('#sosCopy').addEventListener('click', async () => {
      const x = store.sos[this.current];
      try { await navigator.clipboard.writeText(`${x.call} ${x.lat.toFixed(5)}, ${x.lon.toFixed(5)} (${Aprs.locator(x.lat, x.lon)})`); toast(T('Posición copiada')); }
      catch { toast(`${x.lat.toFixed(5)}, ${x.lon.toFixed(5)}`); }
    });
    $('#sosBar').addEventListener('click', (e) => this.show(e.currentTarget.dataset.call));
    this.bar();
    setInterval(() => this.bar(), 60000);
  },
};

// ------------------------------------------------------------------ ayudas
function ago(t) {
  const s = Math.max(0, (now() - t) / 1000);
  if (s < 60) return T('ahora');
  if (s < 3600) return `${Math.floor(s / 60)} min`;
  if (s < 86400) return `${Math.floor(s / 3600)} h`;
  return `${Math.floor(s / 86400)} d`;
}
const hace = (t) => (now() - t < 60e3 ? T('ahora') : T('hace {0}', ago(t)));
const cap = (s) => s[0].toUpperCase() + s.slice(1);
function hhmm(t) {
  const d = new Date(t);
  if (now() - t < 86400e3 && d.getDate() === new Date().getDate()) return d.toLocaleTimeString(LOC, { hour: '2-digit', minute: '2-digit' });
  if (now() - t < 6 * 86400e3) return d.toLocaleDateString(LOC, { weekday: 'short' });
  return d.toLocaleDateString(LOC, { day: 'numeric', month: 'short' });
}
const DIRS = EN ? ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'] : ['N', 'NE', 'E', 'SE', 'S', 'SO', 'O', 'NO'];
function distKm(s) {
  const me = dev.myPos();
  if (!me || s.lat == null || s.me) return null;
  return Aprs.distanceKm(me.lat, me.lon, s.lat, s.lon);
}
function distTxt(s) {
  const d = distKm(s);
  if (d == null) return '';
  const me = dev.myPos();
  const b = Aprs.bearing(me.lat, me.lon, s.lat, s.lon);
  return `${d < 10 ? dec(d.toFixed(1)) : Math.round(d)} km ${DIRS[Math.round(b / 45) % 8]}`;
}

// Cómo se oye una estación, en un solo hueco: la señal si llega directa; si no, los saltos.
// Saltos de una estación guardada (las de antes de la 0.5.1 no los llevan: se cuentan los digis)
const hopsOf = (s) => (s.via === 'IS' ? Infinity : s.via ? s.hops || s.via.split(',').length : 0);
const repTxt = (s) => (s.rep ? T('repite a {0}', s.rep.of) + (s.rep.n > 1 ? ` (${s.rep.n})` : '') : '');
const hopsTxt = (n) => (n === 1 ? T('1 salto') : T('{0} saltos', n));
// Nivel de 0 a 3 por lo que le sobra al SNR sobre el mínimo que decodifica el SF (−20 dB en SF12)
const SIG_LEVEL = [T('Al límite'), T('Floja'), T('Regular'), T('Buena')];
function sigLevel(snr) {
  const sobra = snr - (10 - 2.5 * (dev.config?.radio?.sf || 12));
  return sobra >= 20 ? 3 : sobra >= 12 ? 2 : sobra >= 5 ? 1 : 0;
}
const ICO_DIRECT = '<svg viewBox="0 0 14 12" width="14" aria-hidden="true"><circle class="f" cx="3" cy="6" r="2"/><path d="M7.2 3a4.6 4.6 0 0 1 0 6M10.6 1a8 8 0 0 1 0 10"/></svg>';
const ICO_NET = '<svg viewBox="0 0 12 12" width="12" aria-hidden="true"><circle cx="6" cy="6" r="4.9"/><path d="M1.2 6h9.6M6 1.1c2.6 2.8 2.6 7 0 9.8M6 1.1c-2.6 2.8-2.6 7 0 9.8"/></svg>';
// Una cadena con un punto gordo por digi (más de 4 no caben: el número va en el texto)
function hopChain(n) {
  n = Math.min(n, 4);
  const w = 11 + n * 8, dots = Array.from({ length: n }, (_, i) => `<circle class="f" cx="${10.5 + 8 * i - 1}" cy="6" r="2.7"/>`).join('');
  return `<svg viewBox="0 0 ${w} 12" width="${w}" aria-hidden="true"><path d="M1.5 6H${w - 1.5}"/><circle class="f" cx="1.5" cy="6" r="1.5"/>${dots}<circle class="f" cx="${w - 1.5}" cy="6" r="1.5"/></svg>`;
}
function howHeard(s) {
  const n = hopsOf(s);
  if (n === Infinity) return `<span class="how net">${ICO_NET}Internet</span>`;
  if (n) return `<span class="how hop" title="${hopsTxt(n)}">${hopChain(n)}${esc(s.wide) || hopsTxt(n)}</span>`;
  if (s.rssi == null || s.snr == null) return `<span class="how dir">${ICO_DIRECT}${T('Directo')}</span>`;
  const l = sigLevel(s.snr);
  const bars = [0, 1, 2, 3].map((i) => `<rect class="f" x="${i * 4}" y="${(10 - i * 3.2).toFixed(1)}" width="3" height="${(4 + i * 3.2).toFixed(1)}" rx=".9"${i > l ? ' opacity=".25"' : ''}/>`).join('');
  return `<span class="how sig${l}" title="${T('Señal')}: ${SIG_LEVEL[l]}"><svg viewBox="0 0 15 14" width="15" aria-hidden="true">${bars}</svg>${Math.round(s.rssi)} dBm · ${dec(s.snr.toFixed(1))} dB</span>`;
}
const moving = (s) => (s.speed > 2) || s.track.length > 2;

// ------------------------------------------------------------------ mapa
const MY_TRAIL = '#c4007a';
const map = {
  m: null, markers: dict(), trails: dict(), meDot: null, sel: null,

  init() {
    if (typeof L === 'undefined') { $('#map').innerHTML = `<p class="empty">${T('No se pudo cargar el mapa (sin internet).')}</p>`; return; }
    this.m = L.map('map', { zoomControl: false, attributionControl: true }).setView([40.4, -3.7], 6);
    L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', { maxZoom: 18, attribution: '© OpenStreetMap' }).addTo(this.m);
    const trailsChip = $('#chipTrails'), movChip = $('#chipMoving');
    trailsChip.setAttribute('aria-pressed', store.prefs.trails);
    movChip.setAttribute('aria-pressed', store.prefs.moving);
    $('#optAge').value = String(store.prefs.age);
    trailsChip.addEventListener('click', () => { store.prefs.trails = !store.prefs.trails; trailsChip.setAttribute('aria-pressed', store.prefs.trails); store.save(); this.redraw(); });
    movChip.addEventListener('click', () => { store.prefs.moving = !store.prefs.moving; movChip.setAttribute('aria-pressed', store.prefs.moving); store.save(); this.redraw(); });
    $('#optAge').addEventListener('change', (e) => { store.prefs.age = +e.target.value; store.save(); this.redraw(); });
    $('#btnFit').addEventListener('click', () => this.fit());
    $('#btnMe').addEventListener('click', () => {
      const p = dev.myPos();
      if (p) this.m.setView([p.lat, p.lon], 13); else toast(T('Sin posición propia (GPS del equipo o del móvil)'));
    });
    this.m.on('click', () => this.closeSheet());
    $('#sheetClose').addEventListener('click', () => this.closeSheet());
    $('#sheetMsg').addEventListener('click', () => chat.openConv(this.sel));
    $('#sheetRaw').addEventListener('click', () => { $('#rawQ').value = this.sel; ui.show('raw'); });
    this.redraw();
  },

  visible(s) {
    const age = store.prefs.age * 1000;
    if (s.lat == null || (age && now() - s.last > age)) return false;
    if (store.prefs.moving && !s.me && !moving(s)) return false;
    return true;
  },

  icon(s) {
    const ic = iconOf(s) || 'dot';
    const cls = (now() - s.last > 3600e3 ? ' old' : '') + (s.me ? ' me' : '') + (ic === 'sos' ? ' sos' : '');
    const bg = ic === 'sos' ? '#b3261e' : color(s.call);
    return L.divIcon({
      className: '', iconSize: [30, 30], iconAnchor: [15, 15],
      html: `<div class="stn-icon${cls}" style="background:${bg}">${svg(ic)}</div>`,
    });
  },

  update(s) {
    if (!this.m) return;
    const show = this.visible(s);
    let mk = this.markers[s.call];
    if (!show) {
      if (mk) { mk.remove(); delete this.markers[s.call]; }
      this.trails[s.call]?.remove(); delete this.trails[s.call];
      return;
    }
    if (!mk) {
      mk = this.markers[s.call] = L.marker([s.lat, s.lon], { icon: this.icon(s), zIndexOffset: s.me ? 1000 : 0 }).addTo(this.m);
      mk.bindTooltip(esc(s.me ? T('Yo') + ' · ' + s.call : s.call), { permanent: true, direction: 'right', offset: [14, 0], className: 'stn-label' + (s.me ? ' me' : '') });
      mk.on('click', (e) => { L.DomEvent.stopPropagation(e); this.sheet(s.call); });
    } else {
      mk.setLatLng([s.lat, s.lon]);
      mk.setIcon(this.icon(s));
    }
    const age = store.prefs.age * 1000;
    const pts = s.track.filter((p) => !age || now() - p[2] < age).map((p) => [p[0], p[1]]);
    let tl = this.trails[s.call];
    if (store.prefs.trails && pts.length > 1) {
      if (tl) tl.eachLayer((l) => l.setLatLngs(pts));
      else {
        const line = (o) => L.polyline(pts, { lineJoin: 'round', interactive: false, ...o });
        tl = this.trails[s.call] = L.featureGroup([
          line({ color: '#fff', weight: s.me ? 9 : 7, opacity: .9 }),
          line({ color: s.me ? MY_TRAIL : color(s.call).replace('40%', '45%'), weight: s.me ? 5 : 4 }),
        ]).addTo(this.m);
        this.trails[dev.myCall()]?.bringToFront();
      }
    } else if (tl) { tl.remove(); delete this.trails[s.call]; }
  },

  drop(call) {
    this.markers[call]?.remove(); delete this.markers[call];
    this.trails[call]?.remove(); delete this.trails[call];
    if (this.sel === call) this.closeSheet();
    delete store.stations[call];
    heard.dirty();
    store.save();
  },

  // Ficha de la estación (abajo, como en la maqueta)
  sheet(call) {
    const s = store.stations[call];
    if (!s) return;
    this.sel = call;
    $('#sheetAvatar').innerHTML = avatar(call, 'sm');
    $('#sheetCall').textContent = s.me ? `${T('Yo')} · ${call}` : call;
    $('#sheetHow').innerHTML = s.me ? '' : howHeard(s);
    $('#sheetSub').textContent = [s.object ? T('objeto de {0}', s.by) : '', hace(s.last), s.me ? '' : viaTxt(s.via), repTxt(s)].filter(Boolean).join(' · ');
    const note = [s.comment, s.status && s.status !== s.comment ? s.status : ''].filter(Boolean).join(' · ');
    let wx = '';
    if (s.wx) {
      const w = s.wx, p = [];
      if (w.tempC != null) p.push(`${dec(w.tempC.toFixed(1))} °C`);
      if (w.hum != null) p.push(`${w.hum} %`);
      if (w.hPa != null) p.push(`${dec(w.hPa.toFixed(1))} hPa`);
      if (w.windKmh != null) p.push(T('viento {0}', `${Math.round(w.windKmh)} km/h ${DIRS[Math.round((w.windDir || 0) / 45) % 8]}`));
      wx = p.join(' · ');
    }
    $('#sheetNote').textContent = [note, wx].filter(Boolean).join(' — ');
    $('#sheetNote').hidden = !note && !wx;
    const tiles = [
      [T('Distancia'), distTxt(s) || '—'],
      s.speed > 1 ? [T('Velocidad'), `${Math.round(s.speed)} km/h`] : [T('Altitud'), s.alt != null ? `${Math.round(s.alt)} m` : '—'],
      !s.me && s.via && s.via !== 'IS' ? [T('Saltos'), hopsOf(s)] : [T('Señal'), s.me || s.via || s.snr == null ? '—' : SIG_LEVEL[sigLevel(s.snr)]],
      ['Locator', s.lat != null ? Aprs.locator(s.lat, s.lon) : '—'],
    ];
    $('#sheetTiles').innerHTML = tiles.map(([k, v]) => `<div class="tile"><span>${k}</span><b>${esc(v)}</b></div>`).join('');
    $('#sheetMsg').hidden = !!(s.me || s.object || /^SOS[0-9A-F]{3}$/.test(call));
    const ask = !s.me && !s.object && !/^SOS[0-9A-F]{3}$/.test(call) && link.connected() && link.chirp();
    $('#sheetAdm').hidden = !sec.isNode(call);
    $('#sheetTele').hidden = !tele.has(call);
    $('#sheetAsk').hidden = !ask;
    $('#sheet').hidden = false;
  },

  closeSheet() { this.sel = null; $('#sheet').hidden = true; },

  phone(p) {
    if (!this.m) return;
    if (!this.meDot) this.meDot = L.circleMarker([p.lat, p.lon], { radius: 7, color: '#fff', weight: 2, fillColor: '#1e88e5', fillOpacity: 1 }).addTo(this.m).bindTooltip(T('Móvil'));
    else this.meDot.setLatLng([p.lat, p.lon]);
  },

  redraw() {
    if (!this.m) return;
    for (const s of Object.values(store.stations)) this.update(s);
  },

  // La primera vez que se abre la pestaña con estaciones, encuadrarlas todas
  shown() {
    this.m.invalidateSize();
    if (!this._fitted && Object.keys(this.markers).length) { this._fitted = true; this.fit(); }
  },

  fit() {
    const ll = Object.values(this.markers).map((m) => m.getLatLng());
    if (ll.length === 1) this.m.setView(ll[0], 12);
    else if (ll.length) this.m.fitBounds(L.latLngBounds(ll), { padding: [50, 50], maxZoom: 14 });
  },

  focus(call) {
    const s = store.stations[call];
    if (!s || s.lat == null) return toast(T('Esa estación no ha mandado posición'));
    ui.show('map');
    this._fitted = true;  // no encuadrar todo encima de la que se ha pedido
    if (!this.visible(s)) {
      store.prefs.age = 0; store.prefs.moving = false;
      $('#optAge').value = '0'; $('#chipMoving').setAttribute('aria-pressed', false);
      this.redraw();
    }
    setTimeout(() => {
      this.m.invalidateSize();
      this.m.setView([s.lat, s.lon], Math.max(this.m.getZoom(), 13));
      this.sheet(call);
    }, 60);
  },
};

// ------------------------------------------------------------------ oídos
const heard = {
  _t: null,
  dirty() { clearTimeout(this._t); this._t = setTimeout(() => { if (ui.tab === 'heard') this.render(); }, 300); },
  render() {
    const q = $('#heardQ').value.trim().toUpperCase();
    const sort = store.prefs.sort;
    let list = Object.values(store.stations).filter((s) => !s.me && (!q || s.call.includes(q)));
    const d = (s) => distKm(s) ?? Infinity;
    const by = {
      last: (a, b) => b.last - a.last,
      dist: (a, b) => d(a) - d(b),
      // Primero las directas, por señal; luego las demás, por saltos (su RSSI es el del digi)
      rssi: (a, b) => {
        const x = hopsOf(a), y = hopsOf(b);
        return x !== y ? (x < y ? -1 : 1) : x ? b.last - a.last : (b.rssi ?? -999) - (a.rssi ?? -999);
      },
      call: (a, b) => a.call.localeCompare(b.call),
    };
    list.sort(by[sort]);
    $('#heardEmpty').hidden = list.length > 0;
    $('#heardList').innerHTML = list.slice(0, 300).map((s) => {
      const isSos = iconOf(s) === 'sos';
      const info = s.wx && s.wx.tempC != null ? `${dec(s.wx.tempC.toFixed(1))} °C${s.wx.hum != null ? ' · ' + s.wx.hum + ' %' : ''}${s.wx.hPa != null ? ' · ' + Math.round(s.wx.hPa) + ' hPa' : ''}`
        : s.comment || s.status || (s.lat == null ? T('sin posición') : '');
      return `<button class="stn${isSos ? ' sos' : ''}" data-call="${esc(s.call)}">
        ${avatar(s.call)}
        <span class="txt">
          <span class="ln"><b>${esc(s.call)}${isSos ? '<span class="tag">SOS</span>' : ''}</b><b class="t">${ago(s.last)}</b></span>
          <span class="ln"><span>${esc(info)}</span><span class="sub">${distTxt(s) || '—'}</span></span>
          <span class="ln sub"><span>${[s.n ? T('{0} paq.', s.n) : '', esc(repTxt(s)), s.via && s.via !== 'IS' && s.via !== 'digi' ? esc(s.via) : s.lat != null && !s.rep ? Aprs.locator(s.lat, s.lon) : ''].filter(Boolean).join(' · ')}</span>${howHeard(s)}</span>
        </span>
      </button>`;
    }).join('');
  },
  init() {
    $('#heardQ').addEventListener('input', () => this.render());
    const chips = $$('#heardSort .chip');
    const mark = () => chips.forEach((c) => c.setAttribute('aria-pressed', c.dataset.sort === store.prefs.sort));
    mark();
    $('#heardSort').addEventListener('click', (e) => {
      const c = e.target.closest('.chip');
      if (!c) return;
      store.prefs.sort = c.dataset.sort; store.save(); mark(); this.render();
    });
    $('#heardList').addEventListener('click', (e) => {
      const el = e.target.closest('.stn');
      if (!el) return;
      const s = store.stations[el.dataset.call];
      if (s.lat != null) map.focus(s.call); else chat.openConv(s.call);
    });
    setInterval(() => { if (ui.tab === 'heard') this.render(); }, 30000);
  },
};

// ------------------------------------------------------------------ raw
const raw = {
  paused: false,
  add(kind, text, meta = '', isSos = false) {
    store.raw.push({ t: now(), kind, text, meta, sos: isSos });
    if (store.raw.length > MAX_RAW) store.raw.splice(0, store.raw.length - MAX_RAW);
    store.save();
    if (ui.tab === 'raw' && !this.paused) this.render();
  },
  on(id) { return $(id).getAttribute('aria-pressed') === 'true'; },
  render() {
    const show = { rx: this.on('#rawRx'), tx: this.on('#rawTx'), log: this.on('#rawLog') };
    const q = $('#rawQ').value.trim().toUpperCase();
    const rows = [];
    for (let i = store.raw.length - 1; i >= 0 && rows.length < 300; i--) {
      const r = store.raw[i];
      if (!show[r.kind] || (q && !r.text.toUpperCase().includes(q))) continue;
      rows.push(`<div class="r ${r.kind}${r.sos ? ' sos' : ''}"><div class="h"><span>${new Date(r.t).toLocaleTimeString(LOC)}</span><span class="k">${r.kind.toUpperCase()}</span><span>${esc(r.meta)}</span></div>${esc(r.text)}${/:ADM .* SIG [\w-]{11,22}$/.test(r.text) ? `<span class="signed">${T('Firmada, sin cifrar')}</span>` : ''}</div>`);
    }
    $('#rawList').innerHTML = rows.join('') || `<p class="empty">${T('Nada que mostrar.')}</p>`;
  },
  init() {
    for (const id of ['#rawRx', '#rawTx', '#rawLog'])
      $(id).addEventListener('click', (e) => { e.currentTarget.setAttribute('aria-pressed', !this.on(id)); this.render(); });
    $('#rawQ').addEventListener('input', () => this.render());
    $('#btnRawPause').addEventListener('click', (e) => {
      this.paused = !this.paused;
      const b = e.currentTarget;
      b.setAttribute('aria-label', this.paused ? T('Seguir') : T('Pausar'));
      b.innerHTML = this.paused ? '<svg viewBox="0 0 24 24"><path d="M7 4l12 8-12 8z"/></svg>' : '<svg viewBox="0 0 24 24"><path d="M9 5v14M15 5v14"/></svg>';
      if (!this.paused) this.render();
    });
    $('#btnRawClear').addEventListener('click', () => { store.raw = []; store.save(); this.render(); });
  },
};

// ------------------------------------------------------------------ config
const PRESETS = {
  eu: { freq: 433.775, bw: 125, sf: 12, cr: 5 },
  pl: { freq: 434.855, bw: 125, sf: 9, cr: 7 },
  uk: { freq: 439.9125, bw: 125, sf: 12, cr: 5 },
};
const SYMBOLS = [
  ['/[', 'Persona'], ['/>', 'Coche'], ['/k', 'Pickup'], ['/b', 'Bicicleta'], ['/<', 'Moto'], ['/j', 'Jeep / 4x4'],
  ['/R', 'Autocaravana'], ['/s', 'Barco'], ['/Y', 'Velero'], ["/'", 'Avioneta'], ['/O', 'Globo'], ['/v', 'Furgón'],
  ['/u', 'Camión'], ['/-', 'Casa'], ['/_', 'Estación meteo'], ['L#', 'Digi LoRa'], ['/#', 'Digipeater'],
  ['/r', 'Repetidor'], ['/y', 'Yagi'],
];
const cfg = {
  el: $('#cfgForm'),
  mode: 'tracker',
  input(n) { return this.el.querySelector(`[name="${n}"]`); },

  callOk() {
    const c = this.input('callsign').value.trim().toUpperCase();
    return /^[A-Z0-9]{3,6}$/.test(c) && /\d/.test(c) && /[A-Z]/.test(c) && !/^N[O0]CALL$/.test(c);
  },

  setMode(m) {
    if (m !== 'rx' && !this.callOk()) m = 'rx';
    this.mode = m;
    for (const b of $$('#modeSeg button')) {
      b.setAttribute('aria-pressed', b.dataset.mode === m);
      b.disabled = b.dataset.mode !== 'rx' && !this.callOk();
    }
  },

  // Respuesta del equipo a «Baliza ahora»
  beaconDone(ok) {
    clearTimeout(this._bw);
    clearTimeout(this._bt);
    this._bw = 0;
    const h = $('#btnHBeacon'), reset = () => { h.classList.remove('sent'); $('span', h).textContent = T('Baliza'); };
    if (!ok) return reset();
    h.classList.add('sent');
    $('span', h).textContent = T('Enviada');
    this._bt = setTimeout(reset, 2500);
  },

  init() {
    const ssid = this.input('ssid');
    const help = { 5: T('otras redes'), 7: T('portátil'), 9: T('coche'), 10: T('internet/digi'), 13: T('meteo'), 14: T('camión') };
    for (let i = 0; i <= 15; i++) ssid.add(new Option(`-${i} ${help[i] || ''}`, i));
    for (const [v, n] of SYMBOLS) this.input('symbol').add(new Option(`${T(n)} (${v})`, v));
    const pw = this.input('power');
    pw.addEventListener('input', () => ($('#pwrOut').textContent = pw.value + ' dBm'));
    $('#modeSeg').addEventListener('click', (e) => { const b = e.target.closest('button'); if (b && !b.disabled) this.setMode(b.dataset.mode); });
    this.input('callsign').addEventListener('input', () => this.setMode(this.mode));
    this.el.addEventListener('submit', (e) => { e.preventDefault(); this.save(); });
    this.el.classList.add('disabled');
    // Con otros firmwares los botones siguen pulsables para explicar por qué no hacen nada.
    // El de la cabecera (siempre a mano) y el grande de Config hacen lo mismo.
    const beacon = async () => {
      if (!link.chirp()) {  // otro firmware: la monta la app
        if (await tnc.beacon()) this.beaconDone(true);
        return;
      }
      // «Enviada» solo cuando el equipo lo confirma: a SF12 tarda unos segundos
      if (this._bw) return;
      this._bw = setTimeout(() => { this.beaconDone(false); toast(T('Baliza no enviada: {0}', T('el equipo no contesta')), true); }, 15000);
      $('span', $('#btnHBeacon')).textContent = T('Enviando…');
      if (!(await link.send({ cmd: 'beacon' })) && this._bw) {
        this.beaconDone(false);
        toast(T('Baliza no enviada'), true);
      }
    };
    $('#btnBeacon').addEventListener('click', beacon);
    $('#btnHBeacon').addEventListener('click', beacon);
    $('#btnReboot').addEventListener('click', () => {
      if (!link.chirp()) return toast(NO_COMPAT, true);
      if (confirm(T('¿Reiniciar el equipo?'))) link.send({ cmd: 'reboot' });
    });
  },

  limits() {
    const b = dev.hello?.bands?.sub;
    const pw = this.input('power');
    if (b) { pw.min = b.min; pw.max = b.max; }
    $('#pwrOut').textContent = pw.value + ' dBm';
  },

  fill(c) {
    this.el.classList.remove('disabled');
    $('#cfgNeed').hidden = true;
    $('#btnSave').disabled = false;
    this.input('callsign').value = c.callsign || '';
    this.input('ssid').value = c.ssid || 0;
    const sec = c.mode === 'digi' ? c.digi : c.tracker;
    this.input('comment').value = sec.comment || '';
    const sym = sec.table + sec.symbol, ss = this.input('symbol');
    if (![...ss.options].some((o) => o.value === sym)) ss.add(new Option(`${T('Otro')} (${sym})`, sym));
    ss.value = sym;
    const ps = this.input('path');
    if (![...ps.options].some((o) => o.value === c.path)) ps.add(new Option(c.path, c.path));
    ps.value = c.path;
    this.input('smart').checked = !!c.tracker.smart;
    this.input('interval').value = c.tracker.interval;
    const r = c.radio;
    const pre = Object.entries(PRESETS).find(([, p]) => Math.abs(p.freq - r.freq) < 1e-4 && p.bw === r.bw && p.sf === r.sf && p.cr === r.cr);
    this.input('preset').value = pre ? pre[0] : 'custom';
    this.input('power').value = r.power;
    $('#pwrOut').textContent = r.power + ' dBm';
    this.input('kiss').checked = !!c.ble?.kiss;
    this._kiss = !!c.ble?.kiss;
    this.setMode(c.tx ? c.mode : 'rx');
  },

  async save() {
    const call = this.input('callsign').value.trim().toUpperCase();
    const mode = this.mode;
    if (mode !== 'rx' && !this.callOk()) return toast(T('Pon un indicativo válido para transmitir'), true);
    const sym = this.input('symbol').value;
    const sec = { comment: this.input('comment').value, table: sym[0], symbol: sym[1] };
    const out = {
      callsign: call, ssid: +this.input('ssid').value, path: this.input('path').value, tx: mode !== 'rx',
      tracker: { smart: this.input('smart').checked, interval: +this.input('interval').value || 600 },
      radio: { power: +this.input('power').value },
      ble: { kiss: this.input('kiss').checked },
    };
    if (mode !== 'rx') out.mode = mode;
    Object.assign(mode === 'digi' ? (out.digi = {}) : out.tracker, sec);
    const pre = PRESETS[this.input('preset').value];
    if (pre) Object.assign(out.radio, pre);
    this._ok = out.ble.kiss !== this._kiss ? T('Guardado. El cambio de KISS se aplica al reiniciar el equipo.') : T('Guardado en el equipo');
    clearTimeout(this._st);
    if (!(await link.send({ cmd: 'set', config: out }))) { this._ok = ''; return toast(T('No se pudo enviar al equipo'), true); }
    if (this._ok) this._st = setTimeout(() => { if (this._ok) { this._ok = ''; toast(T('El equipo no ha confirmado que lo haya guardado: compruébalo'), true); } }, 8000);
  },
  // «Guardado» lo dice el equipo: la 0.3.0 con «saved» y las de antes al devolver la configuración
  saved(ok) {
    clearTimeout(this._st);
    if (ok && this._ok) toast(this._ok);
    this._ok = '';
  },
};

// ------------------------------------------------------------------ interfaz
const ui = {
  tab: 'chat',
  show(tab) {
    this.tab = tab;
    page.close();
    for (const b of $$('#tabs button')) b.classList.toggle('on', b.dataset.tab === tab);
    for (const s of $$('.tab')) s.hidden = s.id !== 'tab-' + tab;
    if (tab === 'map' && map.m) setTimeout(() => map.shown(), 30);
    if (tab === 'heard') heard.render();
    if (tab === 'raw') raw.render();
    if (tab === 'chat' && chat.open) { store.read[chat.open] = now(); store.save(); chat.render(); }
    history.replaceState(null, '', '#' + tab);
  },

  conn(state, txt) {
    const b = $('#btnConn');
    b.className = 'conn ' + state;
    $('#connTxt').textContent = txt || (state === 'on' ? T('Conectado') : T('Conectar'));
    for (const id of ['#btnBeacon', '#btnReboot', '#btnHBeacon']) $(id).disabled = state !== 'on';
    if (state !== 'on') { $('#btnSave').disabled = true; cfg.el.classList.add('disabled'); }
    this.compat(state === 'on' && !link.chirp());
    sec.line();
    this.devLine();
  },

  // Conectado a otro firmware: lo que solo sabe hacer Chirptenna se marca «no compatible»
  compat(other) {
    const lbl = other ? link.label() : '';
    $('#btnHBeacon').title = other ? T('Baliza ahora (la monta la app)') : T('Baliza ahora');
    $('#btnReboot').classList.toggle('nc', other);
    $('#beaconSub').textContent = other ? T('La monta la app: tu indicativo, la posición del equipo o del móvil y el símbolo de Config → Conexión') : T('Envía tu posición ahora mismo');
    const nc = $('#statusNc');
    nc.hidden = !other;
    if (other) {
      nc.innerHTML = `<b>${NO_COMPAT}</b>` + T('Conectada a <b>{0}</b>: la app recibe y envía paquetes (chat, mapa, oídos, raw, SOS), y la baliza la monta la app, pero el estado, el reinicio y la configuración solo funcionan con Chirptenna. Cámbialos desde la web o el menú del propio equipo.', esc(lbl));
      $('#tiles').innerHTML = '';
      $('#cfgNeed').hidden = false;
      $('#cfgNeed').textContent = NO_COMPAT + ': ' + T('configúralo desde su propia web o su menú.');
    } else if (!dev.status) {
      $('#tiles').innerHTML = `<p class="muted">${T('Conecta el equipo para ver su estado.')}</p>`;
      $('#cfgNeed').textContent = T('Conecta el equipo para cambiar su configuración.');
    }
  },

  devLine() {
    const h = dev.hello, on = link.connected(), b = dev.status?.battery;
    if (on && !link.chirp()) {
      $('#devCall').textContent = tnc.call() || link.name || T('Equipo');
      $('#devLine').textContent = link.label();
      return;
    }
    $('#devCall').textContent = on && dev.myCall() ? dev.myCall() : 'Chirptenna';
    const parts = on && h ? [h.board, h.version] : [on ? T('Conectado') : T('Sin conectar')];
    if (on && b && b.pct >= 0) parts.push(T('batería {0} %', b.pct));
    $('#devLine').textContent = parts.join(' · ');
  },

  status(s) {
    const b = s.battery, g = s.gps, c = s.counters;
    const up = s.uptime >= 3600 ? `${Math.floor(s.uptime / 3600)} h ${Math.floor((s.uptime % 3600) / 60)} min` : `${Math.floor(s.uptime / 60)} min`;
    const tiles = [
      [T('Batería'), b.pct >= 0 ? `${b.pct} %` : '—'], ['GPS', !g.on ? T('apagado') : g.fix ? `${g.sats} sat` : `${T('busca')} (${g.sats})`],
      [T('Canal 1 h'), s.air ? `${dec(s.air.ch.toFixed(1))} %` : '—'], ['RX / TX', `${c.rx} / ${c.tx}`],
      ['Digi', c.digi], [T('En marcha'), up],
    ];
    $('#tiles').innerHTML = tiles.map(([k, v]) => `<div class="tile"><span>${k}</span><b>${esc(v)}</b></div>`).join('');
    this.devLine();
  },
};

let toastT = null;
function toast(msg, bad) {
  const t = $('#toast');
  t.textContent = msg;
  t.className = 'toast' + (bad ? ' bad' : '');
  t.hidden = false;
  clearTimeout(toastT);
  toastT = setTimeout(() => (t.hidden = true), Math.max(3500, msg.length * 60));
}

function notify(title, body, tag, urgent, extra) {
  if (!store.prefs.notify && !(urgent && NATIVE)) return;  // en el APK el SOS avisa siempre
  if (document.visibilityState === 'visible' && !urgent) return;
  if (NATIVE) return native.notify(title, body, tag, urgent, extra);
  if (!('Notification' in window) || Notification.permission !== 'granted') return;
  const opts = { body, icon: '../img/icono-192.png', tag, requireInteraction: !!urgent, vibrate: urgent ? [600, 200, 600, 200, 600] : undefined };
  navigator.serviceWorker?.getRegistration().then((r) => {
    if (r) r.showNotification(title, opts);
    else new Notification(title, opts);
  });
}

// ------------------------------------------------------------------ arranque
function init() {
  store.load();
  // Las colas viejas se recortan al abrir
  for (const s of Object.values(store.stations)) {
    s.track = (s.track || []).filter((p) => now() - p[2] < TRACK_KEEP_MS);
    if (now() - s.last > 7 * 86400e3) delete store.stations[s.call];
  }
  for (const c of Object.keys(store.sos)) if (now() - store.sos[c].t > 7 * 86400e3) delete store.sos[c];
  // Cada parte por su lado: si una falla, las demás (y sobre todo el SOS) funcionan
  for (const x of [sos, page, chat, heard, raw, cfg, map]) try { x.init(); } catch (e) { console.error('arranque', e); }
  // En el APK el permiso de ubicación se pide con la primera baliza que la necesita, no al abrir
  if (!NATIVE || store.prefs.phoneGeo) phone.watch();
  $('#tabs').addEventListener('click', (e) => { const b = e.target.closest('button'); if (b) ui.show(b.dataset.tab); });
  $('#btnConn').addEventListener('click', () => {
    if (link.connected() || link.wanted) { if (confirm(T('¿Desconectar el equipo?'))) link.disconnect(); }
    else link.connect();
  });
  const n = $('#optNotify'), a = $('#optAuto'), si = $('#optSiren');
  n.checked = store.prefs.notify && (NATIVE || ('Notification' in window && Notification.permission === 'granted'));
  a.checked = store.prefs.auto;
  si.checked = store.prefs.siren;
  n.addEventListener('change', async () => {
    if (n.checked && NATIVE) n.checked = await native.permission();
    else if (n.checked && 'Notification' in window) n.checked = (await Notification.requestPermission()) === 'granted';
    store.prefs.notify = n.checked; store.save();
  });
  a.addEventListener('change', () => { store.prefs.auto = a.checked; store.save(); });
  si.addEventListener('change', () => { store.prefs.siren = si.checked; store.save(); if (si.checked) sos.unlockAudio(); });
  $('#btnSec').addEventListener('click', () => page.open(secView));
  $('#sheetAdm').addEventListener('click', () => page.open(admView(map.sel)));
  $('#sheetTele').addEventListener('click', () => page.open(teleView(map.sel)));
  $('#sheetAsk').addEventListener('click', () => adm.ask(map.sel, 'status'));
  $('#btnExport').addEventListener('click', () => {
    const blob = new Blob([JSON.stringify({ app: APP_VERSION, msgs: store.msgs, stations: store.stations, sos: store.sos, telem: store.telem }, null, 1)], { type: 'application/json' });
    const a2 = document.createElement('a');
    a2.href = URL.createObjectURL(blob);
    a2.download = `chirptenna-app-${new Date().toISOString().slice(0, 10)}.json`;
    a2.click();
  });
  $('#btnWipe').addEventListener('click', () => {
    if (!confirm(T('¿Borrar mensajes, estaciones, colas, SOS y paquetes guardados en este móvil? No se puede deshacer.'))) return;
    for (const k of ['msgs', 'stations', 'raw', 'read', 'sos', 'telem']) localStorage.removeItem('ca.' + k);
    location.reload();
  });
  $('#appVer').textContent = NATIVE
    ? T('App {0} para Android. Mientras está conectada sigue escuchando con la pantalla apagada (aviso fijo «Chirptenna APRS»).', APP_VERSION)
    : T('App {0} · funciona en Chrome para Android (Web Bluetooth). Menú ⋮ → «Instalar aplicación» para tenerla como una app más.', APP_VERSION);
  // Al cambiar de idioma i18n.js recarga la app: antes se guarda todo y se suelta el equipo
  $('#langSel').addEventListener('change', () => { store.flush(); if (link.connected() || link.wanted) link.disconnect(); });
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible' && auto.up) auto.sync();  // el servicio, con su tipo
    if (document.visibilityState === 'visible' && ui.tab === 'chat' && chat.open) { store.read[chat.open] = now(); store.save(); chat.render(); }
  });
  document.addEventListener('pointerdown', () => sos.unlockAudio(), { once: true });
  chat.render();
  ui.conn('off');
  const start = location.hash.slice(1);
  ui.show(['chat', 'map', 'heard', 'raw', 'cfg'].includes(start) ? start : 'chat');
  if (NATIVE) {
    // En el APK la web va dentro: sin service worker; «Más ajustes» abre la web de configuración
    $('#btnMore').href = 'https://sqtactical.github.io/Chirptenna-APRS/?lang=' + I18N.lang;
    native.init().then(() => link.resume());
  } else {
    if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => {});
    link.resume();  // solo hace algo por WiFi desde http (la web local del equipo, por ejemplo)
  }
  conn.init();
}

// ------------------------------------------------------------------ Config → Conexión
// Equipos que se anuncian en la red WiFi (mDNS), para no escribir la IP. Solo en el APK.
const lan = {
  found: new Map(), busy: false,
  available: () => NATIVE && !!window.ChirpNative?.LanFind,
  init() {
    $('#lanBox').hidden = !this.available();
    $('#btnLan').addEventListener('click', () => this.search());
    $('#lanList').addEventListener('click', (e) => { const b = e.target.closest('button'); if (b) this.pick(this.found.get(b.dataset.host)); });
  },
  async search() {
    if (this.busy) return;
    this.busy = true;
    this.found.clear();
    this.render();
    try {
      await localNet();
      const F = ChirpNative.LanFind;
      this.lst ??= await F.addListener('found', (d) => this.add(d));
      await F.find({ ms: 8000 });
    } catch (e) { toast(T('No se pudo buscar: {0}', errTxt(e)), true); } finally { this.busy = false; this.render(); }
  },
  add(d) {
    if (!d?.host || !d.port) return;
    const chirp = /^_chirptenna\b/.test(d.type);
    // Un Chirptenna ESP32 anuncia también su KISS: se queda la conexión completa
    if (this.found.get(d.host)?.chirp && !chirp) return;
    this.found.set(d.host, { host: d.host, port: +d.port, name: d.name || d.host, chirp });
    this.render();
  },
  pick(d) {
    if (!d) return;
    if (link.connected() || link.wanted) link.disconnect();
    Object.assign(store.prefs, { via: 'wifi', wifiKind: d.chirp ? 'chirp' : 'tcp', wifiHost: d.chirp && d.port !== 81 ? `${d.host}:${d.port}` : d.host });
    if (!d.chirp) Object.assign(store.prefs, { tcpPort: d.port, tcpProto: 'kiss' });  // los TNC solo se anuncian si hablan KISS
    store.save();
    $('#wifiHost').value = store.prefs.wifiHost;
    $('#wifiKey').value = wifiKeys.get(store.prefs.wifiHost);
    $('#tcpPort').value = store.prefs.tcpPort || 8001;
    $('#tcpProto').value = store.prefs.tcpProto || 'kiss';
    conn.render();
    this.render();
    toast(d.chirp && !wifiKeys.get(store.prefs.wifiHost) ? T('Elegido {0}. Pon su clave y pulsa Conectar.', d.name) : T('Elegido {0}. Pulsa Conectar.', d.name));
  },
  render() {
    $('#btnLan').disabled = this.busy;
    $('#btnLan').textContent = this.busy ? T('Buscando…') : T('Buscar en la red');
    const l = [...this.found.values()];
    $('#lanList').innerHTML = l.map((d) => `<button type="button" data-host="${esc(d.host)}"><b>${esc(d.name)}</b><small>${esc(d.host)}:${d.port} · ${d.chirp ? 'Chirptenna' : 'TNC KISS'}</small></button>`).join('')
      || (this.busy ? '' : this.asked ? `<p class="muted small">${T('No ha contestado ningún equipo. Los TNC solo se anuncian con el servidor activado y en KISS; si no aparece, pon su IP.')}</p>` : '');
    this.asked = this.asked || this.busy;
  },
};

const conn = {
  init() {
    const host = $('#wifiHost'), key = $('#wifiKey'), tc = $('#tncCall'), tp = $('#tncPath');
    tc.value = store.prefs.tncCall || '';
    tp.value = store.prefs.tncPath ?? 'WIDE1-1';
    tc.addEventListener('change', () => {
      const v = tc.value.trim().toUpperCase();
      if (v && !/^[A-Z0-9]{3,6}(-\d{1,2})?$/.test(v)) { toast(T('Indicativo no válido (EA1ABC o EA1ABC-7)'), true); tc.value = store.prefs.tncCall || ''; return; }
      tc.value = store.prefs.tncCall = v;
      store.save();
      ui.devLine();
      chat.render();
      auto.sync();
    });
    tp.addEventListener('change', () => { store.prefs.tncPath = tp.value; store.save(); });
    const ts = $('#tncSym'), tm = $('#tncCmt');
    ts.value = store.prefs.tncSym || '/[';
    tm.value = store.prefs.tncCmt || '';
    ts.addEventListener('change', () => { store.prefs.tncSym = ts.value; store.save(); });
    tm.addEventListener('change', () => { tm.value = store.prefs.tncCmt = tm.value.replace(/[|~]/g, '').trim(); store.save(); });
    const ps = $('#tncPos');
    ps.value = store.prefs.tncPos || 'auto';
    ps.addEventListener('change', () => { store.prefs.tncPos = ps.value; store.save(); autoSet(); });
    const at = $('#tncAuto');
    at.value = auto.mode();
    const autoSet = async () => {
      // El permiso se pide aquí, con el usuario delante; al conectar solo se mira
      if (NATIVE && auto.mode() && store.prefs.tncPos !== 'dev') await ChirpNative.PhoneGps.permission().catch(() => {});
      auto.sync();
    };
    at.addEventListener('change', () => { store.prefs.tncAuto = at.value; store.save(); autoSet(); });
    const da = $('#tncDevAck');
    da.checked = !!store.prefs.tncDevAck;
    da.addEventListener('change', () => { store.prefs.tncDevAck = da.checked; store.save(); });
    const port = $('#tcpPort'), fmt = $('#tcpProto');
    port.value = store.prefs.tcpPort || 8001;
    fmt.value = store.prefs.tcpProto || 'kiss';
    port.addEventListener('change', () => { store.prefs.tcpPort = +port.value || 8001; port.value = store.prefs.tcpPort; store.save(); });
    fmt.addEventListener('change', () => { store.prefs.tcpProto = fmt.value; store.save(); });
    $('#kindSeg').addEventListener('click', (e) => {
      const b = e.target.closest('button');
      if (!b || b.dataset.kind === (store.prefs.wifiKind || 'chirp')) return;
      if (link.connected() || link.wanted) link.disconnect();
      store.prefs.wifiKind = b.dataset.kind;
      store.save();
      this.render();
    });
    host.value = store.prefs.wifiHost || '';
    key.value = wifiKeys.get(store.prefs.wifiHost);
    host.addEventListener('change', () => { store.prefs.wifiHost = host.value.trim(); key.value = wifiKeys.get(host.value); store.save(); });
    key.addEventListener('change', () => wifiKeys.set(store.prefs.wifiHost, key.value.trim()));
    lan.init();
    auto.render();
    $('#viaSeg').addEventListener('click', (e) => {
      const b = e.target.closest('button');
      if (!b || b.dataset.via === (store.prefs.via || 'ble')) return;
      if (link.connected() || link.wanted) link.disconnect();
      store.prefs.via = b.dataset.via;
      store.save();
      this.render();
    });
    this.render();
  },
  render() {
    const via = store.prefs.via || 'ble';
    for (const b of $$('#viaSeg button')) b.setAttribute('aria-pressed', b.dataset.via === via);
    const tcp = store.prefs.wifiKind === 'tcp';
    $('#wifiBox').hidden = via !== 'wifi';
    $('#tncBox').hidden = via === 'wifi' && !tcp;
    for (const b of $$('#kindSeg button')) b.setAttribute('aria-pressed', b.dataset.kind === (tcp ? 'tcp' : 'chirp'));
    $('#keyLbl').hidden = tcp;
    $('#tcpLbl').hidden = !tcp;
    const ip = store.prefs.wifiSeen;
    $('#wifiHint').textContent = tcp
      ? (!tcpSock.available() ? T('El TNC por TCP solo funciona en la app para Android.')
        : T('Para iGates de CA2RXU o APRS LoRa+, el tracker APRS LoRa+ o el KISS por TCP de Chirptenna en ESP32: activa su servidor TNC (puerto 8001) y elige el mismo formato. Usa un SSID distinto del suyo: el iGate no transmite lo que lleva su propio indicativo.'))
      : !wifiWs.available()
      ? T('Por WiFi solo funciona en la app para Android: el navegador no deja que una web https abra conexiones sin cifrar a tu red.')
      : T('Solo equipos ESP32, en la misma red WiFi que el móvil y con la API HTTP activada (web → Red). La clave la crea el equipo: conéctate una vez por Bluetooth y la app la apunta sola, o mírala en la web por USB. La IP sale en la pantalla del equipo y en la web.') + (ip ? ' ' + T('Última IP vista del equipo: {0}.', ip) : '');
  },
  // Conectado por Bluetooth: si el equipo está en una WiFi, se apunta su IP para la próxima
  seen(m) {
    const w = m?.net?.wifi, ip = w?.up && w.ip;
    if (!ip || ip === store.prefs.wifiSeen) return;
    store.prefs.wifiSeen = ip;
    if (!store.prefs.wifiHost) { store.prefs.wifiHost = ip; $('#wifiHost').value = ip; $('#wifiKey').value = wifiKeys.get(ip); }
    store.save();
    this.render();
  },
};

init();
