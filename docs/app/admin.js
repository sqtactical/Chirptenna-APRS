// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Seguridad, administración por radio y gráficas de telemetría (firmware 0.3.0 en adelante).
// Va antes que main.js y usa lo suyo ($, store, link, dev…), siempre dentro de funciones.
// La app no firma nada: la clave privada no sale del equipo. Aquí solo se piden las cosas.
'use strict';

// Tabla sin prototipo: las claves llegan por radio, y una como «constructor» o «__proto__» no puede
// encontrarse con lo que trae cualquier objeto de JavaScript
const dict = (o) => Object.assign(Object.create(null), o && typeof o === 'object' && !Array.isArray(o) ? o : null);
const CALL_RE = /^[A-Z0-9]{1,9}(-[A-Z0-9]{1,2})?$/i;

const mmss = (ms) => { const s = Math.max(0, Math.round(ms / 1000)); return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`; };
const PIC = {
  key: '<circle cx="8" cy="15" r="4"/><path d="M11 12l8-8M16 7l3 3"/>',
  shield: '<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/><path d="M8.5 12l2.5 2.5 4.5-5"/>',
  warn: '<path d="M12 3l10 18H2z"/><path d="M12 10v5M12 18v.5"/>',
  info: '<path d="M4 13h4l2-6 4 11 2-5h4"/>',
  ear: '<path d="M7 9a5 5 0 0 1 10 0c0 4-4 4.5-4 8a3 3 0 0 1-5 2"/><path d="M10 9a2 2 0 0 1 4 0"/>',
  ping: '<path d="M4 9l-2 3 2 3M20 9l2 3-2 3M6 12h12"/>',
  wave: '<circle cx="12" cy="12" r="2"/><path d="M8.5 8.5a5 5 0 0 0 0 7M15.5 8.5a5 5 0 0 1 0 7M5.6 5.6a9 9 0 0 0 0 12.8M18.4 5.6a9 9 0 0 1 0 12.8"/>',
  ant: '<path d="M12 21V11M9 7a4 4 0 0 1 6 0M6 4a8 8 0 0 1 12 0"/>',
  power: '<path d="M4 18V14M9 18V11M14 18V8M19 18V5"/>',
  mode: '<path d="M4 7h10M18 7h2M4 17h2M10 17h10"/><circle cx="16" cy="7" r="2"/><circle cx="8" cy="17" r="2"/>',
  block: '<circle cx="12" cy="12" r="9"/><path d="M5.6 5.6l12.8 12.8"/>',
  radio: '<path d="M3 12c2-8 4-8 6 0s4 8 6 0 4-8 6 0"/>',
  more: '<path d="M5 12h.01M12 12h.01M19 12h.01"/>',
  reboot: '<path d="M20 12a8 8 0 1 1-2.5-5.8M20 3v5h-5"/>',
  next: '<path d="M9 5l7 7-7 7"/>',
};
const pic = (n) => `<svg viewBox="0 0 24 24" aria-hidden="true">${PIC[n]}</svg>`;

// ------------------------------------------------------------------ páginas encima de las pestañas
// Una vista: { title(), sub(), right?(), body(), on: { nombre(valor, elemento) } }. Los botones
// llevan data-do="nombre" (y data-v); casillas y listas, data-ch. Lo escrito en los campos con id
// se conserva al repintar.
const page = {
  cur: null, stack: [], fresh: false,
  open(v) { if (this.cur) this.stack.push(this.cur); this.show(v); },
  show(v) {
    this.cur = v;
    this.fresh = true;
    $('#page').hidden = false;
    this.render();
    $('#pageBody').scrollTop = 0;
  },
  back() { const v = this.stack.pop(); if (v) this.show(v); else this.close(); },
  close() { this.cur = null; this.stack = []; $('#page').hidden = true; $('#pageBody').innerHTML = ''; },
  render() {
    const v = this.cur;
    if (!v) return;
    const b = $('#pageBody'), old = {}, f = document.activeElement?.id;
    if (!this.fresh) for (const el of $$('input[id], select[id], textarea[id]', b)) old[el.id] = el.value;
    this.fresh = false;
    $('#pageTitle').textContent = v.title();
    $('#pageSub').textContent = v.sub ? v.sub() : '';
    $('#pageRight').innerHTML = v.right ? v.right() : '';
    b.innerHTML = v.body();
    for (const id in old) { const el = document.getElementById(id); if (el) el.value = old[id]; }
    if (f && f in old) document.getElementById(f)?.focus();
    v.after?.();
    this.tick();
  },
  // Cuentas atrás, sin repintar: data-until (hora de fin) y data-cold (botón que espera)
  tick() {
    if (!this.cur) return;
    for (const el of $$('#page [data-until]')) el.textContent = mmss(+el.dataset.until - now());
    for (const el of $$('#page [data-cold]')) {
      const s = Math.ceil((+el.dataset.cold - now()) / 1000);
      el.disabled = s > 0;
      const t = $('small', el);
      if (t) t.textContent = s > 0 ? T('Otra vez en {0} s', s) : el.dataset.ready;
    }
    this.cur.tick?.();
  },
  init() {
    $('#pageBack').addEventListener('click', () => this.back());
    const act = (attr) => (e) => {
      const el = e.target.closest(`[data-${attr}]`);
      if (!el || el.disabled || !this.cur) return;
      this.cur.on?.[el.dataset[attr]]?.call(this.cur, el.dataset.v ?? el.value, el);
    };
    $('#page').addEventListener('click', act('do'));
    $('#page').addEventListener('change', act('ch'));
    setInterval(() => this.tick(), 1000);
  },
};

// ------------------------------------------------------------------ seguridad del equipo
const sec = {
  d: null,      // último evento «sec» del equipo
  said: false, saved: '', first: true, asked: '',

  has() { return !!this.d && link.connected() && link.chirp(); },
  wifi() { return link.t === wifiWs; },  // por WiFi solo se mira
  isNode(call) { return this.has() && this.d.nodes.some((n) => n.call === call); },

  on(m) {
    m.pairUntil = now() + (+m.pairing || 0) * 1000;
    const peers = (l) => (Array.isArray(l) ? l.filter((p) => CALL_RE.test(p?.call)) : []);
    m.admins = peers(m.admins);
    m.nodes = peers(m.nodes);
    if (!/^[A-Za-z0-9_-]{43}$/.test(m.pub || '')) m.pub = '';
    this.d = m;
    this.remember();
    if (this.saved) { toast('✔ ' + this.saved); this.saved = ''; page.fresh = true; }
    this.learnKey();
    if (!m.mustPin && this.first) { this.first = false; link.send({ cmd: 'adm', op: 'state' }); }
    if (m.mustPin) {  // por Bluetooth y con el PIN de fábrica el equipo no hace nada más
      if (page.cur !== secView) page.open(secView);
    } else if (m.pinDefault && !this.said && !m.code) {
      this.said = true;
      toast(T('El PIN del equipo sigue siendo el de fábrica. Cámbialo en Config → Seguridad.'));
    }
    this.line();
    page.render();
    if (map.sel) map.sheet(map.sel);
  },
  off() { this.d = null; this.said = false; this.first = true; this.saved = ''; this.line(); page.render(); },

  // La clave pública de cada equipo al que se conecta la app: luego se elige de una lista
  remember() {
    const me = dev.myCall();
    // Por WiFi no: cualquiera de la red puede hacerse pasar por el equipo
    if (!this.d?.pub || this.wifi() || !CALL_RE.test(me) || !dev.config || dev.config.callsign === 'NOCALL') return;
    const k = store.prefs.keys, { pub, fp } = this.d;
    if (k[me]?.pub === pub || this.asked === me + pub) return;
    const save = () => { k[me] = { pub, fp }; store.save(); };
    if (!k[me]) return save();
    this.asked = me + pub;
    setTimeout(() => {
      if (confirm(T('{0} tiene una clave distinta de la que recordaba la app (antes {1}, ahora {2}). Es normal si has creado claves nuevas o has cambiado de equipo. ¿Recordar la nueva?', me, k[me].fp, fp))) save();
    });
  },
  // La clave de la WiFi la crea el equipo y la dice por Bluetooth: se apunta con su dirección
  learnKey() {
    const n = dev.status?.net, key = this.d?.wifiKey;
    if (!key || !n || this.wifi()) return;
    for (const h of [n.wifi?.up && n.wifi.ip, n.host]) if (h) wifiKeys.set(h, key);
  },
  line() {
    const d = this.d, el = $('#secLine');
    el.textContent = !link.connected() ? T('Conecta el equipo para verla.')
      : !this.has() ? T('Hace falta un Chirptenna con el firmware 0.3.0 o posterior.')
      : d.damaged ? T('Las claves del equipo están dañadas.')
      : d.mustPin ? T('Cambia el PIN para poder usar el equipo por Bluetooth.')
      : d.pinDefault && !d.code ? T('El PIN sigue siendo el de fábrica: cámbialo.')
      : d.remote ? T('Administración por radio encendida.') : T('PIN propio. Administración por radio apagada.');
    el.classList.toggle('bad', this.has() && !!(d.damaged || (d.pinDefault && !d.code)));
  },
  send(cmd, saved) {
    this.saved = saved || '';
    return link.send(cmd).then((ok) => { if (!ok) { this.saved = ''; toast(T('No se pudo enviar al equipo'), true); } });
  },
  fail() { this.saved = ''; page.render(); },  // el equipo ha dicho que no: la casilla vuelve a su sitio

  need() {
    return `<section class="card"><p class="muted">${!link.connected() ? T('Conecta el equipo para verla.') : T('Hace falta un Chirptenna con el firmware 0.3.0 o posterior.')}</p></section>`;
  },
};

const secView = {
  title: () => T('Seguridad'), sub: () => dev.myCall(),
  body() {
    const d = sec.d;
    if (!sec.has()) return sec.need();
    let h = '';
    if (d.damaged) h += `<section class="card alert"><b>${T('Las claves del equipo están dañadas')}</b><span>${T('No se borra nada solo. Si apagar y encender no lo arregla, crea otras: tendrás que volver a emparejar los móviles y a repartir la clave nueva.')}</span><button class="btn" data-do="newkeys"${sec.wifi() ? ' disabled' : ''}>${T('Crear claves nuevas')}</button></section>`;
    if (d.pinDefault) h += `<section class="card alert"><b>${d.mustPin ? T('Pon tu propio PIN para empezar') : T('El PIN sigue siendo 123456')}</b><span>${d.mustPin ? T('Con el de fábrica, cualquiera que esté cerca podría entrar en tu equipo. Hasta que lo cambies, por Bluetooth no deja hacer nada más.') : T('Cualquiera que esté cerca puede entrar en tu equipo. Hasta que lo cambies no se puede encender la administración por radio.')}</span></section>`;
    if (sec.wifi()) h += `<section class="card"><p class="muted">${T('Por WiFi solo se puede mirar. Para cambiar el PIN o las claves, conéctate por Bluetooth.')}</p></section>`;
    const w = sec.wifi() ? ' disabled' : '';
    h += `<section class="card"><h2>${T('Bluetooth')}</h2>`;
    if (d.screen) h += `<div class="seg two"><button data-do="mode" data-v="pin" aria-pressed="${!d.code}"${w}>${T('PIN fijo')}</button><button data-do="mode" data-v="code" aria-pressed="${!!d.code}"${w}>${T('Código en pantalla')}</button></div>
      <p class="muted small">${d.code ? T('El equipo enseña un código distinto cada vez que se empareja un móvil.') : T('Con «Código en pantalla», el equipo enseña uno distinto cada vez. Es lo más seguro.')}</p>`;
    h += `<div class="grid2"><label>${T('PIN nuevo')}<input id="pinA" inputmode="numeric" maxlength="6" autocomplete="off" placeholder="${T('6 cifras')}"${w}></label>
      <label>${T('Repítelo')}<input id="pinB" inputmode="numeric" maxlength="6" autocomplete="off" placeholder="${T('6 cifras')}"${w}></label></div>
      <button class="btn" data-do="pin"${w}>${T('Cambiar el PIN')}</button></section>`;
    if (d.mustPin) return h;
    if (d.wifiKey && !sec.wifi()) h += `<section class="card"><h2>${T('Clave de la WiFi')}</h2><div class="fp"><b>${esc(d.wifiKey)}</b></div>
      <p class="muted small">${T('La crea el equipo, distinta en cada uno, y la app la apunta sola. Hace falta para conectar por WiFi y para su API.')}</p>
      <button class="btn ghost" data-do="copyWifi">${T('Copiar')}</button></section>`;
    h += `<section class="card"><h2>${T('Móviles')}</h2>
      <p>${d.pairUntil > now() ? T('Acepta móviles nuevos durante {0}.', `<b data-until="${d.pairUntil}"></b>`) : T('Para emparejar otro móvil, pulsa el botón del equipo o enciéndelo: tendrás 3 minutos.')}</p>
      <button class="btn ghost danger" data-do="unpair"${w}>${T('Olvidar todos los móviles')}</button></section>
      <button class="btn ghost row" data-do="keys">${pic('key')}<span>${T('Claves y administración por radio')}</span>${pic('next')}</button>`;
    return h;
  },
  on: {
    pin() {
      const a = $('#pinA').value.trim(), b = $('#pinB').value.trim();
      if (!/^\d{6}$/.test(a)) return toast(T('El PIN son 6 cifras'), true);
      if (/^(\d)\1{5}$/.test(a) || '0123456789'.includes(a) || '9876543210'.includes(a)) return toast(T('Ese es demasiado fácil. Prueba con otro.'), true);
      if (a !== b) return toast(T('Los dos PIN no coinciden'), true);
      sec.send({ cmd: 'pin', pin: a }, T('PIN cambiado. Los móviles ya emparejados siguen valiendo.'));
    },
    mode(v) { if ((v === 'code') !== !!sec.d.code) sec.send({ cmd: 'pincode', screen: v === 'code' }, T('Guardado: se aplica al reiniciar el equipo')); },
    unpair() {
      if (confirm(T('¿Olvidar todos los móviles emparejados, también este? Habrá que quitar el equipo en los ajustes de Bluetooth de cada móvil y emparejarlo otra vez.'))) sec.send({ cmd: 'unpair' }, T('Móviles olvidados'));
    },
    newkeys() {
      if (confirm(T('¿Crear claves nuevas? Las de ahora dejan de valer y los equipos que administras no te reconocerán hasta que les des la nueva.'))) sec.send({ cmd: 'newkeys' }, T('Claves nuevas creadas'));
    },
    keys() { page.open(keysView); },
    copyWifi() { navigator.clipboard?.writeText(sec.d.wifiKey).then(() => toast(T('Copiada')), () => toast(T('No se pudo copiar'), true)); },
  },
};

const peerRow = (p, btn) => `<div class="peer">${avatar(p.call, 'sm')}<div class="who"><b>${esc(p.call)}</b><span class="mono">${esc(p.fp)}</span></div>${btn}</div>`;
const keysView = {
  title: () => T('Claves y administración'), sub: () => dev.myCall(),
  body() {
    const d = sec.d;
    if (!sec.has()) return sec.need();
    if (d.damaged) return secView.body();
    const w = sec.wifi() ? ' disabled' : '';
    const del = (r, c) => `<button class="btn ghost danger" data-do="del" data-v="${r} ${esc(c)}"${w}>${T('Quitar')}</button>`;
    return `<section class="card"><h2>${T('Este equipo')}</h2>
      <div class="fp"><span>${T('Huella, para comparar')}</span><b>${esc(d.fp)}</b></div>
      <p class="muted small">${T('La clave pública se puede enseñar a cualquiera. La privada no sale del equipo.')}</p>
      <button class="btn ghost" data-do="copy">${T('Copiar la clave pública')}</button></section>
      <section class="card"><h2>${T('Nodos que administra este equipo')}</h2>
      ${d.nodes.map((n) => peerRow(n, `<button class="btn" data-do="adm" data-v="${esc(n.call)}">${T('Administrar')}</button>${del('node', n.call)}`)).join('') || `<p class="muted">${T('Ninguno todavía.')}</p>`}
      <button class="btn ghost" data-do="add" data-v="node"${w || (d.nodes.length >= d.maxNodes ? ' disabled' : '')}>${T('Añadir un nodo')}</button></section>
      <section class="card"><h2>${T('Pueden administrar este equipo')}</h2>
      <label class="switch"><span><span>${T('Permitir la administración por radio')}</span><small>${d.pinDefault ? T('Cambia antes el PIN de fábrica') : T('Viene apagada de fábrica')}</small></span><input type="checkbox" data-ch="remote" role="switch"${d.remote ? ' checked' : ''}${w || (d.pinDefault && !d.remote ? ' disabled' : '')}></label>
      ${d.admins.map((n) => peerRow(n, del('admin', n.call))).join('') || `<p class="muted">${T('Nadie todavía.')}</p>`}
      ${d.admins.length === 1 ? `<p class="muted small">${T('Apunta siempre dos: si pierdes uno, no te quedas fuera.')}</p>` : ''}
      <button class="btn ghost" data-do="add" data-v="admin"${w || (d.admins.length >= d.maxAdmins ? ' disabled' : '')}>${T('Añadir un administrador')}</button></section>
      <section class="card"><h2>${T('Cómo se emparejan dos equipos')}</h2>
      <p class="muted small">${T('Cada uno necesita la clave del otro, y la app recuerda la de cada equipo al que se conecta. 1: conecta con el tuyo. 2: conecta con el nodo y añade el tuyo como administrador. 3: vuelve al tuyo y añade el nodo.')}</p></section>`;
  },
  on: {
    copy() {
      navigator.clipboard?.writeText(`${dev.myCall()} ${sec.d.pub}`).then(() => toast(T('Copiada, con el indicativo delante')), () => toast(T('No se pudo copiar'), true));
    },
    remote(_, el) { sec.send({ cmd: 'remote', on: el.checked }, el.checked ? T('Administración por radio encendida') : T('Administración por radio apagada')); },
    add(role) { page.open(addView(role)); },
    adm(call) { page.open(admView(call)); },
    del(v) {
      const [role, call] = v.split(' ');
      if (confirm(role === 'admin' ? T('¿Quitar a {0}? No podrá volver a administrar este equipo.', call) : T('¿Quitar {0} de tus nodos?', call)))
        sec.send({ cmd: 'peer', op: 'del', role, call }, T('Quitado: {0}', call));
    },
  },
};

// La misma huella que calcula el equipo: SHA-256 de la clave, 60 bits en base 32 sin I, L, O ni U
async function keyFp(pub) {
  if (!/^[A-Za-z0-9_-]{43}$/.test(pub)) return null;
  const h = new Uint8Array(await crypto.subtle.digest('SHA-256', b64.dec(pub.replace(/-/g, '+').replace(/_/g, '/') + '=')));
  let v = 0n;
  for (let i = 0; i < 8; i++) v = (v << 8n) | BigInt(h[i]);
  let o = '';
  for (let i = 0; i < 12; i++) o += (i && i % 4 === 0 ? ' ' : '') + '0123456789ABCDEFGHJKMNPQRSTVWXYZ'[Number((v >> BigInt(59 - 5 * i)) & 31n)];
  return o;
}
const addView = (role) => ({
  pick: null,
  title: () => (role === 'admin' ? T('Añadir un administrador') : T('Añadir un nodo')),
  sub: () => (role === 'admin' ? T('Podrá administrar {0}', dev.myCall()) : T('Lo administrará {0}', dev.myCall())),
  body() {
    const d = sec.d;
    if (!sec.has()) return sec.need();
    const p = this.pick;
    if (p) return `<section class="card"><h2>${esc(p.call)}</h2>
      <p>${T('Comprueba que ese equipo enseña esta misma huella en Config → Seguridad → Claves:')}</p>
      <div class="fp big"><b>${esc(p.fp || '—')}</b></div>
      <p>${role === 'admin' ? T('Quien tenga ese equipo podrá cambiar la configuración de este por radio.') : T('Este equipo podrá mandarle órdenes si allí también está añadido el tuyo.')}</p>
      <button class="btn" data-do="save">${T('Coincide, añadir')}</button>
      <button class="btn ghost" data-do="no">${T('No coincide')}</button></section>`;
    const list = Object.entries(store.prefs.keys).filter(([c, k]) => k.pub !== d.pub && !(role === 'admin' ? d.admins : d.nodes).some((x) => x.call === c && x.fp === k.fp));
    return `<section class="card"><h2>${T('Equipos que conoce esta app')}</h2>
      ${list.map(([c, k]) => peerRow({ call: c, fp: k.fp }, `<button class="btn" data-do="pick" data-v="${esc(c)}">${T('Elegir')}</button>`)).join('') || `<p class="muted">${T('Ningún otro. Conecta la app una vez con el otro equipo y saldrá aquí.')}</p>`}</section>
      <section class="card"><h2>${T('O pega su clave')}</h2>
      <label>${T('Tal como la copia la app: el indicativo y la clave')}<textarea id="addKey" rows="3" autocapitalize="off" autocomplete="off" spellcheck="false" placeholder="EA1ABC-10 mT4xQ9vL…"></textarea></label>
      <button class="btn ghost" data-do="paste">${T('Comprobar')}</button></section>`;
  },
  on: {
    pick(c) { this.pick = { call: c, ...store.prefs.keys[c] }; page.render(); },
    async paste() {
      const m = /^\s*([A-Za-z0-9]{3,6}(?:-\d{1,2})?)\s+([A-Za-z0-9_-]{43})\s*$/.exec($('#addKey').value);
      const fp = m && (await keyFp(m[2]).catch(() => null));
      if (!fp) return toast(T('Eso no es un indicativo y una clave'), true);
      this.pick = { call: m[1].toUpperCase(), pub: m[2], fp };
      page.render();
    },
    no() { this.pick = null; page.render(); toast(T('No la añadas: puede no ser la de ese equipo.'), true); },
    save() {
      sec.send({ cmd: 'peer', op: 'add', role, call: this.pick.call, pub: this.pick.pub }, T('Añadido: {0}', this.pick.call));
      page.back();
    },
  },
});

// Lo que se enseña cuando el móvil no consigue emparejarse
const pairView = (name) => ({
  title: () => T('No se ha podido emparejar'), sub: () => name || 'Chirptenna',
  body: () => `<p>${T('El equipo está cerca, pero no ha aceptado este móvil. Suele ser una de estas cosas:')}</p>
    <section class="card"><b>${T('El PIN no es ese')}</b><span class="muted">${T('De fábrica es 123456. Si no recuerdas el tuyo, pon otro conectando el equipo por USB a la web. Si el equipo enseña un código en la pantalla, escribe ese.')}</span></section>
    <section class="card"><b>${T('Ha pasado el tiempo')}</b><span class="muted">${T('Solo acepta móviles nuevos durante 3 minutos después de encenderlo o de pulsar su botón. Tras tres fallos hay que pulsarlo otra vez.')}</span></section>
    <section class="card"><b>${T('El móvil recuerda un emparejamiento antiguo')}</b><span class="muted">${T('Pasa al actualizar el equipo. En los ajustes de Bluetooth del móvil, olvida el equipo y conéctalo de nuevo.')}</span>${NATIVE ? `<button class="btn ghost" data-do="bt">${T('Abrir los ajustes de Bluetooth')}</button>` : ''}</section>
    <button class="btn" data-do="again">${T('Volver a intentar')}</button>`,
  on: {
    bt() { ChirpNative.BleClient.openBluetoothSettings().catch(() => {}); },
    again() { page.close(); link.connect(); },
  },
});

// ------------------------------------------------------------------ administrar por radio
const ADM_RE = /^ADM .* SIG [A-Za-z0-9_-]{11,22}$/;
const ASK = { status: '?APRSS', heard: '?APRSD', ping: '?PING?' };
const COLD_MS = 30000;
const adm = {
  s: { state: 'closed' },   // sesión, tal como la cuenta nuestro equipo
  logs: dict(),             // nodo -> [{ q, text, sig, bad, t, wait }]
  trials: dict(),           // nodo -> { what, until, radio }
  cold: dict(), asks: dict(), queue: null, ordered: null, radio: '',

  open(call) { return this.s.state !== 'closed' && this.s.node === call; },
  log(call, e) {
    const l = (this.logs[call] ??= []);
    l.unshift({ t: now(), ...e });
    l.length = Math.min(l.length, 20);
    return l[0];
  },
  reset() { this.s = { state: 'closed' }; this.queue = null; this.pending(T('Se ha cortado la conexión con tu equipo')); page.render(); },
  pending(text) { for (const l of Object.values(this.logs)) for (const e of l) if (e.wait && e.sig !== false) Object.assign(e, { wait: false, bad: true, text }); },

  start(call, then) {
    if (sec.wifi()) return toast(T('Por WiFi no se puede administrar por radio: conéctate por Bluetooth.'), true);
    this.queue = then || null;
    link.send({ cmd: 'adm', op: 'open', to: call });
  },
  order(call, text) {
    if (this.s.state !== 'open' || this.s.node !== call) return this.start(call, text);
    if (this.s.wait) return toast(T('Espera a la respuesta anterior'), true);
    if (text.startsWith('set radio ')) this.radio = text.slice(10);
    this.log(call, { q: text, wait: true });
    link.send({ cmd: 'adm', op: 'order', text });
    page.render();
  },

  // Preguntas sin sesión: las contesta cualquiera que las entienda, y no abren nada
  async ask(call, kind) {
    if (!link.connected()) return toast(T('Conecta el equipo para enviar'), true);
    if (!link.chirp()) return toast(NO_COMPAT, true);
    const me = dev.myCall(), k = call + kind;
    if (!me || dev.config?.tx === false) return toast(T('El equipo está en «solo escucha» o sin indicativo'), true);
    if (this.cold[k] > now()) return toast(T('Otra vez en {0} s', Math.ceil((this.cold[k] - now()) / 1000)), true);
    this.cold[k] = now() + COLD_MS;
    const e = this.log(call, { q: ASK[kind], wait: true, sig: false });
    this.asks[call] = { t: now(), e };
    setTimeout(() => { if (e.wait) { Object.assign(e, { wait: false, bad: true, text: T('Sin respuesta') }); page.render(); } }, 60000);
    page.render();
    if (!(await chat.ask(call, ASK[kind]))) { Object.assign(e, { wait: false, bad: true, text: T('No se pudo enviar') }); page.render(); }
  },
  // Un mensaje de esa estación: ¿es la respuesta que esperábamos?
  onMessage(call, text) {
    tele.fromText(call, text);
    const a = this.asks[call];
    if (!a || now() - a.t > 180e3) return false;
    delete this.asks[call];
    Object.assign(a.e, { wait: false, bad: false, text });
    if (!(page.cur?.call === call && page.cur.adm)) toast(`${call}: ${text}`);
    page.render();
    return true;
  },

  on(m) {
    const was = this.s;
    this.s = { state: ['open', 'opening'].includes(m.state) ? m.state : 'closed', node: CALL_RE.test(m.node || '') ? m.node : '', until: now() + (+m.left || 0) * 1000, wait: !!m.wait, tries: +m.try || 0,
      mine: m.trial?.mine ? { until: now() + (+m.trial.left || 0) * 1000, radio: String(m.trial.radio || '') } : null };
    const call = this.s.node || was.node, l = this.logs[call] || [];
    const e = m.order && l.find((x) => x.wait && x.sig !== false && x.q === m.order);
    switch (m.what) {
      case 'opened':
        this.log(call, { q: T('abrir sesión'), text: T('Sesión abierta: su firma es correcta'), sig: true });
        if (this.queue) { const q = this.queue; this.queue = null; this.order(call, q); }
        break;
      case 'nosession':
        this.queue = null;
        this.log(call, { q: T('abrir sesión'), bad: true, text: T('No contesta. Puede estar fuera de alcance, con la administración apagada o sin tu clave.') });
        break;
      case 'expired': this.pending(T('Sesión caducada')); toast(T('Sesión con {0} cerrada', call)); break;
      case 'lost': if (e) Object.assign(e, { wait: false, bad: true, text: T('Sin respuesta tras varios intentos. No se sabe si le ha llegado: pregúntale el estado.') }); break;
      case 'reply': {
        const bad = /^ERROR/.test(m.text || '');
        if (e) Object.assign(e, { wait: false, text: m.text || '', sig: true, bad });
        else this.log(call, { q: m.order, text: m.text, sig: true, bad });
        this.result(call, m.order || '', m.text || '');
        break;
      }
      case 'untuned': toast(T('Tu equipo ha vuelto a su radio de antes')); break;
      case 'error':
        this.queue = null;
        toast('✖ ' + T(m.text || 'error'), true);
        for (const x of Object.values(this.logs)) { const i = x.findIndex((y) => y.wait && y.sig !== false); if (i >= 0 && !this.s.wait) x.splice(i, 1); }
        break;
    }
    page.render();
  },
  // Lo que dice la respuesta sobre los cambios a prueba
  result(call, order, text) {
    const p = /^(?:A PRUEBA|TRIAL) (\d+) min (.*)$/.exec(text);
    if (p) this.trials[call] = { what: p[2], until: now() + p[1] * 60e3, radio: p[2] === 'radio' ? this.radio : '' };
    // Confirmada: el nodo se queda en esa radio, y el nuestro vuelve a la suya
    if (/^(GUARDADO|SAVED) radio/.test(text) && this.trials[call]?.radio) { store.prefs.nodeRadio[call] = this.trials[call].radio; store.save(); }
    if (/^(GUARDADO|SAVED|DESHECHO|UNDONE) /.test(text) || ((order === 'ok' || order === 'cancel') && /^ERROR (nada a|nothing on)/.test(text)) || (order === 'reboot' && !/^ERROR/.test(text))) delete this.trials[call];
    if (order === 'status') tele.fromText(call, text);
  },
  // La radio en la que se quedó el nodo, si no es la nuestra
  away(call) {
    const n = store.prefs.nodeRadio[call], r = dev.config?.radio;
    if (!n || !r) return '';
    const [fr, bw, sf, cr] = String(n).split(' ').map(Number);
    return Math.abs(fr - r.freq) < 1e-4 && bw === r.bw && sf === r.sf && cr === r.cr ? '' : n;
  },
  trial(call) {
    const t = this.trials[call];
    if (t && t.until < now()) { delete this.trials[call]; return null; }
    return t || null;
  },
};

const MODES = dict({ digi: 'Digi', tracker: 'Tracker', tracker_digi: 'Tracker + Digi' });
function trialTxt(w) {
  const [k, v] = w.split('=');
  if (k === 'power') return T('Potencia {0} dBm', v);
  if (k === 'mode') return T('Modo {0}', MODES[v] || v);
  if (k === 'digi') return v === 'on' ? T('Repetidor encendido') : T('Repetidor parado');
  if (k === 'radio') return T('Radio nueva');
  return w;
}
const MORE = {
  interval: ['Intervalo de la baliza (s)', 'number'], telem: ['Telemetría', 'on'], wide1: ['Repetir WIDE1-1', 'on'], widen: ['Repetir WIDEn-N', 'on'],
  hops: ['Máximo de saltos', 'number'], gps: ['GPS', 'on'], igate: ['iGate', 'on'],
};
const admView = (call) => ({
  call, adm: true, panel: '', power: null, what: 'interval',
  title: () => T('Administrar'), sub: () => [call, store.stations[call] ? distTxt(store.stations[call]) : ''].filter(Boolean).join(' · '),
  right() { return adm.open(call) && adm.s.state === 'open' ? `<button class="chip" data-do="end">${T('Terminar')}</button>` : ''; },
  body() {
    if (!sec.has()) return sec.need();
    const s = adm.s, mine = adm.open(call), open = mine && s.state === 'open', node = sec.isNode(call), t = adm.trial(call);
    let h = '';
    if (!node) h += `<section class="card"><b>${T('Este nodo no está en tu lista')}</b><p class="muted">${T('Puedes preguntarle, pero no mandarle órdenes. Añádelo en Config → Seguridad → Claves.')}</p></section>`;
    else if (sec.wifi()) h += `<section class="card"><b>${T('Estás conectado por WiFi')}</b><p class="muted">${T('Por WiFi no se puede administrar por radio: conéctate por Bluetooth.')}</p></section>`;
    else if (mine && s.state === 'opening') h += `<section class="card"><b>${T('Abriendo sesión…')}</b><p class="muted">${T('Petición firmada y enviada ({0}). Esperando a {1}.', s.tries || 1, esc(call))}</p><button class="btn ghost" data-do="close">${T('Dejarlo')}</button></section>`;
    else if (open) h += `<section class="card good"><span class="ico">${pic('shield')}</span><div class="who"><b>${T('Sesión abierta')}</b><span>${T('Es tu nodo: firma comprobada')}</span></div><b class="clock" data-until="${s.until}"></b></section>`;
    else h += `<section class="card"><b>${T('Sesión cerrada')}</b><p class="muted">${s.state !== 'closed' ? T('Hay otra abierta con {0}: esta la cerrará.', esc(s.node)) : T('Al abrirla, los dos equipos comprueban sus claves por radio. Tarda unos 10 segundos.')}</p><button class="btn" data-do="open">${T('Abrir sesión')}</button></section>`;
    if (t && node) h += `<section class="card alert"><div class="between"><b>${T('A prueba')}: ${esc(trialTxt(t.what))}</b><b class="clock" data-until="${t.until}"></b></div>
      <span>${T('Si no lo confirmas, el nodo vuelve solo a como estaba.')}</span>
      ${t.radio && !s.mine ? `<span>${T('Tu equipo no está en la radio nueva: no le oirás hasta que lo pases.')}</span><button class="btn ghost" data-do="tune" data-v="${esc(t.radio)}">${T('Pasar mi equipo a esa radio')}</button>` : ''}
      <button class="btn" data-do="ord" data-v="ok"${s.wait || (mine && !open) ? ' disabled' : ''}>${T('Confirmar el cambio')}</button>
      <button class="btn ghost" data-do="ord" data-v="cancel"${s.wait || (mine && !open) ? ' disabled' : ''}>${T('Deshacerlo ahora')}</button></section>`;
    const away = node && !s.mine && !t?.radio && adm.away(call);
    if (away) h += `<section class="card"><b>${T('Este nodo está en otra radio')}</b><p class="muted">${esc(away)} · ${T('la última que le confirmaste desde esta app. Con la tuya no os oís.')}</p><button class="btn ghost" data-do="tune" data-v="${esc(away)}">${T('Pasar mi equipo a esa radio')}</button><button class="btn ghost" data-do="same">${T('Ya no: olvidarla')}</button></section>`;
    if (s.mine) h += `<section class="card"><div class="between"><b>${T('Tu equipo está en otra radio')}</b><b class="clock" data-until="${s.mine.until}"></b></div><p class="muted">${esc(s.mine.radio)} · ${T('para seguir al nodo. Vuelve solo a la suya.')}</p><button class="btn ghost" data-do="tune" data-v="">${T('Volver ya a la mía')}</button></section>`;

    const q = (k, ic, name, sub) => `<button class="act" data-do="${open ? 'ord' : 'ask'}" data-v="${k}"${open ? (s.wait ? ' disabled' : '') : ` data-cold="${adm.cold[call + k] || 0}" data-ready="${T('Sin sesión')}"`}>${pic(ic)}<span>${name}<small>${open ? T('Firmado') : sub}</small></span></button>`;
    h += `<section class="card"><h2>${T('Consultar')}</h2><div class="acts">${q('status', 'info', T('Estado'), '')}${q('heard', 'ear', T('Oídas'), '')}${q('ping', 'ping', 'Ping', '')}</div></section>`;
    if (node) {
      const off = open && !s.wait ? '' : ' disabled';
      const a = (k, ic, name, sub, now_) => `<button class="act" data-do="${now_ ? 'ord' : 'panel'}" data-v="${k}"${off} aria-expanded="${this.panel === k}">${pic(ic)}<span>${name}<small>${sub}</small></span></button>`;
      h += `<section class="card"><h2>${T('Órdenes')}</h2><div class="acts">
        ${a('beacon', 'wave', T('Baliza'), T('Que salga ahora'), true)}${a('digi', 'ant', T('Repetidor'), T('Parar o encender'))}
        ${a('power', 'power', T('Potencia'), T('A prueba 10 min'))}${a('mode', 'mode', T('Modo'), T('A prueba 10 min'))}
        ${a('radio', 'radio', T('Radio'), T('A prueba 5 min'))}${a('block', 'block', T('Lista negra'), T('Se guarda ya'))}
        ${a('more', 'more', T('Más ajustes'), T('Intervalo, GPS…'))}${a('reboot', 'reboot', T('Reiniciar'), T('Tarda un minuto'))}</div>
        ${open ? this.panels(off) : `<p class="muted small">${T('Abre la sesión para mandar órdenes.')}</p>`}</section>`;
    }
    const l = adm.logs[call] || [];
    h += `<section class="card"><h2>${T('Respuestas')}</h2>${l.map((e) => `<div class="ans${e.bad ? ' bad' : ''}"><div class="between"><span class="mono">${esc(e.q)}</span><span>${e.wait ? '' : e.sig ? `<span class="ok">${T('Firma comprobada')}</span>` : e.bad ? '' : T('Sin firmar')} ${hhmm(e.t)}</span></div><b>${e.wait ? (e.sig !== false && s.tries > 1 ? T('Enviado ({0})…', s.tries) : T('Esperando…')) : esc(e.text)}</b></div>`).join('') || `<p class="muted">${T('Aquí saldrá lo que conteste el nodo.')}</p>`}</section>`;
    return h;
  },
  panels(off) {
    const b = (do_, v, txt, cls = '') => `<button class="btn ${cls}" data-do="${do_}" data-v="${esc(v)}"${off}>${txt}</button>`;
    const ask = (k) => b('ord', 'get ' + k, T('¿Cómo está ahora?'), 'ghost');
    const box = (x) => `<div class="panel">${x}</div>`;
    switch (this.panel) {
      case 'digi': return box(`<p>${T('Parado, el digi no repite ni manda balizas, pero te sigue contestando.')}</p>${b('ord', 'digi off', T('Probar parado 10 minutos'))}${b('ord', 'digi on', T('Probar encendido 10 minutos'), 'ghost')}`);
      case 'power': return box(`<label>${T('Potencia (dBm)')}<input id="admPow" type="number" min="-9" max="33" inputmode="numeric" placeholder="17"></label>${b('power', '', T('Probar 10 minutos'))}${ask('power')}`);
      case 'mode': return box(`${Object.entries(MODES).map(([k, n]) => b('ord', 'set mode ' + k, T('Probar «{0}»', n), 'ghost')).join('')}${ask('mode')}<p class="muted small">${T('No hay «solo escucha»: el nodo dejaría de contestar.')}</p>`);
      case 'radio': return box(`<div class="grid2"><label>${T('Frecuencia (MHz)')}<input id="rF" type="number" step="0.0001" inputmode="decimal" placeholder="433.775"></label><label>${T('Ancho (kHz)')}<select id="rB">${[62.5, 125, 250, 500].map((x) => `<option${x === 125 ? ' selected' : ''}>${x}</option>`).join('')}</select></label>
        <label>SF<select id="rS">${[7, 8, 9, 10, 11, 12].map((x) => `<option${x === 12 ? ' selected' : ''}>${x}</option>`).join('')}</select></label><label>CR<select id="rC">${[5, 6, 7, 8].map((x) => `<option value="${x}">4/${x}</option>`).join('')}</select></label></div>
        <p class="muted small">${T('Tu equipo irá detrás del nodo a la radio nueva. Si no confirmas en 5 minutos, los dos vuelven a la de antes.')}</p>${b('radio', '', T('Probar 5 minutos'))}${ask('radio')}`);
      case 'block': return box(`<label>${T('Indicativo que no se repetirá')}<input id="admBlk" maxlength="9" autocapitalize="characters" autocomplete="off" placeholder="EA1ABC"></label><div class="row-btns">${b('block', 'add', T('Bloquear'), 'grow')}${b('block', 'del', T('Quitar'), 'ghost grow')}</div>${b('ord', 'block list', T('Ver la lista'), 'ghost')}`);
      case 'more': {
        const m = MORE[this.what];
        return box(`<label>${T('Ajuste')}<select data-ch="what">${Object.entries(MORE).map(([k, x]) => `<option value="${k}"${k === this.what ? ' selected' : ''}>${T(x[0])}</option>`).join('')}</select></label>
          ${m[1] === 'on' ? `<div class="row-btns">${b('ord', `set ${this.what} on`, T('Encender'), 'grow')}${b('ord', `set ${this.what} off`, T('Apagar'), 'ghost grow')}</div>` : `<label>${T('Valor')}<input id="admVal" type="number" inputmode="numeric"></label>${b('val', '', T('Enviar'))}`}${ask(this.what)}
          <label>${T('Comentario de la baliza')}<input id="admCmt" maxlength="33" autocomplete="off"></label>${b('cmt', '', T('Cambiar el comentario'), 'ghost')}
          <label>${T('Orden a mano')}<input id="admRaw" maxlength="43" autocapitalize="off" autocomplete="off" spellcheck="false" placeholder="admin list"></label>${b('raw', '', T('Enviar'), 'ghost')}`);
      }
      case 'reboot': return box(`<p>${T('El nodo deja de repetir durante el reinicio y la sesión se cierra. Lo que esté a prueba se pierde.')}</p>${b('ord', 'reboot', T('Reiniciar el nodo'), 'red')}`);
      default: return '';
    }
  },
  on: {
    open() { adm.start(call); },
    close() { adm.queue = null; link.send({ cmd: 'adm', op: 'close' }); },
    end() { adm.order(call, 'end'); },
    ask(k) { adm.ask(call, k); },
    ord(v) { adm.order(call, v); },
    tune(v) { link.send({ cmd: 'adm', op: 'tune', radio: v }); },
    same() { delete store.prefs.nodeRadio[call]; store.save(); page.render(); },
    panel(k) { this.panel = this.panel === k ? '' : k; page.render(); },
    what(v) { this.what = v; page.render(); },
    power() { const v = $('#admPow').value.trim(); if (/^-?\d+$/.test(v)) adm.order(call, 'set power ' + v); else toast(T('Pon la potencia en dBm'), true); },
    val() { const v = $('#admVal').value.trim(); if (/^\d+$/.test(v)) adm.order(call, `set ${this.what} ${v}`); else toast(T('Pon un número'), true); },
    radio() {
      const f = $('#rF').value.trim().replace(',', '.');
      if (!(+f > 100)) return toast(T('Pon la frecuencia en MHz'), true);
      adm.order(call, `set radio ${f} ${$('#rB').value} ${$('#rS').value} ${$('#rC').value}`);
    },
    block(v) {
      const c = $('#admBlk').value.trim().toUpperCase();
      if (!/^[A-Z0-9]{3,6}(-[A-Z0-9]{1,2})?$/.test(c)) return toast(T('Indicativo no válido (EA1ABC o EA1ABC-7)'), true);
      adm.order(call, `block ${v} ${c}`);
    },
    cmt() { const c = aprsText($('#admCmt').value).trim(); if (c) adm.order(call, 'set comment ' + c); },
    raw() { const c = aprsText($('#admRaw').value).trim(); if (c) adm.order(call, c); },
  },
});

// ------------------------------------------------------------------ telemetría
// La que se oye de cualquier estación (T#, con sus PARM, UNIT y EQNS) y las respuestas a «Estado».
// store.telem: call -> { n: nombres, u: unidades, e: escalas, d: [[t, seq, v1…v5]], s: [[t, V, %, rep/h]] }
const TELEM_MS = 7 * 86400e3, TELEM_MAX = 1100, TELEM_ALL = 20000;
const tele = {
  of(call) { return (store.telem[call] ??= { d: [], s: [] }); },
  has(call) { const x = store.telem[call]; return !!x && x.d.length + x.s.length > 0; },
  dirty(call) {
    const x = store.telem[call], old = now() - TELEM_MS;
    for (const k of ['d', 's']) while (x[k].length > TELEM_MAX || x[k][0]?.[0] < old) x[k].shift();
    let all = 0;
    const last = (y) => Math.max(y.d.at(-1)?.[0] || 0, y.s.at(-1)?.[0] || 0);
    for (const [, y] of Object.entries(store.telem).sort((a, b) => last(b[1]) - last(a[1]))) {
      all += y.d.length + y.s.length;
      if (all > TELEM_ALL) y.d = y.s = [];
    }
    store.telemDirty = true;
    store.save();
    if (page.cur?.telem === call) page.render();
  },
  onPacket(p) {
    const src = p.src.toUpperCase();
    if (p.type === 'telem') {
      const f = p.info.slice(2).split(',');
      if (p.info[1] !== '#' || f.length < 2) return;
      let seq = f.shift();
      if (/^MIC/.test(seq) && seq.length > 3) { f.unshift(seq.slice(3)); seq = 'MIC'; }
      const v = f.slice(0, 5).map((x) => (/^\s*-?\d*\.?\d+\s*$/.test(x) ? +x : null));
      if (!v.some((x) => x != null)) return;
      const x = this.of(src), t = now();
      // La misma, repetida por los digis
      if (x.d.slice(-3).some((o) => t - o[0] < 600e3 && o[1] === seq && v.every((y, i) => y === o[i + 2]))) return;
      x.d.push([t, seq, ...v]);
      this.dirty(src);
    } else if (p.msg?.telem && p.msg.to.toUpperCase() === src) {
      const [k, rest] = [p.msg.text.slice(0, 4), p.msg.text.slice(5).split(',').map((s) => s.trim())];
      if (k === 'BITS') return;
      const x = this.of(src);
      if (k === 'PARM') x.n = rest.slice(0, 5);
      else if (k === 'UNIT') x.u = rest.slice(0, 5);
      else x.e = rest.slice(0, 15).map(Number);
      this.dirty(src);
    }
  },
  // «Digi 0.3.0 3.92V 71% 12rep/h 3d4h»
  fromText(call, text) {
    const m = /^(?:Digi|Tracker)\S*.*?(?: (\d\.\d\d)V (\d+)%)?(?: (\d+)rep\/h)?(?: \d+[mhd]\S*)?$/.exec(text);
    if (!m || (!m[1] && !m[3])) return;
    this.of(call).s.push([now(), m[1] ? +m[1] : null, m[2] ? +m[2] : null, m[3] ? +m[3] : null]);
    this.dirty(call);
  },
  series(call) {
    const x = store.telem[call], out = [];
    if (!x) return out;
    for (let i = 0; i < 5; i++) {
      const name = x.n?.[i], [a, b, c] = [0, 1, 2].map((j) => x.e?.[i * 3 + j]);
      const eq = [a, b, c].every((y) => Number.isFinite(y)) && (a || b || c);
      const pts = x.d.filter((d) => d[i + 2] != null).map((d) => [d[0], eq ? a * d[i + 2] ** 2 + b * d[i + 2] + c : d[i + 2]]);
      if (!pts.length || (!name && pts.every((q) => q[1] === 0))) continue;
      out.push({ name: this.label(name) || T('Canal {0}', i + 1), unit: this.unit(x.u?.[i] || ''), pts });
    }
    const st = (j) => x.s.filter((d) => d[j] != null).map((d) => [d[0], d[j]]);
    const v = st(1), r = st(3), bat = out.find((s) => s.unit === 'V' && s.name === T('Batería'));
    if (bat) bat.pts = [...bat.pts, ...v].sort((p, q) => p[0] - q[0]);
    else if (v.length) out.unshift({ name: T('Batería'), unit: 'V', pts: v });
    if (r.length) out.push({ name: T('Repetidos por hora'), unit: '', pts: r });
    return out;
  },
  label(n) {
    return dict({ Bat: T('Batería'), Batt: T('Batería'), Temp: T('Temperatura'), RxPkt: T('Paquetes oídos'), Digi: T('Repetidos'), Canal: T('Uso del canal'), ChUse: T('Uso del canal') })[n] || n;
  },
  unit(u) { return dict({ C: '°C', pkt: '' })[u] ?? u; },
};

const teleView = (call) => ({
  telem: call, call, hours: 24, table: false, at: null,
  title: () => T('Telemetría'), sub: () => call,
  body() {
    const from = now() - this.hours * 3600e3;
    this.list = tele.series(call).map((s) => ({ ...s, pts: s.pts.filter((p) => p[0] >= from) })).filter((s) => s.pts.length);
    this.from = from;
    const seg = (h, t) => `<button class="chip" data-do="hours" data-v="${h}" aria-pressed="${this.hours === h}">${t}</button>`;
    const last = Math.max(0, ...this.list.map((s) => s.pts.at(-1)[0]));
    let h = `<div class="chips">${seg(24, T('24 horas'))}${seg(168, T('7 días'))}<span class="grow when" id="teleWhen">${last ? T('Último dato: {0}', hhmm(last)) : ''}</span></div>`;
    this.lastTxt = last ? T('Último dato: {0}', hhmm(last)) : '';
    if (!this.list.length) h += `<p class="empty">${T('Sin datos en este tiempo. Se apuntan solos al oír la telemetría de la estación o cuando contesta a «Pedir estado».')}</p>`;
    else if (this.table) h += this.rows();
    else h += this.list.map((s, i) => this.chart(s, i)).join('') + `<p class="muted small">${T('Los cortes en la línea son ratos en los que no se oyó ningún dato.')}</p>`;
    const other = call !== dev.myCall() && link.connected() && link.chirp();
    h += `<div class="row-btns">${this.list.length ? `<button class="btn ghost grow" data-do="table">${this.table ? T('Ver las gráficas') : T('Ver los datos')}</button>` : ''}
      ${other ? `<button class="btn grow" data-do="ask" data-cold="${adm.cold[call + 'status'] || 0}">${T('Pedir estado')}</button>` : ''}</div>`;
    return h;
  },
  fmt(s, v) { const m = Math.max(...s.pts.map((p) => Math.abs(p[1]))); return dec(v.toFixed(s.unit === 'V' ? 2 : m < 100 && s.pts.some((p) => p[1] % 1) ? 1 : 0)); },
  chart(s, i) {
    const W = 292, H = 70, v = s.pts.map((p) => p[1]);
    let lo = Math.min(...v), hi = Math.max(...v);
    // Escala redonda, con sitio aunque el dato no cambie
    const span = Math.max(hi - lo, s.unit === 'V' ? 0.2 : 2), e = 10 ** Math.floor(Math.log10(span)), step = span / e > 5 ? e * 2 : span / e > 2 ? e : e / 2;
    lo = Math.floor(lo / step) * step; hi = Math.ceil(hi / step) * step;
    if (hi - lo < span) hi = lo + Math.ceil(span / step) * step;
    s.X = (t) => 2 + (t - this.from) / (this.hours * 3600e3) * (W - 4);
    s.Y = (y) => 4 + H - (y - lo) / (hi - lo) * H;
    // Hueco: más del triple de lo que suele tardar entre datos
    const dt = s.pts.slice(1).map((p, k) => p[0] - s.pts[k][0]).sort((a, b) => a - b), gap = Math.max(20 * 60e3, 3 * (dt[dt.length >> 1] || 0));
    let d = '', dots = '';
    s.pts.forEach((p, k) => {
      const a = k && p[0] - s.pts[k - 1][0] <= gap, b = k < s.pts.length - 1 && s.pts[k + 1][0] - p[0] <= gap, xy = `${s.X(p[0]).toFixed(1)} ${s.Y(p[1]).toFixed(1)}`;
      d += (a ? 'L' : 'M') + xy;
      if (!a && !b) dots += `<circle cx="${xy.split(' ')[0]}" cy="${xy.split(' ')[1]}" r="2.5"/>`;
    });
    const lab = (h) => { const t = new Date(this.from + h * 3600e3); return this.hours === 24 ? t.toLocaleTimeString(LOC, { hour: '2-digit', minute: '2-digit' }) : t.toLocaleDateString(LOC, { day: 'numeric', month: 'short' }); };
    return `<section class="card chart"><div class="between"><span>${esc(s.name)}</span><span><b data-val="${i}">${this.fmt(s, v.at(-1))}</b> ${esc(s.unit)}</span></div>
      <svg class="plot" role="img" aria-label="${esc(s.name)}" viewBox="0 0 340 94"><path class="grid" d="M0 4H${W}M0 39H${W}"/><path class="axis" d="M0 74H${W}"/><path class="line" d="${d}"/><g class="dots">${dots}</g>
      <g data-cur="${i}" visibility="hidden"><path class="cross"/><circle class="cur" r="4"/></g>
      <text x="300" y="9">${this.fmt(s, hi)}</text><text x="300" y="78">${this.fmt(s, lo)}</text><text x="0" y="91">${lab(0)}</text><text x="146" y="91" text-anchor="middle">${lab(this.hours / 2)}</text><text x="${W}" y="91" text-anchor="end">${T('ahora')}</text></svg></section>`;
  },
  // El dedo sobre una gráfica marca el mismo momento en todas
  after() {
    for (const el of $$('#page .plot')) {
      const mv = (e) => { const b = el.getBoundingClientRect(); this.mark(this.from + ((e.clientX - b.left) * 340 / b.width - 2) / 288 * this.hours * 3600e3); };
      el.addEventListener('pointermove', mv);
      el.addEventListener('pointerdown', mv);
      el.addEventListener('pointerleave', () => this.mark(null));
    }
  },
  mark(t) {
    let when = null;
    this.list.forEach((s, i) => {
      const g = $(`#page [data-cur="${i}"]`), p = t == null ? s.pts.at(-1) : s.pts.reduce((a, b) => (Math.abs(b[0] - t) < Math.abs(a[0] - t) ? b : a));
      // Sin dato cerca de ese momento no se inventa uno
      const near = t != null && Math.abs(p[0] - t) < this.hours * 3600e3 / 24;
      g.setAttribute('visibility', near ? 'visible' : 'hidden');
      $(`#page [data-val="${i}"]`).textContent = t != null && !near ? '—' : this.fmt(s, p[1]);
      if (!near) return;
      when ??= p[0];
      $('.cross', g).setAttribute('d', `M${s.X(p[0])} 4V74`);
      $('.cur', g).setAttribute('cx', s.X(p[0]));
      $('.cur', g).setAttribute('cy', s.Y(p[1]));
    });
    $('#teleWhen').textContent = when ? new Date(when).toLocaleString(LOC, { weekday: 'short', hour: '2-digit', minute: '2-digit' }) : t != null ? T('Ahí no hay datos') : this.lastTxt;
  },
  rows() {
    const by = new Map();
    this.list.forEach((s, i) => s.pts.forEach((p) => { if (!by.has(p[0])) by.set(p[0], []); by.get(p[0])[i] = p[1]; }));
    const r = [...by].sort((a, b) => b[0] - a[0]).slice(0, 100);
    return `<section class="card scroll"><table><thead><tr><th>${T('Hora')}</th>${this.list.map((s) => `<th>${esc(s.name)}${s.unit ? ` (${esc(s.unit)})` : ''}</th>`).join('')}</tr></thead>
      <tbody>${r.map(([t, v]) => `<tr><td>${new Date(t).toLocaleString(LOC, { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' })}</td>${this.list.map((s, i) => `<td>${v[i] == null ? '—' : this.fmt(s, v[i])}</td>`).join('')}</tr>`).join('')}</tbody></table></section>`;
  },
  on: {
    hours(v) { this.hours = +v; page.render(); },
    table() { this.table = !this.table; page.render(); },
    ask() { adm.ask(call, 'status'); },
  },
});
