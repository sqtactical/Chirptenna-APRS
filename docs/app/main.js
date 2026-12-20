// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// App de Chirptenna APRS (PWA para Android): chat, mapa con colas, oídos, raw y config.
// Habla con el equipo por Bluetooth (Nordic UART) con el mismo protocolo JSON que la web:
// ver src/comms.h.
'use strict';

const APP_VERSION = '0.3.0';
const $ = (s, el = document) => el.querySelector(s);
const $$ = (s, el = document) => [...el.querySelectorAll(s)];
const esc = (s) => String(s ?? '').replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const now = () => Date.now();

const NUS = {
  service: '6e400001-b5a3-f393-e0a9-e50e24dcca9e',
  rx: '6e400002-b5a3-f393-e0a9-e50e24dcca9e',  // app -> equipo
  tx: '6e400003-b5a3-f393-e0a9-e50e24dcca9e',  // equipo -> app (notificaciones)
};
const TOCALL = 'APZCHT';
const MAX_RAW = 500, MAX_TRACK = 400, TRACK_KEEP_MS = 48 * 3600e3;
// El firmware reenvía a los 30, 60 y 120 s y espera 4 min más: sin acuse en 9 min, no llegó
const ACK_TIMEOUT_MS = 9 * 60e3;
// Canal general: boletines APRS (BLN0). No llevan acuse y los ve todo el que esté al alcance.
const GENERAL = '#GENERAL', BLN = 'BLN0';
// El mismo SOS vuelve a avisar si ya lo diste por visto hace más de 10 min (como el firmware)
const SOS_REALERT_MS = 10 * 60e3, SOS_BAR_MS = 30 * 60e3;
const QUICK_DEFAULT = ['QRV', 'Recibido', '73', 'Llego en 10 min', 'Me copias?'];

// ------------------------------------------------------------------ datos guardados
const KEYS = ['msgs', 'stations', 'raw', 'read', 'prefs', 'sos'];
const store = {
  msgs: [],        // { k, peer, from?, dir:'in'|'out', text, t, id, state, via, tries, sentT }
  stations: {},    // call -> { call, lat, lon, table, sym, comment, last, first, rssi, snr, n, via, course, speed, alt, wx, track:[[lat,lon,t]] }
  raw: [],         // { t, kind, text, meta, sos }
  read: {},        // peer -> último mensaje leído (t)
  sos: {},         // call -> { call, t, first, n, lat, lon, rssi, snr, via, comment, ackT }
  prefs: { notify: false, auto: true, trails: true, age: 86400, moving: false, siren: true, sort: 'last' },
  load() {
    for (const k of KEYS) {
      try { const v = JSON.parse(localStorage.getItem('ca.' + k)); if (v) this[k] = k === 'prefs' ? { ...this.prefs, ...v } : v; } catch {}
    }
  },
  _t: null,
  save() {
    clearTimeout(this._t);
    this._t = setTimeout(() => {
      for (const k of KEYS) {
        try { localStorage.setItem('ca.' + k, JSON.stringify(this[k])); } catch (e) { console.warn('guardar', k, e); }
      }
    }, 800);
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

const webBle = {
  dev: null, rxChar: null,
  available: () => 'bluetooth' in navigator,
  async pick() {
    return navigator.bluetooth.requestDevice({
      filters: [{ namePrefix: 'Chirptenna' }, { services: [NUS.service] }], optionalServices: [NUS.service],
    });
  },
  async open(d, onData, onDrop) {
    if (this.dev !== d) { this.dev = d; d.addEventListener('gattserverdisconnected', () => onDrop()); }
    const gatt = await d.gatt.connect();
    const svc = await gatt.getPrimaryService(NUS.service);
    this.rxChar = await svc.getCharacteristic(NUS.rx);
    const tx = await svc.getCharacteristic(NUS.tx);
    tx.addEventListener('characteristicvaluechanged', (e) => onData(e.target.value));
    await tx.startNotifications();
    return 20;  // Web Bluetooth no dice la MTU: trozos de 20 bytes, la mínima
  },
  write(chunk) { return this.rxChar.writeValueWithoutResponse(chunk); },
  connected() { return !!this.dev?.gatt?.connected && !!this.rxChar; },
  close() { this.dev?.gatt?.disconnect(); },
};

const nativeBle = {
  id: null, up: false, inited: false,
  available: () => true,
  async init() {
    if (this.inited) return;
    await ChirpNative.BleClient.initialize({ androidNeverForLocation: true });
    this.inited = true;
  },
  async pick() {
    await this.init();
    if (!(await ChirpNative.BleClient.isEnabled())) await ChirpNative.BleClient.requestEnable().catch(() => {});
    const d = await ChirpNative.BleClient.requestDevice({ namePrefix: 'Chirptenna', optionalServices: [NUS.service] });
    return { id: d.deviceId, name: d.name };
  },
  async open(d, onData, onDrop) {
    await this.init();
    const B = ChirpNative.BleClient;
    this.id = d.id;
    await B.connect(d.id, () => { this.up = false; onDrop(); }, { timeout: 15000 });
    this.up = true;
    await B.startNotifications(d.id, NUS.service, NUS.tx, (v) => onData(v));
    const mtu = await B.getMtu(d.id).catch(() => 23);
    return Math.max(20, Math.min(180, mtu - 3));
  },
  write(chunk) { return ChirpNative.BleClient.writeWithoutResponse(this.id, NUS.service, NUS.rx, new DataView(chunk.buffer, chunk.byteOffset, chunk.byteLength)); },
  connected() { return this.up; },
  close() { this.up = false; if (this.id) ChirpNative.BleClient.disconnect(this.id).catch(() => {}); },
};

// WiFi (solo ESP32): el mismo protocolo JSON por WebSocket, ws://<ip>:81/. Un navegador no
// deja abrirlo desde una web https (contenido mixto), así que en la práctica es para el APK.
const wifiWs = {
  ws: null,
  available: () => NATIVE || location.protocol === 'http:',
  async pick() {
    const host = (store.prefs.wifiHost || '').trim();
    if (!host) throw new Error('pon la IP del equipo en Config → Conexión');
    return { host, key: store.prefs.wifiKey || '' };
  },
  open(d, onData, onDrop) {
    return new Promise((resolve, reject) => {
      const h = d.host.replace(/^wss?:\/\//, '').replace(/\/.*$/, '');
      const url = `ws://${/:\d+$/.test(h) ? h : h + ':81'}/${d.key ? '?key=' + encodeURIComponent(d.key) : ''}`;
      let ws, opened = false;
      try { ws = new WebSocket(url); } catch (e) { return reject(e); }
      ws.binaryType = 'arraybuffer';
      const tm = setTimeout(() => { if (!opened) ws.close(); }, 8000);
      ws.onopen = () => { opened = true; clearTimeout(tm); this.ws = ws; resolve(4096); };
      ws.onmessage = (e) => onData(typeof e.data === 'string' ? new TextEncoder().encode(e.data) : new Uint8Array(e.data));
      ws.onclose = () => {
        clearTimeout(tm);
        if (this.ws === ws) this.ws = null;
        if (opened) onDrop();
        else reject(new Error(`sin respuesta de ${h} (¿misma red WiFi, API HTTP activada, clave?)`));
      };
      ws.onerror = () => {};
    });
  },
  write(chunk) { this.ws.send(chunk); },
  connected() { return this.ws?.readyState === 1; },
  close() { const w = this.ws; this.ws = null; w?.close(); },
};

const link = {
  t: NATIVE ? nativeBle : webBle, dev: null, chunk: 20, enc: new TextEncoder(), wanted: false, writing: Promise.resolve(),

  // Bluetooth o WiFi, según Config → Conexión
  useVia() { this.t = store.prefs.via === 'wifi' ? wifiWs : NATIVE ? nativeBle : webBle; },

  async connect() {
    this.useVia();
    if (!this.t.available()) {
      return toast(this.t === wifiWs
        ? 'Por WiFi solo funciona en la app para Android: el navegador no deja abrir ws:// desde una web https.'
        : 'Este navegador no tiene Web Bluetooth. Usa Chrome en Android (o en el ordenador), o la app para Android.', true);
    }
    sos.unlockAudio();  // el sonido del SOS necesita un toque previo del usuario
    try {
      this.dev = await this.t.pick();
    } catch (e) {
      if (e.name !== 'NotFoundError' && !/cancel/i.test(e.message || '')) toast('No se pudo conectar: ' + e.message, true);
      return;
    }
    if (NATIVE && this.t === nativeBle) { store.prefs.lastDev = this.dev; store.save(); }
    this.wanted = true;
    this.everUp = false;  // si la primera conexión falla se avisa en vez de reintentar
    await this.open();
  },

  // En el APK (o por WiFi) se vuelve a conectar sola al último equipo al abrirla
  resume() {
    if (!store.prefs.auto) return;
    this.useVia();
    if (this.t === wifiWs) {
      if (!this.t.available() || !store.prefs.wifiHost) return;
      this.dev = { host: store.prefs.wifiHost, key: store.prefs.wifiKey || '' };
    } else if (NATIVE && store.prefs.lastDev?.id) this.dev = store.prefs.lastDev;
    else return;
    this.wanted = true;
    this.everUp = true;  // al abrir la app el equipo puede estar apagado: reintenta sin avisar
    this.open();
  },

  async open() {
    ui.conn('busy', 'Conectando…');
    const dec = new TextDecoder();
    let buf = '';
    try {
      this.chunk = await this.t.open(this.dev, (v) => {
        buf += dec.decode(v, { stream: true });
        let i;
        while ((i = buf.indexOf('\n')) >= 0) { dev.onLine(buf.slice(0, i)); buf = buf.slice(i + 1); }
        if (buf.length > 8192) buf = '';
      }, () => this.onDrop());
      ui.conn('on');
      this.everUp = true;
      native.keepAlive(true);
      await dev.onConnected();
    } catch (e) {
      ui.conn('off');
      if (this.wanted && store.prefs.auto && this.everUp) this.retry();
      else { this.wanted = false; toast('No se pudo conectar: ' + e.message, true); }
    }
  },

  retryT: null,
  retry() {
    clearTimeout(this.retryT);
    ui.conn('busy', 'Reconectando…');
    this.retryT = setTimeout(() => { if (this.wanted && !this.connected()) this.open(); }, 4000);
  },

  onDrop() {
    dev.onDisconnected();
    if (this.wanted && store.prefs.auto) this.retry();
    else { ui.conn('off'); native.keepAlive(false); }
  },

  connected() { return this.t.connected(); },

  disconnect() {
    this.wanted = false;
    clearTimeout(this.retryT);
    this.t.close();
    ui.conn('off');
    native.keepAlive(false);
  },

  // Una línea JSON en trozos que quepan en la MTU; en cola para no mezclar líneas
  send(obj) {
    if (!this.connected()) return Promise.resolve(false);
    const data = this.enc.encode(JSON.stringify(obj) + '\n');
    this.writing = this.writing.then(async () => {
      try {
        for (let i = 0; i < data.length; i += this.chunk) await this.t.write(data.slice(i, i + this.chunk));
        return true;
      } catch (e) { console.warn('BLE', e); return false; }
    });
    return this.writing;
  },
};

// ------------------------------------------------------------------ solo en el APK
// Servicio en primer plano (la conexión sigue viva con la pantalla apagada), avisos del
// sistema por canales (el de SOS suena aunque el móvil esté en silencio de notificaciones
// normales si el usuario lo permite) y botón atrás de Android.
const native = {
  fgOn: false, notifId: 100,
  async init() {
    if (!NATIVE) return;
    const { LocalNotifications: N, App } = ChirpNative;
    // En el APK los avisos vienen activados (el permiso se pide al conectar el equipo)
    if (!store.prefs.nativeInit) { store.prefs.nativeInit = true; store.prefs.notify = true; store.save(); $('#optNotify').checked = true; }
    await N.createChannel({ id: 'sos', name: 'SOS recibidos', description: 'Emergencias de otras estaciones', importance: 5, visibility: 1, vibration: true, lights: true, lightColor: '#FF0000' }).catch(() => {});
    await N.createChannel({ id: 'msgs', name: 'Mensajes', description: 'Mensajes APRS para ti', importance: 4, visibility: 0, vibration: true }).catch(() => {});
    N.addListener('localNotificationActionPerformed', (a) => {
      const x = a.notification?.extra || {};
      if (x.sos) sos.show(x.sos);
      else if (x.peer) { ui.show('chat'); chat.openConv(x.peer); }
    });
    App.addListener('backButton', () => {
      if (!$('#sos').hidden) return sos.ack();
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
  async keepAlive(on) {
    if (!NATIVE || on === this.fgOn) return;
    this.fgOn = on;
    const F = ChirpNative.ForegroundService;
    try {
      if (on) {
        await F.requestPermissions().catch(() => {});
        await F.createNotificationChannel({ id: 'link', name: 'Conexión con el equipo', description: 'Aviso fijo mientras la app escucha en segundo plano', importance: 2 }).catch(() => {});
        await F.startForegroundService({
          id: 1, title: 'Chirptenna APRS', body: 'Conectada al equipo: escuchando mensajes y SOS',
          smallIcon: 'ic_stat_chirp', notificationChannelId: 'link', silent: true, serviceType: 16,  // connectedDevice
          buttons: [{ id: 1, title: 'Desconectar' }],
        });
        F.removeAllListeners?.();
        F.addListener('buttonClicked', () => link.disconnect());
      } else await F.stopForegroundService();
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
  hello: null, config: null, status: null, pollT: null,

  myCall() {
    if (this.status?.call) return this.status.call.toUpperCase();
    const c = this.config;
    if (!c?.callsign) return '';
    return (c.ssid ? `${c.callsign}-${c.ssid}` : c.callsign).toUpperCase();
  },

  myPos() {
    const g = this.status?.gps;
    if (g?.fix) return { lat: g.lat, lon: g.lon };
    const c = this.config;
    if (c?.mode === 'digi' && c.digi?.lat) return { lat: c.digi.lat, lon: c.digi.lon };
    return phonePos;
  },

  async onConnected() {
    await link.send({ cmd: 'hello' });
    await link.send({ cmd: 'get' });
    await link.send({ cmd: 'status' });
    clearInterval(this.pollT);
    this.pollT = setInterval(() => link.send({ cmd: 'status' }), 15000);
  },

  onDisconnected() {
    clearInterval(this.pollT);
    ui.devLine();
  },

  onLine(line) {
    line = line.trim();
    if (!line.startsWith('{')) return;
    let m;
    try { m = JSON.parse(line); } catch { return; }
    switch (m.evt) {
      case 'hello': this.hello = m; ui.devLine(); cfg.limits(); break;
      case 'config': this.config = m.config; cfg.fill(m.config); ui.devLine(); chat.render(); break;
      case 'status': this.status = m; ui.status(m); this.ownPosition(); conn.seen(m); break;
      case 'rx': onRx(m.pkt, m.rssi, m.snr); break;
      case 'tx': onTx(m.pkt, m.kind); break;
      case 'log': raw.add('log', m.msg); break;
      case 'ok': if (m.msg !== 'raw' && m.msg !== 'mensaje' && m.msg !== 'message') toast('✔ ' + (m.msg || 'hecho')); break;
      case 'error':
        toast('✖ ' + (m.msg || 'error'), true);
        if (m.msg === 'mensaje' || m.msg === 'message' || m.msg === 'raw') chat.failLast();
        break;
    }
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
if ('geolocation' in navigator) {
  navigator.geolocation.watchPosition((p) => { phonePos = { lat: p.coords.latitude, lon: p.coords.longitude }; map.phone(phonePos); },
    () => {}, { enableHighAccuracy: false, maximumAge: 60000 });
}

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
  raw.add('rx', pkt, `${Math.round(rssi)} dBm · SNR ${snr.toFixed(1)}`, !!p?.emergency);
  if (!p) return;
  const me = dev.myCall();
  if (p.msg) chat.onPacket(p);
  if (me && p.src.toUpperCase() === me) return;  // nuestra propia baliza repetida por un digi
  const call = p.object || p.src;
  const s = station(call);
  const t = now();
  // La copia que repite un digi llega con menos señal: se guarda la directa si la hay
  const via = Aprs.via(p);
  s.n++;
  s.last = t;
  if (!via || s.rssi == null || t - (s.rssiT || 0) > 60000) { s.rssi = rssi; s.snr = snr; s.rssiT = t; }
  s.via = via;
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

function onTx(pkt, kind) {
  raw.add('tx', pkt, kind, kind === 'sos');
  if (kind === 'sos') toast('🆘 Tu equipo está transmitiendo SOS', true);
  if (kind === 'msg' || kind === 'raw') chat.onTx(Aprs.parse(pkt));
}

// Texto que admite APRS: ASCII imprimible sin | ~ { (las tildes se quitan)
const aprsText = (s) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/[^\x20-\x7e]|[|~{]/g, '');

// ------------------------------------------------------------------ chat
const chat = {
  open: null,

  convs() {
    const by = { [GENERAL]: { peer: GENERAL, last: null, unread: 0 } };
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
    if (!me || m.to.toUpperCase() !== me || m.telem) return;
    if (m.ack || m.rej) {  // acuse de uno nuestro
      const o = [...store.msgs].reverse().find((x) => x.dir === 'out' && x.peer === src && x.id === m.id);
      if (o && o.state !== 'acked') { o.state = m.ack ? 'acked' : 'rej'; o.ackT = now(); store.save(); this.render(); }
      return;
    }
    // Repetición (no nos llegó nuestro acuse, o la copia de un digi): no se duplica
    if (store.msgs.some((x) => x.dir === 'in' && x.peer === src && x.text === m.text && x.id === m.id && now() - x.t < 3600e3)) return;
    this.add({ peer: src, dir: 'in', text: m.text, id: m.id, via: Aprs.via(p) });
  },

  add(msg) {
    msg.k = now() + Math.random();
    msg.t = now();
    store.msgs.push(msg);
    const label = msg.peer === GENERAL ? `General · ${msg.from}` : msg.peer;
    if (this.open === msg.peer && document.visibilityState === 'visible' && ui.tab === 'chat') store.read[msg.peer] = now();
    else notify(`Mensaje de ${label}`, msg.text, 'msg-' + msg.peer, false, { peer: msg.peer });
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
    if (!link.connected()) return toast('Conecta el equipo para enviar', true);
    const me = dev.myCall();
    if (!me || dev.config?.tx === false) return toast('El equipo está en «solo escucha» o sin indicativo', true);
    store.msgs.push({ k: now() + Math.random(), peer, dir: 'out', text, t: now(), state: 'pending' });
    store.save();
    this.render();
    if (peer === GENERAL) {
      const path = dev.config?.path ? ',' + dev.config.path : '';
      await link.send({ cmd: 'raw', tnc2: `${me}>${TOCALL}${path}::${BLN.padEnd(9)}:${text}` });
    } else {
      await link.send({ cmd: 'msg', to: peer, text });
    }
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
    if (m.dir !== 'out') return m.via ? 'vía ' + esc(m.via) : 'directo';
    if (m.state === 'pending') return 'enviando…';
    if (m.state === 'failed') return '<span class="bad">✖ no enviado</span>';
    if (m.peer === GENERAL) return '✓ enviado';
    if (m.state === 'acked') return '<span class="ok">✓✓ recibido</span>';
    if (m.state === 'rej') return '<span class="bad">rechazado</span>';
    if (now() - (m.sentT || m.t) > ACK_TIMEOUT_MS) return '<span class="bad">✖ sin acuse</span>';
    return `✓ enviado${m.tries > 1 ? ` (${m.tries})` : ''}`;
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
    $('#chatInfo').textContent = gen ? 'Boletines (BLN): sin acuse, para todos los que te oigan'
      : s ? ['oído ' + hace(s.last), distTxt(s), s.via ? 'vía ' + s.via : ''].filter(Boolean).join(' · ') : 'sin oír todavía';
    $('#btnChatMap').hidden = gen || !s || s.lat == null;
    const box = $('#bubbles');
    const atEnd = box.scrollHeight - box.scrollTop - box.clientHeight < 40;
    let day = '';
    const msgs = store.msgs.filter((m) => m.peer === peer);
    box.innerHTML = (gen ? '<p class="chatnote">Lo que escribas aquí sale como boletín APRS: lo reciben todos los equipos al alcance, sin confirmación de entrega.</p>' : '') +
      msgs.map((m) => {
        const d = new Date(m.t).toLocaleDateString();
        const sep = d !== day ? `<div class="daysep">${d === new Date().toLocaleDateString() ? 'Hoy' : d}</div>` : '';
        day = d;
        const time = new Date(m.t).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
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
      let preview = m ? (m.dir === 'out' ? 'Tú: ' : gen ? m.from + ': ' : '') + m.text : 'Mensajes para todos (boletines)';
      let status = '';
      if (m?.dir === 'out' && !gen) {
        if (m.state === 'acked') status = '<span class="ok">✓✓</span>';
        else if (m.state === 'failed' || m.state === 'rej' || (m.state === 'sent' && now() - (m.sentT || m.t) > ACK_TIMEOUT_MS)) status = '<span class="bad">sin acuse</span>';
      }
      return `<button class="conv${c.unread ? ' unread' : ''}${gen ? ' general' : ''}" data-peer="${esc(c.peer)}">
          ${avatar(c.peer)}
          <span class="txt"><b>${gen ? 'General' : esc(c.peer)}</b><span>${esc(preview)}</span></span>
          <span class="when"><span>${m ? hhmm(m.t) : ''}</span>${c.unread ? `<i class="badge">${c.unread}</i>` : status}</span>
        </button>`;
    };
    $('#convs').innerHTML = row(list[0]) + (list.length > 1 ? '<span class="label">Conversaciones</span>' : '') + list.slice(1).map(row).join('');
  },

  init() {
    $('#convs').addEventListener('click', (e) => { const c = e.target.closest('.conv'); if (c) this.openConv(c.dataset.peer); });
    $('#btnBack').addEventListener('click', () => { this.open = null; this.render(); });
    $('#btnChatMap').addEventListener('click', () => map.focus(this.open));
    $('#newChat').addEventListener('submit', (e) => {
      e.preventDefault();
      const to = $('#newTo').value.trim().toUpperCase();
      if (!/^[A-Z0-9]{3,6}(-\d{1,2})?$/.test(to)) return toast('Indicativo no válido', true);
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
    if (alert || this.current === call) this.show(call);
    if (alert) notify(`🆘 SOS de ${call}`, x.lat != null ? `${x.lat.toFixed(5)}, ${x.lon.toFixed(5)}` : 'sin posición', 'sos-' + call, true, { sos: call });
  },

  show(call) {
    const x = store.sos[call];
    if (!x) return;
    const wasOpen = this.current;
    this.current = call;
    $('#sosTitle').textContent = call;
    $('#sosWhen').textContent = `${cap(hace(x.t))} · ${x.n} ${x.n === 1 ? 'aviso' : 'avisos'} · ${x.via ? 'vía ' + x.via : 'directo'}`;
    const me = dev.myPos();
    const tiles = [];
    if (x.lat != null) {
      if (me) {
        const d = Aprs.distanceKm(me.lat, me.lon, x.lat, x.lon), b = Aprs.bearing(me.lat, me.lon, x.lat, x.lon);
        tiles.push(['Distancia', `${d < 10 ? d.toFixed(1).replace('.', ',') : Math.round(d)} km ${DIRS[Math.round(b / 45) % 8]} (${Math.round(b)}°)`]);
      }
      tiles.push(['Locator', Aprs.locator(x.lat, x.lon)], ['Latitud', x.lat.toFixed(5)], ['Longitud', x.lon.toFixed(5)]);
    } else tiles.push(['Posición', 'sin posición']);
    tiles.push(['Señal', `${Math.round(x.rssi)} dBm · SNR ${x.snr?.toFixed(1)}`]);
    $('#sosTiles').innerHTML = tiles.map(([k, v]) => `<div class="tile"><span>${k}</span><b>${esc(v)}</b></div>`).join('');
    $('#sosComment').textContent = x.comment;
    $('#sosMap').hidden = x.lat == null;
    $('#sosCopy').hidden = x.lat == null;
    $('#sosMsg').hidden = /^SOS[0-9A-F]{3}$/.test(call);  // sin indicativo: no puede recibir mensajes
    $('#sos').hidden = false;
    if (!wasOpen) this.alarm(true);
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
      b.textContent = `SOS de ${list[0].call} · ${hace(list[0].t)}${list.length > 1 ? ` · y ${list.length - 1} más` : ''} — toca para ver`;
      b.dataset.call = list[0].call;
    }
  },

  init() {
    $('#sosOk').addEventListener('click', () => this.ack());
    $('#sosMap').addEventListener('click', () => { const c = this.current; this.ack(); map.focus(c); });
    $('#sosMsg').addEventListener('click', () => { const c = this.current; this.ack(); chat.openConv(c); });
    $('#sosCopy').addEventListener('click', async () => {
      const x = store.sos[this.current];
      try { await navigator.clipboard.writeText(`${x.call} ${x.lat.toFixed(5)}, ${x.lon.toFixed(5)} (${Aprs.locator(x.lat, x.lon)})`); toast('Posición copiada'); }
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
  if (s < 60) return 'ahora';
  if (s < 3600) return `${Math.floor(s / 60)} min`;
  if (s < 86400) return `${Math.floor(s / 3600)} h`;
  return `${Math.floor(s / 86400)} d`;
}
const hace = (t) => (now() - t < 60e3 ? 'ahora' : 'hace ' + ago(t));
const cap = (s) => s[0].toUpperCase() + s.slice(1);
function hhmm(t) {
  const d = new Date(t);
  if (now() - t < 86400e3 && d.getDate() === new Date().getDate()) return d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
  if (now() - t < 6 * 86400e3) return d.toLocaleDateString([], { weekday: 'short' });
  return d.toLocaleDateString([], { day: 'numeric', month: 'short' });
}
const DIRS = ['N', 'NE', 'E', 'SE', 'S', 'SO', 'O', 'NO'];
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
  return `${d < 10 ? d.toFixed(1).replace('.', ',') : Math.round(d)} km ${DIRS[Math.round(b / 45) % 8]}`;
}
function sigColor(snr) { return snr == null ? '#888' : snr > 0 ? '#66bb6a' : snr > -7 ? '#f2c14e' : '#ef6f6f'; }
const moving = (s) => (s.speed > 2) || s.track.length > 2;

// ------------------------------------------------------------------ mapa
const map = {
  m: null, markers: {}, trails: {}, meDot: null, sel: null,

  init() {
    if (typeof L === 'undefined') { $('#map').innerHTML = '<p class="empty">No se pudo cargar el mapa (sin internet).</p>'; return; }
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
      if (p) this.m.setView([p.lat, p.lon], 13); else toast('Sin posición propia (GPS del equipo o del móvil)');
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
      mk.bindTooltip(s.me ? 'Yo · ' + s.call : s.call, { permanent: true, direction: 'right', offset: [14, 0], className: 'stn-label' + (s.me ? ' me' : '') });
      mk.on('click', (e) => { L.DomEvent.stopPropagation(e); this.sheet(s.call); });
    } else {
      mk.setLatLng([s.lat, s.lon]);
      mk.setIcon(this.icon(s));
    }
    const age = store.prefs.age * 1000;
    const pts = s.track.filter((p) => !age || now() - p[2] < age).map((p) => [p[0], p[1]]);
    const tl = this.trails[s.call];
    if (store.prefs.trails && pts.length > 1) {
      if (tl) tl.setLatLngs(pts);
      else this.trails[s.call] = L.polyline(pts, { color: s.me ? '#e0b84f' : color(s.call).replace('40%', '55%'), weight: 4, opacity: .85, lineJoin: 'round' }).addTo(this.m);
    } else if (tl) { tl.remove(); delete this.trails[s.call]; }
  },

  // Ficha de la estación (abajo, como en la maqueta)
  sheet(call) {
    const s = store.stations[call];
    if (!s) return;
    this.sel = call;
    $('#sheetAvatar').innerHTML = avatar(call, 'sm');
    $('#sheetCall').textContent = s.me ? `Yo · ${call}` : call;
    $('#sheetSub').textContent = [s.object ? `objeto de ${s.by}` : '', hace(s.last), s.me ? '' : s.via ? 'vía ' + s.via : 'directo'].filter(Boolean).join(' · ');
    const note = [s.comment, s.status && s.status !== s.comment ? s.status : ''].filter(Boolean).join(' · ');
    let wx = '';
    if (s.wx) {
      const w = s.wx, p = [];
      if (w.tempC != null) p.push(`${w.tempC.toFixed(1)} °C`);
      if (w.hum != null) p.push(`${w.hum} %`);
      if (w.hPa != null) p.push(`${w.hPa.toFixed(1)} hPa`);
      if (w.windKmh != null) p.push(`viento ${Math.round(w.windKmh)} km/h ${DIRS[Math.round((w.windDir || 0) / 45) % 8]}`);
      wx = p.join(' · ');
    }
    $('#sheetNote').textContent = [note, wx].filter(Boolean).join(' — ');
    $('#sheetNote').hidden = !note && !wx;
    const tiles = [
      ['Distancia', distTxt(s) || '—'],
      s.speed > 1 ? ['Velocidad', `${Math.round(s.speed)} km/h`] : ['Altitud', s.alt != null ? `${Math.round(s.alt)} m` : '—'],
      ['Señal', s.me || s.rssi == null ? '—' : `${Math.round(s.rssi)} dBm`],
      ['Locator', s.lat != null ? Aprs.locator(s.lat, s.lon) : '—'],
    ];
    $('#sheetTiles').innerHTML = tiles.map(([k, v]) => `<div class="tile"><span>${k}</span><b>${esc(v)}</b></div>`).join('');
    $('#sheetMsg').hidden = !!(s.me || s.object || /^SOS[0-9A-F]{3}$/.test(call));
    $('#sheet').hidden = false;
  },

  closeSheet() { this.sel = null; $('#sheet').hidden = true; },

  phone(p) {
    if (!this.m) return;
    if (!this.meDot) this.meDot = L.circleMarker([p.lat, p.lon], { radius: 7, color: '#fff', weight: 2, fillColor: '#1e88e5', fillOpacity: 1 }).addTo(this.m).bindTooltip('Móvil');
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
    if (!s || s.lat == null) return toast('Esa estación no ha mandado posición');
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
      rssi: (a, b) => (b.rssi ?? -999) - (a.rssi ?? -999),
      call: (a, b) => a.call.localeCompare(b.call),
    };
    list.sort(by[sort]);
    $('#heardEmpty').hidden = list.length > 0;
    $('#heard').innerHTML = list.slice(0, 300).map((s) => {
      const isSos = iconOf(s) === 'sos';
      const info = s.wx && s.wx.tempC != null ? `${s.wx.tempC.toFixed(1)} °C${s.wx.hum != null ? ' · ' + s.wx.hum + ' %' : ''}${s.wx.hPa != null ? ' · ' + Math.round(s.wx.hPa) + ' hPa' : ''}`
        : s.comment || s.status || (s.lat == null ? 'sin posición' : '');
      return `<button class="stn${isSos ? ' sos' : ''}" data-call="${esc(s.call)}">
        ${avatar(s.call)}
        <span class="txt"><b>${esc(s.call)}${isSos ? '<span class="tag">SOS</span>' : ''}</b>
          <span>${esc(info)}</span>
          <span class="sub">${s.n} paq. · ${s.via ? 'vía ' + esc(s.via) : 'directo'}${s.lat != null ? ' · ' + Aprs.locator(s.lat, s.lon) : ''}</span>
        </span>
        <span class="right"><b>${ago(s.last)}</b><span>${distTxt(s) || '—'}</span>
          <span><i class="sig" style="background:${sigColor(s.snr)}"></i>${s.rssi != null ? `${Math.round(s.rssi)} / ${s.snr?.toFixed(1).replace('.', ',')}` : ''}</span></span>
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
    $('#heard').addEventListener('click', (e) => {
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
      rows.push(`<div class="r ${r.kind}${r.sos ? ' sos' : ''}"><div class="h"><span>${new Date(r.t).toLocaleTimeString()}</span><span class="k">${r.kind.toUpperCase()}</span><span>${esc(r.meta)}</span></div>${esc(r.text)}</div>`);
    }
    $('#raw').innerHTML = rows.join('') || '<p class="empty">Nada que mostrar.</p>';
  },
  init() {
    for (const id of ['#rawRx', '#rawTx', '#rawLog'])
      $(id).addEventListener('click', (e) => { e.currentTarget.setAttribute('aria-pressed', !this.on(id)); this.render(); });
    $('#rawQ').addEventListener('input', () => this.render());
    $('#btnRawPause').addEventListener('click', (e) => {
      this.paused = !this.paused;
      const b = e.currentTarget;
      b.setAttribute('aria-label', this.paused ? 'Seguir' : 'Pausar');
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

  init() {
    const ssid = this.input('ssid');
    const help = { 5: 'otras redes', 7: 'portátil', 9: 'coche', 10: 'internet/digi', 13: 'meteo', 14: 'camión' };
    for (let i = 0; i <= 15; i++) ssid.add(new Option(`-${i} ${help[i] || ''}`, i));
    for (const [v, n] of SYMBOLS) this.input('symbol').add(new Option(`${n} (${v})`, v));
    const pw = this.input('power');
    pw.addEventListener('input', () => ($('#pwrOut').textContent = pw.value + ' dBm'));
    $('#modeSeg').addEventListener('click', (e) => { const b = e.target.closest('button'); if (b && !b.disabled) this.setMode(b.dataset.mode); });
    this.input('callsign').addEventListener('input', () => this.setMode(this.mode));
    this.el.addEventListener('submit', (e) => { e.preventDefault(); this.save(); });
    this.el.classList.add('disabled');
    $('#btnBeacon').addEventListener('click', () => link.send({ cmd: 'beacon' }));
    $('#btnReboot').addEventListener('click', () => { if (confirm('¿Reiniciar el equipo?')) link.send({ cmd: 'reboot' }); });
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
    if (![...ss.options].some((o) => o.value === sym)) ss.add(new Option(`Otro (${sym})`, sym));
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
    if (mode !== 'rx' && !this.callOk()) return toast('Pon un indicativo válido para transmitir', true);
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
    await link.send({ cmd: 'set', config: out });
    toast(out.ble.kiss !== this._kiss ? 'Guardado. El cambio de KISS se aplica al reiniciar el equipo.' : 'Guardado en el equipo');
  },
};

// ------------------------------------------------------------------ interfaz
const ui = {
  tab: 'chat',
  show(tab) {
    this.tab = tab;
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
    $('#connTxt').textContent = txt || (state === 'on' ? 'Conectado' : 'Conectar');
    for (const id of ['#btnBeacon', '#btnReboot']) $(id).disabled = state !== 'on';
    if (state !== 'on') { $('#btnSave').disabled = true; cfg.el.classList.add('disabled'); }
    this.devLine();
  },

  devLine() {
    const h = dev.hello, on = link.connected(), b = dev.status?.battery;
    $('#devCall').textContent = on && dev.myCall() ? dev.myCall() : 'Chirptenna';
    const parts = on && h ? [h.board, h.version] : [on ? 'Conectado' : 'Sin conectar'];
    if (on && b && b.pct >= 0) parts.push(`batería ${b.pct} %`);
    $('#devLine').textContent = parts.join(' · ');
  },

  status(s) {
    const b = s.battery, g = s.gps, c = s.counters;
    const up = s.uptime >= 3600 ? `${Math.floor(s.uptime / 3600)} h ${Math.floor((s.uptime % 3600) / 60)} min` : `${Math.floor(s.uptime / 60)} min`;
    const tiles = [
      ['Batería', b.pct >= 0 ? `${b.pct} %` : '—'], ['GPS', !g.on ? 'apagado' : g.fix ? `${g.sats} sat` : `busca (${g.sats})`],
      ['Canal 1 h', s.air ? `${s.air.ch.toFixed(1).replace('.', ',')} %` : '—'], ['RX / TX', `${c.rx} / ${c.tx}`],
      ['Digi', c.digi], ['En marcha', up],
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
  toastT = setTimeout(() => (t.hidden = true), 3500);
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
  chat.init(); heard.init(); raw.init(); cfg.init(); map.init(); sos.init();
  $('#tabs').addEventListener('click', (e) => { const b = e.target.closest('button'); if (b) ui.show(b.dataset.tab); });
  $('#btnConn').addEventListener('click', () => {
    if (link.connected() || link.wanted) { if (confirm('¿Desconectar el equipo?')) link.disconnect(); }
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
  $('#btnExport').addEventListener('click', () => {
    const blob = new Blob([JSON.stringify({ app: APP_VERSION, msgs: store.msgs, stations: store.stations, sos: store.sos }, null, 1)], { type: 'application/json' });
    const a2 = document.createElement('a');
    a2.href = URL.createObjectURL(blob);
    a2.download = `chirptenna-app-${new Date().toISOString().slice(0, 10)}.json`;
    a2.click();
  });
  $('#btnWipe').addEventListener('click', () => {
    if (!confirm('¿Borrar mensajes, estaciones, colas, SOS y paquetes guardados en este móvil? No se puede deshacer.')) return;
    for (const k of ['msgs', 'stations', 'raw', 'read', 'sos']) localStorage.removeItem('ca.' + k);
    location.reload();
  });
  $('#appVer').textContent = NATIVE
    ? `App ${APP_VERSION} para Android. Mientras está conectada sigue escuchando con la pantalla apagada (aviso fijo «Chirptenna APRS»).`
    : `App ${APP_VERSION} · funciona en Chrome para Android (Web Bluetooth). Menú ⋮ → «Instalar aplicación» para tenerla como una app más.`;
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible' && ui.tab === 'chat' && chat.open) { store.read[chat.open] = now(); store.save(); chat.render(); }
  });
  document.addEventListener('pointerdown', () => sos.unlockAudio(), { once: true });
  chat.render();
  ui.conn('off');
  const start = location.hash.slice(1);
  ui.show(['chat', 'map', 'heard', 'raw', 'cfg'].includes(start) ? start : 'chat');
  if (NATIVE) {
    // En el APK la web va dentro: sin service worker; «Más ajustes» abre la web de configuración
    $('#btnMore').href = 'https://sqtactical.github.io/Chirptenna-APRS/';
    native.init().then(() => link.resume());
  } else {
    if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => {});
    link.resume();  // solo hace algo por WiFi desde http (la web local del equipo, por ejemplo)
  }
  conn.init();
}

// ------------------------------------------------------------------ Config → Conexión
const conn = {
  init() {
    const host = $('#wifiHost'), key = $('#wifiKey');
    host.value = store.prefs.wifiHost || '';
    key.value = store.prefs.wifiKey || '';
    host.addEventListener('change', () => { store.prefs.wifiHost = host.value.trim(); store.save(); });
    key.addEventListener('change', () => { store.prefs.wifiKey = key.value; store.save(); });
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
    $('#wifiBox').hidden = via !== 'wifi';
    const ip = store.prefs.wifiSeen;
    $('#wifiHint').textContent = !wifiWs.available()
      ? 'Por WiFi solo funciona en la app para Android: el navegador no deja que una web https abra conexiones sin cifrar a tu red.'
      : `Solo equipos ESP32, en la misma red WiFi que el móvil y con la API HTTP activada (web → Red; si tiene clave, ponla aquí). La IP sale en la pantalla del equipo y en la web.${ip ? ` Última IP vista del equipo: ${ip}.` : ''}`;
  },
  // Conectado por Bluetooth: si el equipo está en una WiFi, se apunta su IP para la próxima
  seen(m) {
    const ip = m?.wifi?.up && m.wifi.ip;
    if (!ip || ip === store.prefs.wifiSeen) return;
    store.prefs.wifiSeen = ip;
    if (!store.prefs.wifiHost) { store.prefs.wifiHost = ip; $('#wifiHost').value = ip; }
    store.save();
    this.render();
  },
};

init();
