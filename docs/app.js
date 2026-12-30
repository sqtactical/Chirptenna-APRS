// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Chirptenna LoRa APRS — configurador web (Web Serial + Web Bluetooth)
'use strict';

const $ = (s, el = document) => el.querySelector(s);
const $$ = (s, el = document) => [...el.querySelectorAll(s)];
// Avisos para Cricky (grillo.js); si no está cargado no pasa nada
const avisar = (tipo, d = {}) => document.dispatchEvent(new CustomEvent('chirp', { detail: { tipo, ...d } }));

const PRESETS = {
  eu: { freq: 433.775, bw: 125, sf: 12, cr: 5 },
  pl: { freq: 434.855, bw: 125, sf: 9, cr: 7 },
  uk: { freq: 439.9125, bw: 125, sf: 12, cr: 5 },
  // 2,4 GHz: sin estándar. 812,5 kHz como el LORA_24 de Meshtastic: los módulos sin TCXO
  // derivan decenas de kHz. 203 kHz queda como opción manual (solo con TCXO) y 1625 kHz solo
  // existe en el SX1280.
  // 2427 MHz queda fuera de la subida del QO-100 (2400-2410).
  g24: { freq: 2427.0, bw: 812.5, sf: 12, cr: 5 },
};

// GPS: explica el modo elegido y, si la placa no tiene pin para cortar el GPS (gpsSwitch
// false, p.ej. RAK4631), sólo deja «siempre encendido» o «sin GPS». El Pro Micro sí tiene
// PIN_GPS_EN (P0.24), pero muchos montajes no lo cablean: por eso «siempre encendido».
const GPS_HINT = {
  3: 'Para placas o módulos GPS sin forma de apagarlo (sin MOSFET en el pin GPS_EN), o si lo quieres ' +
     'siempre encendido: no lo apagan ni las 3 pulsaciones ni el modo digi. Fija antes y gasta más. ' +
     'Solo se elige desde aquí: en el menú del equipo aparece como «On».',
  1: 'El GPS va encendido, pero puedes apagarlo con 3 pulsaciones o desde el menú. Necesita que la placa ' +
     'corte su alimentación (pin GPS_EN con MOSFET); si no, usa «Siempre encendido».',
  2: 'Lo enciende solo un rato antes de cada baliza y lo apaga después, como Meshtastic. Solo con intervalo fijo ' +
     'de más de 3 min (el SmartBeaconing necesita el GPS encendido) y con pin GPS_EN cableado.',
  0: 'No se usa el GPS: el tracker no tendrá posición. Para un digi, pon la posición fija.',
};
function updateGps() {
  const sel = $('[name="gps.mode"]');
  const h = app.hello;
  const noSwitch = !!h && h.gpsSwitch === false;
  for (const v of ['1', '2']) sel.querySelector(`option[value="${v}"]`).disabled = noSwitch;
  if (noSwitch && (sel.value === '1' || sel.value === '2')) sel.value = '3';
  $('#gpsHint').textContent = (noSwitch ? T('Esta placa no puede apagar el GPS: solo «Siempre encendido» o «Sin GPS».') + ' ' : '') +
    T(GPS_HINT[sel.value] || '');
}

// Banda de la frecuencia del formulario: tope de potencia del chip en esa banda y avisos
function updateBand() {
  const freq = Number($('[name="radio.freq"]').value) || 0;
  const g24 = freq > 1000;
  const h = app.hello;
  const bands = h && h.bands;
  // Sin placa conectada: los límites más prudentes de cada banda
  const guess = g24 ? { min: -18, max: 13 } : { min: -9, max: 22 };
  const band = bands ? (g24 ? bands.g24 : bands.sub) : undefined;
  // SX1280 con amplificador externo: el chip no pasa de pa24Max (1 dBm)
  const sx1280 = !!h && h.pa24Max !== undefined;
  const pa = $('[name="radio.pa24"]').checked;
  let max = band ? band.max : (bands ? (h.maxPower || 22) : guess.max);
  if (g24 && pa && (sx1280 || !h)) max = Math.min(max, sx1280 ? h.pa24Max : 1);
  const pw = $('[name="radio.power"]');
  pw.min = band ? band.min : guess.min;
  pw.max = max;
  $('#powerOut').textContent = pw.value + ' dBm';
  // La casilla sólo tiene sentido a 2,4 GHz y con SX1280 (o sin placa conectada todavía)
  $('#pa24Row').hidden = !(g24 && (!h || sx1280));
  $('#g24Warn').hidden = !g24;
  const missing = bands && band === undefined;
  const bw = $('#bandWarn');
  bw.hidden = !missing;
  if (missing)
    bw.textContent = T('La radio de esta placa ({0}) no tiene {1}: con esta frecuencia solo escuchará en su banda y no transmitirá.',
      h.radio, g24 ? '2,4 GHz' : 'sub-GHz');
  $('#preset option[value="g24"]').disabled = !!bands && bands.g24 === undefined;
  // 1625 kHz sólo existe en el SX1280 (sin placa conectada se deja elegir)
  const bwSel = $('[name="radio.bw"]');
  const o1625 = bwSel.querySelector('option[data-sx1280]');
  o1625.disabled = !!h && !sx1280;
  if (o1625.disabled && bwSel.value === '1625') bwSel.value = '812.5';
}

const SYMBOLS = [
  ['/', '[', 'Persona / caminante'], ['/', '>', 'Coche'], ['/', 'k', 'Furgoneta / pickup'],
  ['/', 'b', 'Bicicleta'], ['/', '<', 'Moto'], ['/', 'j', 'Jeep / 4x4'], ['/', 'R', 'Autocaravana'],
  ['/', 's', 'Barco'], ['/', 'Y', 'Velero'], ['/', "'", 'Avioneta'], ['/', 'O', 'Globo'],
  ['/', 'v', 'Furgón'], ['/', 'u', 'Camión'], ['/', '-', 'Casa'], ['/', '_', 'Estación meteo'],
  ['L', '#', 'Digi LoRa (L#)'], ['/', '#', 'Digipeater'], ['/', 'r', 'Repetidor / antena'],
  ['\\', '#', 'Digi con overlay'], ['/', 'y', 'Antena Yagi'],
];

const NUS = {
  service: '6e400001-b5a3-f393-e0a9-e50e24dcca9e',
  rx: '6e400002-b5a3-f393-e0a9-e50e24dcca9e', // escribimos aquí
  tx: '6e400003-b5a3-f393-e0a9-e50e24dcca9e', // notificaciones
};

const KISS_SVC = '00000001-ba2a-46c9-ae49-01b0961f68bb';  // el que anuncia el equipo con el TNC KISS
// iPhone y iPad (los iPad se presentan como Mac, pero con pantalla táctil)
const IOS = /iPhone|iPad|iPod/.test(navigator.userAgent) || (/Macintosh/.test(navigator.userAgent) && navigator.maxTouchPoints > 1);
const MOVIL = IOS || /Android/i.test(navigator.userAgent);

// Por qué no se puede conectar por Bluetooth, o por qué el equipo no sale en la lista
const bleHelp = {
  show(why) {
    const tips = {
      ios: [T('En iPhone y iPad ni Safari ni Chrome pueden usar el Bluetooth desde una web.'),
        T('Abre esta página con Bluefy, un navegador gratuito de la App Store que sí puede.')],
      no: [T('Abre esta página en Chrome. Si has llegado desde WhatsApp, Telegram o Facebook, usa su menú ⋮ → «Abrir en Chrome».'),
        T('Firefox no puede usar el Bluetooth. En Brave viene desactivado.')],
      off: [T('Enciende el Bluetooth y prueba otra vez.')],
      list: [
        T('Si el equipo está conectado a la app o a otro móvil, desconéctalo allí: solo admite una conexión y mientras tanto no aparece.'),
        ...(MOVIL ? [T('Enciende el Bluetooth y la ubicación del móvil, y da a Chrome los permisos de «Dispositivos cercanos» y «Ubicación» (Ajustes → Aplicaciones → Chrome → Permisos).')]
          : [T('Comprueba que el Bluetooth del ordenador está encendido.')]),
        T('Comprueba que el equipo está encendido, cerca y con el Bluetooth activado en su configuración.'),
        T('Se llama como tu indicativo («EA1ABC-7 Chirptenna») o, con el firmware 0.2.7 o anterior o sin indicativo, «Chirptenna APRS-XXXX». Tócalo en la lista y pulsa «Vincular». No hace falta emparejarlo antes en los ajustes del móvil.')],
    }[why];
    $('#bleTitle').textContent = why === 'list' ? T('¿No aparece tu equipo?') : why === 'off' ? T('El Bluetooth está apagado') : T('Este navegador no puede usar el Bluetooth');
    $('#bleTips').replaceChildren(...tips.map((t) => Object.assign(document.createElement('li'), { textContent: t })));
    $('#bleRetry').hidden = why === 'ios' || why === 'no';
    if (!$('#bleDlg').open) $('#bleDlg').showModal();
  },
};

// ------------------------------------------------------------------ transporte
class SerialTransport {
  async open(onLine) {
    this.port = await navigator.serial.requestPort();
    await this.port.open({ baudRate: 115200 });
    this.writer = this.port.writable.getWriter();
    this.enc = new TextEncoder();
    this.closed = false;
    (async () => {
      const dec = new TextDecoderStream();
      this.pipe = this.port.readable.pipeTo(dec.writable).catch(() => {});
      this.reader = dec.readable.getReader();
      let buf = '';
      try {
        while (!this.closed) {
          const { value, done } = await this.reader.read();
          if (done) break;
          buf += value;
          let i;
          while ((i = buf.indexOf('\n')) >= 0) { onLine(buf.slice(0, i)); buf = buf.slice(i + 1); }
        }
      } catch (e) { /* desconexión */ }
      app.onDisconnected();
    })();
  }
  async send(line) { await this.writer.write(this.enc.encode(line + '\n')); }
  async close() {
    this.closed = true;
    try { await this.reader?.cancel(); } catch {}
    // Hay que esperar a que el pipeTo suelte port.readable: si no, port.close() falla (en
    // silencio) y el puerto queda abierto, y el instalador de ESP32 ya no puede abrirlo.
    try { await this.pipe; } catch {}
    try { this.writer.releaseLock(); } catch {}
    try { await this.port.close(); } catch {}
  }
}

class BleTransport {
  async open(onLine) {
    this.dev = await navigator.bluetooth.requestDevice({
      // Por nombre o por servicio: el nombre va en un segundo paquete, que a veces no llega
      filters: [{ namePrefix: 'Chirptenna' }, { services: [KISS_SVC] }, { services: [NUS.service] }],
      optionalServices: [NUS.service],
    });
    this.dev.addEventListener('gattserverdisconnected', () => app.onDisconnected());
    const gatt = await this.dev.gatt.connect();
    const svc = await gatt.getPrimaryService(NUS.service);
    this.rx = await svc.getCharacteristic(NUS.rx);
    const tx = await svc.getCharacteristic(NUS.tx);
    const dec = new TextDecoder();
    let buf = '';
    tx.addEventListener('characteristicvaluechanged', (e) => {
      buf += dec.decode(e.target.value);
      let i;
      while ((i = buf.indexOf('\n')) >= 0) { onLine(buf.slice(0, i)); buf = buf.slice(i + 1); }
    });
    // Desde la 0.3.0 hay que emparejarse: aquí sale la ventana del PIN. A veces el primer intento falla
    try { await tx.startNotifications(); } catch (e) {
      await new Promise((ok) => setTimeout(ok, 2500));
      try { await tx.startNotifications(); } catch {
        gatt.disconnect();
        throw new Error(T('el equipo no ha aceptado el emparejamiento. El PIN de fábrica es 123456. Solo admite equipos nuevos 3 minutos después de encenderlo o de pulsar su botón. Si ya estaba emparejado, quítalo en los ajustes de Bluetooth y prueba otra vez.'));
      }
    }
    this.enc = new TextEncoder();
  }
  async send(line) {
    const data = this.enc.encode(line + '\n');
    for (let i = 0; i < data.length; i += 20) await this.rx.writeValueWithoutResponse(data.slice(i, i + 20));
  }
  async close() { this.dev?.gatt?.disconnect(); }
}

// WiFi (solo ESP32): el mismo JSON por WebSocket, ws://<ip>:81/ (activo con la API HTTP).
// Chrome deja abrir ws:// a una IP privada o a un nombre .local desde esta web https, tras
// pedir el permiso de «red local»; a otros nombres lo bloquea como contenido mixto.
class WifiTransport {
  async open(onLine, host, key) {
    const h = host.trim().replace(/^(wss?|https?):\/\//i, '').replace(/\/.*$/, '');
    const url = `ws://${/:\d+$/.test(h) ? h : h + ':81'}/${key ? '?key=' + encodeURIComponent(key) : ''}`;
    this.enc = new TextEncoder();
    let buf = '';
    await new Promise((resolve, reject) => {
      let ws, opened = false;
      try { ws = new WebSocket(url); } catch (e) { return reject(e); }
      ws.binaryType = 'arraybuffer';  // así llegan las líneas que no son UTF-8 válido
      const tm = setTimeout(() => { if (!opened) ws.close(); }, 8000);
      ws.onopen = () => { opened = true; clearTimeout(tm); this.ws = ws; resolve(); };
      ws.onmessage = (e) => {
        buf += typeof e.data === 'string' ? e.data : new TextDecoder().decode(e.data);
        let i;
        // la línea sale del búfer antes de tratarla: si falla, no se repite en la trama siguiente
        while ((i = buf.indexOf('\n')) >= 0) {
          const l = buf.slice(0, i);
          buf = buf.slice(i + 1);
          try { onLine(l); } catch (err) { console.warn('WiFi', err); }
        }
      };
      ws.onclose = () => {
        clearTimeout(tm);
        if (opened) { if (this.ws === ws) { this.ws = null; app.onDisconnected(); } }
        else reject(new Error(T('sin respuesta de {0}. Comprueba que estás en la misma red, que la API HTTP está activada, la clave, y que has dado permiso de red local.', h)));
      };
      ws.onerror = () => {};
    });
  }
  async send(line) { this.ws?.send(line + '\n'); }
  async close() { const w = this.ws; this.ws = null; w?.close(); }
}

// ------------------------------------------------------------------ app
const app = {
  t: null,
  config: null,
  hello: null,

  async connect(kind, host, key) {
    if (kind === 'serial' && !('serial' in navigator)) return alert(T('Tu navegador no soporta Web Serial. Usa Chrome o Edge en escritorio.'));
    if (kind === 'ble' && !navigator.bluetooth) return bleHelp.show(IOS ? 'ios' : 'no');
    try {
      this.t = kind === 'serial' ? new SerialTransport() : kind === 'wifi' ? new WifiTransport() : new BleTransport();
      await this.t.open((l) => this.onLine(l), host, key);
      this.setConn(true, kind === 'serial' ? 'USB' : kind === 'wifi' ? 'WiFi' : 'Bluetooth');
      this.vivo = false;
      await this.saluda();
      this.vigila(this.t, kind);
    } catch (e) {
      this.t = null;
      // NotFoundError: ha cerrado la lista sin elegir, o el navegador no ha podido ni buscar
      if (kind === 'ble' && e.name === 'NotFoundError') {
        const on = await navigator.bluetooth.getAvailability?.().catch(() => true);
        return bleHelp.show(on === false ? 'off' : 'list');
      }
      if (e.name !== 'NotFoundError') alert(T('No se pudo conectar: {0}', e.message));
    }
  },

  async saluda() {
    await this.cmd({ cmd: 'hello' });
    await this.cmd({ cmd: 'get' });
    await this.cmd({ cmd: 'status' });
  },

  // Abrir el puerto no quiere decir que haya un Chirptenna contestando: puede ser otro puerto, otro
  // firmware o una placa que sigue en modo de grabación. Se insiste una vez y, si no, se avisa.
  async vigila(t, kind) {
    const espera = (ms) => new Promise((ok) => setTimeout(ok, ms));
    await espera(2500);
    if (this.t !== t || this.vivo) return;
    try { await this.saluda(); } catch { return; }
    await espera(3500);
    if (this.t !== t || this.vivo) return;
    alert(kind === 'serial'
      ? T('El puerto está abierto, pero el equipo no responde. Si acabas de grabar el firmware, pulsa RST (o desenchufa y vuelve a enchufar) y conecta otra vez. Si sigue igual, elige otro puerto de la lista.')
      : T('Conectado, pero el equipo no responde. Reinícialo y conecta otra vez.'));
  },

  async disconnect() { await this.t?.close(); this.onDisconnected(); },

  onDisconnected() {
    if (!this.t) return;
    this.t = null;
    this.config = null;
    this.net = null;
    this.espera?.(null);
    sec.on(null);
    this.setConn(false);
    avisar('desconectado');
  },

  setConn(on, how) {
    const s = $('#connState');
    s.textContent = on ? T('Conectado ({0})', how) : T('Desconectado');
    s.className = 'pill ' + (on ? 'on' : 'off');
    $('#btnSerial').hidden = on; $('#btnBle').hidden = on; $('#btnWifi').hidden = on; $('#btnDisconnect').hidden = !on;
    $('#btnDfu').disabled = !on || this.t instanceof WifiTransport;  // el UF2 es de las nRF52 (por USB/BLE)
    $('#cfgForm').classList.toggle('disabled', !on);
    $('#needConn').hidden = on;
  },

  async cmd(obj) {
    if (!this.t) return;
    await this.t.send(JSON.stringify(obj));
  },

  // Manda la configuración y espera a que el equipo diga que la ha guardado: la 0.3.0 con «saved» y las
  // de antes al devolverla. El motivo de un error ya lo enseña onLine
  async saveCfg(config) {
    let fin;
    const p = new Promise((ok) => (fin = ok));
    this.espera = fin;
    await this.cmd({ cmd: 'set', config });
    const tm = setTimeout(() => fin(null), 8000);
    const r = await p;
    clearTimeout(tm);
    this.espera = null;
    if (r === null) toast('✖ ' + T('El equipo no ha confirmado que lo haya guardado: compruébalo'), true);
    return r === true;
  },

  onLine(line) {
    line = line.trim();
    if (!line.startsWith('{')) return;
    let m;
    try { m = JSON.parse(line); } catch { return; }
    switch (m.evt) {
      case 'hello':
        this.hello = m;
        if (!this.vivo) monitor.add('log', T('Conectado a {0}. Aquí saldrá lo que oiga y lo que transmita.', m.board));
        this.vivo = true;
        $('#devInfo').textContent = `${m.board} · radio ${m.radio} · fw ${m.version}`;
        updateBand();
        updateGps();
        $('#fwLang').value = m.lang === 'en' ? 'en' : 'es';  // actualizar sin cambiarle el idioma
        selectBoardFromDevice(m.board);
        if (m.admin) this.cmd({ cmd: 'sec' }); else sec.on(null);
        $('#cardNet').hidden = !m.wifi;  // WiFi e iGate: solo ESP32
        $('#btClassicHint').hidden = !m.btClassic;  // ESP32 original: KISS también por SPP
        $('#fwLang').dispatchEvent(new Event('change'));
        break;
      case 'config': {
        const first = !this.config;
        this.config = m.config; form.fill(m.config);
        if (!this.hello?.admin) this.espera?.(true);
        if (first) avisar('conectado', { callOk: form.callsignOk() });
        if (first) backup.offer();
        break;
      }
      case 'saved': this.espera?.(true); break;
      case 'sec': sec.on(m); break;
      case 'status': this.net = m.net; sec.learnKey(); monitor.status(m); netStatus(m.net); this.onStatus?.(m); break;
      case 'rx': monitor.add('rx', m.pkt, `${m.rssi.toFixed(0)} dBm · SNR ${m.snr.toFixed(1)}`); break;
      case 'tx': monitor.add('tx', m.pkt, m.kind); break;
      case 'log': monitor.add('log', m.msg); break;
      case 'ok': toast('✔ ' + T(m.msg || 'hecho')); break;
      case 'error': this.espera?.(false); sec.fail(); toast('✖ ' + T(m.msg || 'error'), true); avisar('error', { msg: m.msg || '' }); break;
    }
  },
};

// PIN, claves y quién puede administrar (firmware 0.3.0). Cada cosa se guarda al momento, aparte
// del formulario; por WiFi el equipo solo deja mirar
const sec = {
  d: null, said: '',
  on(m) {
    this.d = m;
    $('#cardSec').hidden = !m;
    for (const el of $$('[data-admin]')) el.hidden = !m;
    if (!m) { this.said = ''; this.asked = false; return; }
    if (this.said) { toast('✔ ' + this.said); this.said = ''; $('#secPin').value = $('#secAdd').value = ''; }
    const wifi = app.t instanceof WifiTransport, w = $('#secWarn');
    w.textContent = m.damaged ? T('Las claves del equipo están dañadas. Si apagar y encender no lo arregla, crea otras: habrá que emparejar los móviles de nuevo y repartir la clave nueva.')
      : m.mustPin ? T('Pon tu propio PIN para empezar: hasta que lo cambies, por Bluetooth el equipo no deja hacer nada más.')
      : m.pinDefault ? T('El PIN sigue siendo el de fábrica, 123456. Hasta que lo cambies no se puede encender la administración por radio.')
      : wifi ? T('Por WiFi solo se puede mirar: para cambiar algo de esta tarjeta, conecta por USB o Bluetooth.') : '';
    w.hidden = !w.textContent;
    if (m.mustPin && !this.asked) {
      this.asked = true;
      $('.tabs button[data-tab="config"]').click();
      $('#cardSec').scrollIntoView({ block: 'center' });
      $('#secPin').focus();
    }
    $('#secWifi').textContent = m.wifiKey && !wifi ? T('Clave de la WiFi y de la API (la crea el equipo, distinta en cada uno): {0}', m.wifiKey) : '';
    this.learnKey();
    $('#secCodeL').hidden = !m.screen;
    $('#secCode').checked = m.code;
    $('#secRemote').checked = m.remote;
    for (const id of ['#btnPin', '#secCode', '#btnPeer', '#btnUnpair', '#btnNewKeys']) $(id).disabled = wifi;
    $('#secRemote').disabled = wifi || (m.pinDefault && !m.remote);
    $('#btnNewKeys').hidden = !m.damaged;
    $('#btnCopyKey').hidden = !m.pub;
    $('#secKeys').textContent = m.fp ? T('Huella de la clave de este equipo: {0}', m.fp) : '';
    const rows = [...m.admins.map((p) => ['admin', p]), ...m.nodes.map((p) => ['node', p])].map(([role, p]) => {
      const r = document.createElement('p'), b = document.createElement('button');
      r.className = 'secrow';
      r.append(`${p.call} · ${role === 'admin' ? T('administra este equipo') : T('lo administra este equipo')} · ${p.fp} `);
      b.type = 'button';
      b.textContent = T('Quitar');
      b.disabled = wifi;
      b.onclick = () => confirm(T('¿Quitar {0}?', p.call)) && this.send({ cmd: 'peer', op: 'del', role, call: p.call }, T('Quitado: {0}', p.call));
      r.append(b);
      return r;
    });
    $('#secPeers').replaceChildren(...rows);
  },
  // Por USB o Bluetooth se apunta la clave con la dirección del equipo, para conectar luego por WiFi
  learnKey() {
    const n = app.net, k = this.d?.wifiKey;
    if (!k || !n || app.t instanceof WifiTransport) return;
    for (const h of [n.wifi?.up && n.wifi.ip, n.host]) if (h) wifiMem.set(h, k);
  },
  fail() { if (this.d) { this.said = ''; this.on(this.d); } },
  send(o, said) { this.said = said; return app.cmd(o); },
  init() {
    $('#btnPin').onclick = () => {
      const p = $('#secPin').value.trim();
      if (!/^\d{6}$/.test(p)) return alert(T('El PIN son 6 cifras.'));
      if (/^(\d)\1{5}$/.test(p) || '0123456789'.includes(p) || '9876543210'.includes(p)) return alert(T('Ese PIN es demasiado fácil.'));
      this.send({ cmd: 'pin', pin: p }, T('PIN cambiado'));
    };
    $('#secCode').onchange = (e) => this.send({ cmd: 'pincode', screen: e.target.checked }, T('Guardado'));
    $('#secRemote').onchange = (e) => this.send({ cmd: 'remote', on: e.target.checked }, e.target.checked ? T('Administración por radio encendida') : T('Administración por radio apagada'));
    $('#btnPeer').onclick = () => {
      const m = /^\s*([A-Za-z0-9]{3,6}(?:-\d{1,2})?)\s+([A-Za-z0-9_-]{43})\s*$/.exec($('#secAdd').value);
      if (!m) return alert(T('Pon el indicativo y la clave, separados por un espacio.'));
      this.send({ cmd: 'peer', op: 'add', role: $('#secRole').value, call: m[1].toUpperCase(), pub: m[2] }, T('Añadido: {0}. Compara la huella con la que enseña ese equipo.', m[1].toUpperCase()));
    };
    $('#btnCopyKey').onclick = () => {
      const c = app.config, call = c?.callsign ? c.callsign + (c.ssid ? '-' + c.ssid : '') : '';
      navigator.clipboard.writeText(`${call} ${this.d.pub}`.trim()).then(() => toast(T('Copiada')), () => toast(T('No se pudo copiar'), true));
    };
    $('#btnUnpair').onclick = () => confirm(T('¿Olvidar todos los móviles y ordenadores emparejados por Bluetooth?')) && this.send({ cmd: 'unpair' }, T('Olvidados'));
    $('#btnNewKeys').onclick = () => confirm(T('¿Crear claves nuevas? Las de ahora dejan de valer.')) && this.send({ cmd: 'newkeys' }, T('Claves nuevas creadas'));
  },
};

// Estado de la red (ESP32) en la tarjeta de WiFi e iGate
function netStatus(n) {
  const el = $('#netInfo');
  if (!n || !el) return;
  const w = n.wifi || {}, g = n.igate || {};
  const parts = [];
  if (!w.on) parts.push(T('WiFi apagado'));
  else if (w.up) parts.push(T('WiFi conectado: {0} ({1}), {2} dBm', w.ip, n.host, w.rssi));
  else parts.push(T('WiFi: conectando…'));
  if (g.on) parts.push(g.verified ? T('iGate validado en APRS-IS ({0} subidos, {1} bajados)', g.rfToIs, g.isToRf)
    : g.connected ? T('iGate conectado sin validar (revisa el passcode)') : T('iGate: conectando…'));
  if (n.kissClients) parts.push(T('{0} cliente(s) KISS TCP', n.kissClients));
  el.textContent = parts.join(' · ');
}

// Calibración de la batería: el multiplicador que usa el equipo es el guardado o, con 0, el
// ADC_MULTIPLIER de la variante. El firmware no lo dice, así que va aquí (sale de variants/*/variant.h).
const ADC_MULT = {
  heltec_mesh_node_t114: 4.916, nrf52_promicro_diy_tcxo: 1.73, nrf52_promicro_diy_nicerf_lr2021: 1.73,
  rak3401_lr2021: 1.73, rak4631: 1.73, 't-echo': 2.0,
  heltec_wireless_tracker: 5.1205, heltec_vision_master_t190: 5.047, 't-deck': 2.11,
};

async function calibrarBateria() {
  const info = $('#calInfo');
  const medida = parseFloat($('#calV').value);
  if (!app.t || !app.config) return (info.textContent = T('Conecta el equipo primero.'));
  if (!(medida >= 2.5 && medida <= 5)) return (info.textContent = T('Escribe la tensión del polímetro, entre 2,5 y 5 V.'));
  const guardado = app.config.battery?.multiplier > 0 ? app.config.battery.multiplier : 0;
  const actual = guardado || ADC_MULT[app.hello?.board];
  if (!actual) return (info.textContent = T('No sé el multiplicador de esta placa: escríbelo a mano.'));
  const s = await new Promise((ok) => {
    const t = setTimeout(() => { app.onStatus = null; ok(null); }, 3000);
    app.onStatus = (m) => { clearTimeout(t); app.onStatus = null; ok(m); };
    app.cmd({ cmd: 'status' });
  });
  const leida = s?.battery?.v;
  if (!(leida >= 1)) return (info.textContent = T('El equipo no lee tensión de batería: esta placa no tiene el divisor conectado o no lleva batería.'));
  const ratio = medida / leida;
  if (ratio < 0.5 || ratio > 2) return (info.textContent = T('El equipo marca {0} V y el polímetro {1} V: demasiada diferencia. Comprueba la medida.', leida.toFixed(2), medida.toFixed(2)));
  const nuevo = Math.round(actual * ratio * 1000) / 1000;
  form.set('battery.multiplier', nuevo);
  info.textContent = T('El equipo marcaba {0} V. Multiplicador {1} → {2}. Pulsa «Guardar en el equipo»; la lectura tarda unos segundos en asentarse.', leida.toFixed(2), actual, nuevo);
}

// ------------------------------------------------------------------ formulario
const form = {
  el: $('#cfgForm'),

  init() {
    const ssid = $('[name="ssid"]');
    const ssidHelp = { 0: '(ninguno)', 5: 'otras redes', 7: 'portátil', 9: 'coche', 10: 'internet/digi', 13: 'meteo', 14: 'camión' };
    for (let i = 0; i <= 15; i++) ssid.add(new Option(`-${i} ${ssidHelp[i] ? T(ssidHelp[i]) : ''}`, i));
    const sf = $('[name="radio.sf"]');
    for (let i = 7; i <= 12; i++) sf.add(new Option(i, i));
    for (const sel of $$('[data-symbol]'))
      for (const [t, s, n] of SYMBOLS) sel.add(new Option(`${T(n)}  (${t}${s})`, t + s));

    $('#preset').addEventListener('change', (e) => {
      const p = PRESETS[e.target.value];
      if (p) for (const k in p) this.set('radio.' + k, p[k]);
      document.body.classList.toggle('custom-radio', e.target.value === 'custom');
      updateBand();
    });
    $('[name="radio.freq"]').addEventListener('input', updateBand);
    $('[name="radio.pa24"]').addEventListener('change', updateBand);
    $('[name="gps.mode"]').addEventListener('change', updateGps);
    updateGps();
    $('[name="radio.power"]').addEventListener('input', (e) => ($('#powerOut').textContent = e.target.value + ' dBm'));
    $$('[name="opmode"]').forEach((r) => r.addEventListener('change', () => this.updateVisibility()));
    $('[name="callsign"]').addEventListener('input', () => this.updateVisibility());
    $('[name="tracker.smart"]').addEventListener('change', () => this.updateVisibility());
    $('[name="tracker.autoSymbol"]').addEventListener('change', () => this.updateVisibility());
    $('[name="battery.lowCut"]').addEventListener('change', () => this.updateVisibility());
    $('[name="battery.steps"]').addEventListener('change', () => this.updateVisibility());
    $('[name="digi.telem"]').addEventListener('change', () => this.updateVisibility());
    // Path: menú con los habituales; «Otro…» muestra el campo libre
    const pathIn = this.input('path'), pathSel = $('#pathPreset');
    const syncPath = () => {
      const v = pathIn.value.trim().toUpperCase().replace(/\s+/g, '');
      const known = [...pathSel.options].some((o) => o.value === v && v !== 'custom');
      if (known) pathSel.value = v;
      else pathSel.value = 'custom';
      $('#pathCustom').hidden = pathSel.value !== 'custom';
    };
    pathIn.addEventListener('input', syncPath);
    pathSel.addEventListener('change', () => {
      if (pathSel.value !== 'custom') pathIn.value = pathSel.value;
      $('#pathCustom').hidden = pathSel.value !== 'custom';
      if (pathSel.value === 'custom') pathIn.focus();
    });
    syncPath();
    $('#advanced').addEventListener('change', (e) => document.body.classList.toggle('advanced', e.target.checked));
    $('#btnGeo').addEventListener('click', () => {
      navigator.geolocation.getCurrentPosition((p) => {
        this.set('digi.lat', p.coords.latitude.toFixed(5));
        this.set('digi.lon', p.coords.longitude.toFixed(5));
        if (p.coords.altitude) this.set('digi.alt', Math.round(p.coords.altitude));
      }, (e) => alert(T('No se pudo obtener la ubicación: {0}', e.message)));
    });
    $('#btnCal').addEventListener('click', calibrarBateria);
    sec.init();
    this.el.addEventListener('submit', (e) => { e.preventDefault(); if (this.valid()) this.save(); });
  },

  // Un campo oculto fuera de límites no puede impedir guardar sin decir por qué: se lleva a su límite.
  // Los que se ven se señalan
  valid() {
    for (const el of $$('input[type="number"]', this.el)) {
      const v = el.validity;
      if (!v.rangeUnderflow && !v.rangeOverflow && !v.badInput) continue;
      if (el.offsetParent !== null) { el.reportValidity(); return false; }
      if (!v.badInput) el.value = v.rangeUnderflow ? el.min : el.max;
    }
    return true;
  },

  input(name) { return this.el.querySelector(`[name="${name}"]`); },

  set(name, v) {
    const el = this.input(name);
    if (!el) return;
    if (el.type === 'checkbox') el.checked = !!v;
    else if (el.dataset.hex !== undefined) el.value = Number(v).toString(16).toUpperCase();
    else el.value = v;
    el.dispatchEvent(new Event('input'));
  },

  fill(c) {
    const walk = (obj, prefix) => {
      for (const [k, v] of Object.entries(obj)) {
        const name = prefix + k;
        if (v && typeof v === 'object') walk(v, name + '.');
        else this.set(name, v);
      }
    };
    walk(c, '');
    // Un firmware (o una copia) anterior a la 0.3.0 no los trae: valen lo de fábrica, no apagados
    if (c.digi.on === undefined) this.set('digi.on', true);
    if (c.query?.on === undefined) this.set('query.on', true);
    this.set('digi.block', (c.digi.block || '').split(',').join(', '));
    const mode = c.tx ? c.mode : 'rx';
    $(`[name="opmode"][value="${mode}"]`).checked = true;
    $('#trkSymbol').value = c.tracker.table + c.tracker.symbol;
    $('#digiSymbol').value = c.digi.table + c.digi.symbol;
    const r = c.radio;
    const preset = Object.entries(PRESETS).find(([, p]) =>
      Math.abs(p.freq - r.freq) < 1e-4 && p.bw === r.bw && p.sf === r.sf && p.cr === r.cr);
    $('#preset').value = preset ? preset[0] : 'custom';
    updateBand();  // con todos los campos ya puestos (pa24 llega después que freq)
    updateGps();
    this.updateVisibility();
  },

  callsignOk() {
    const c = this.input('callsign').value.toUpperCase();
    return /^[A-Z0-9]{3,6}$/.test(c) && /\d/.test(c) && /[A-Z]/.test(c) && c !== 'NOCALL' && c !== 'N0CALL';
  },

  mode() { return $('[name="opmode"]:checked')?.value || 'tracker'; },

  updateVisibility() {
    // Sin indicativo válido sólo se puede elegir "Solo escucha"
    const ok = this.callsignOk();
    for (const r of $$('[name="opmode"]')) {
      if (r.value === 'rx') continue;
      r.disabled = !ok;
      r.closest('.mode').classList.toggle('locked', !ok);
      if (!ok && r.checked) $('[name="opmode"][value="rx"]').checked = true;
    }
    const m = this.mode();
    for (const el of $$('[data-show]')) el.hidden = !el.dataset.show.split(' ').includes(m);
    $('#licWarn').hidden = ok;
    // data-when="campo" o "!campo": mostrar según una casilla
    for (const el of $$('[data-when]')) {
      const w = el.dataset.when, neg = w.startsWith('!');
      const on = !!this.input(neg ? w.slice(1) : w)?.checked;
      el.hidden = neg ? on : !on;
    }
    // los firmwares anteriores a la 0.2.8 no tienen los dos escalones
    if (app.config?.battery?.steps === undefined) $('#lowSteps').hidden = true;
    for (const el of $$('[data-steps2]')) el.hidden = this.input('battery.steps').value !== '2';
    // ni la lista negra del digi
    const noBlock = !!app.config?.digi && app.config.digi.block === undefined;
    $('#digiBlock').hidden = $('#digiBlockHint').hidden = noBlock;
  },

  collect() {
    const out = {};
    for (const el of $$('[name]', this.el)) {
      if (!el.name.includes('.') && !['callsign', 'ssid', 'path'].includes(el.name)) continue;
      let v;
      // Vacío no es cero: un intervalo de 0 s sería transmitir sin parar. Se queda como estaba
      if (el.type === 'number' && el.value === '' && +el.min > 0) continue;
      if (el.type === 'checkbox') v = el.checked;
      else if (el.dataset.hex !== undefined) v = parseInt(el.value, 16) || 0x12;
      else if (el.dataset.symbol !== undefined) v = el.value;  // "/[" etc.
      else if (el.type === 'number' || el.type === 'range' || el.tagName === 'SELECT') v = el.value === '' ? 0 : Number(el.value);
      else v = el.value;
      if (el.name === 'callsign') v = v.toUpperCase().trim();
      const parts = el.name.split('.');
      let o = out;
      while (parts.length > 1) { const p = parts.shift(); o = o[p] ??= {}; }
      o[parts[0]] = v;
    }
    const m = this.mode();
    out.tx = m !== 'rx' && this.callsignOk();
    if (m !== 'rx') out.mode = m;
    const ts = $('#trkSymbol').value, ds = $('#digiSymbol').value;
    out.tracker.table = ts[0]; out.tracker.symbol = ts[1];
    out.digi.table = ds[0]; out.digi.symbol = ds[1];
    if (this.input('igate.passcode')?.value === '') out.igate.passcode = -1;  // sin passcode: solo recibe
    // msg.quick.0..5 -> lista (los nombres con número salen como objeto)
    if (out.msg?.quick) out.msg.quick = Object.keys(out.msg.quick).sort((a, b) => a - b).map((k) => out.msg.quick[k].trim());
    return out;
  },

  async save() {
    if (!app.t) return;
    const c = this.collect();
    if (this.mode() === 'digi' && !c.digi.useGps && !c.digi.lat && !c.digi.lon)
      return alert(T('Un digipeater fijo necesita latitud y longitud (o activa «Posición del GPS»).'));
    // lo mismo que acepta el equipo (blocklist.h): lo demás lo tiraría sin decir nada
    const calls = (c.digi.block || '').toUpperCase().split(/[\s,;]+/).filter(Boolean);
    const bad = calls.find((x) => x.length < 3 || x.length > 9 || !/^[A-Z0-9]+(-[A-Z0-9]+)?$/.test(x));
    if (bad) return alert(T('En la lista negra, «{0}» no es un indicativo.', bad));
    if (new Set(calls).size > 64) return alert(T('En la lista negra caben 64 estaciones como mucho.'));
    c.digi.block = calls.join(',');
    if (c.battery.lowCut && !(c.battery.resumeV >= c.battery.lowV + 0.0999))
      return alert(T('El umbral para volver a transmitir tiene que ser al menos 0,1 V más alto que el de cortar.'));
    // con margen: 3.4 - 0.1 no da exactamente 3.3
    if (c.battery.lowCut && c.battery.steps === 2 && !(c.battery.sleepV <= c.battery.lowV - 0.0999))
      return alert(T('El umbral para dormir tiene que ser al menos 0,1 V más bajo que el de dejar de transmitir.'));
    if (!(await app.saveCfg(c))) return;
    toast(T('Configuración guardada'));
    avisar('guardado');
  },
};

// ------------------------------------------------------------------ monitor
const monitor = {
  add(kind, text, meta = '') {
    const log = $('#log');
    const row = document.createElement('div');
    row.className = 'row ' + kind;
    const time = new Date().toLocaleTimeString();
    row.innerHTML = `<span class="t">${time}</span><span class="k">${kind.toUpperCase()}</span><span class="p"></span><span class="m"></span>`;
    row.querySelector('.p').textContent = text;
    row.querySelector('.m').textContent = meta;
    log.prepend(row);
    while (log.children.length > 300) log.lastChild.remove();
  },
  status(s) {
    const g = s.gps, b = s.battery, sen = s.sensor, c = s.counters;
    const tiles = [
      [T('Indicativo'), s.call], [T('Modo'), s.tx ? s.mode : T('solo RX')], [T('Radio'), s.radio],
      ['GPS', !g.on ? T('apagado') : g.fix ? `${g.sats} sat · ${g.speed?.toFixed(0) ?? 0} km/h` : T('buscando ({0})', g.sats)],
      [T('Batería'), b.pct >= 0 ? `${b.v.toFixed(2)} V · ${b.pct}%${b.low ? ' · ' + T('sin TX') : ''}` : '—'],
      [T('Sensor'), sen.type === 'none' ? '—' : `${sen.type} ${sen.t?.toFixed(1) ?? ''}°C ${sen.h != null ? sen.h.toFixed(0) + '%' : ''} ${sen.p?.toFixed(1) ?? ''} hPa`],
      ['RX / TX / Digi', `${c.rx} / ${c.tx} / ${c.digi}`], [T('En marcha'), fmtUptime(s.uptime)],
    ];
    // Firmware desde la 0.1.1 beta 2: uso del canal en la última hora
    if (s.air) tiles.splice(6, 0, [T('Canal (1 h)'), T('{0} % uso · tu TX {1} %', s.air.ch.toFixed(1), s.air.tx.toFixed(1))]);
    $('#stats').innerHTML = tiles.map(([k, v]) => `<div class="tile"><span>${k}</span><b></b></div>`).join('');
    $$('#stats .tile b').forEach((el, i) => (el.textContent = tiles[i][1]));
  },
};

function fmtUptime(s) {
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60);
  return h ? `${h} h ${m} min` : `${m} min`;
}

function toast(msg, bad) {
  const t = document.createElement('div');
  t.className = 'toast' + (bad ? ' bad' : '');
  t.textContent = msg;
  document.body.append(t);
  setTimeout(() => t.remove(), 3000);
}

// ------------------------------------------------------------------ instalar
let manifest = null;           // el de la versión elegida
let fwBase = 'firmware/';      // y la carpeta de sus ficheros

// Cada placa: [nombre, pantalla, GPS integrado]. Pantalla: o = OLED, e = e-ink, c = a color,
// k = a color con teclado, '' = sin pantalla. El manifest solo trae el nombre del firmware.
const BOARD_INFO = {
  rak4631: ['RAK4631 WisBlock', '', 0], rak3401_lr2021: ['RAK3401 + LR2021 (Jentastic)', '', 0],
  nrf52_promicro_diy_tcxo: ['Pro Micro DIY (SX1262 / LR1121 / SX1280)', '', 0],
  nrf52_promicro_diy_nicerf_lr2021: ['Pro Micro DIY + NiceRF LR2021', '', 0],
  't-echo': ['LilyGO T-Echo', 'e', 1], heltec_mesh_node_t114: ['Heltec Mesh Node T114', 'c', 0],
  heltec_v1: ['Heltec WiFi LoRa 32 V1', 'o', 0], heltec_v2: ['Heltec WiFi LoRa 32 V2', 'o', 0],
  heltec_v2_1: ['Heltec WiFi LoRa 32 V2.1', 'o', 0], heltec_v3: ['Heltec WiFi LoRa 32 V3', 'o', 0],
  heltec_v4: ['Heltec WiFi LoRa 32 V4', 'o', 0],
  tlora_v1: ['LilyGO T-LoRa V1', 'o', 0], tlora_v1_3: ['LilyGO T-LoRa V1.3', 'o', 0], tlora_v2: ['LilyGO T-LoRa V2', 'o', 0],
  tlora_v2_1_16: ['LilyGO T3 V2.1 1.6', 'o', 0], tlora_v2_1_18: ['LilyGO T3 V2.1 1.8 (SX1280)', 'o', 0],
  tlora_t3s3_v1: ['LilyGO T3-S3', 'o', 0],
  tbeam: ['LilyGO T-Beam v1.x', 'o', 1], tbeam_v07: ['LilyGO T-Beam v0.7', 'o', 1],
  tbeam_s3_core: ['LilyGO T-Beam S3 Core', 'o', 1], t_beam_1w: ['LilyGO T-Beam 1W', 'o', 1],
  nano_g1: ['B&Q Nano G1', 'o', 0], nano_g1_explorer: ['B&Q Nano G1 Explorer', 'o', 0],
  station_g1: ['B&Q Station G1', 'o', 0], station_g2: ['B&Q Station G2', 'o', 0], station_g3: ['B&Q Station G3', 'o', 0],
  rak11200: ['RAK11200 WisBlock', '', 0], rak3312: ['RAK3312 WisBlock', '', 0], thinknode_m2: ['Elecrow ThinkNode M2', 'o', 0],
  eora_s3: ['CDEBYTE EoRa-S3', 'o', 0], eora_hub: ['CDEBYTE EoRa Hub', 'o', 0], icarus: ['Icarus', 'o', 0],
  dreamcatcher: ['Othernet Dreamcatcher', '', 0], bpi_picow_s3: ['Banana Pi PicoW-S3', '', 0],
  link32_s3_v1: ['Link32 S3', 'o', 0], nugget_s3_lora: ['Nugget S3 LoRa', 'o', 0], seeed_xiao_s3: ['Seeed XIAO ESP32-S3', '', 0],
  heltec_wireless_paper: ['Heltec Wireless Paper', 'e', 0],
  heltec_wireless_tracker: ['Heltec Wireless Tracker V1.1', 'c', 1], heltec_wireless_tracker_v2: ['Heltec Wireless Tracker V2', 'c', 1],
  heltec_vision_master_t190: ['Heltec Vision Master T190', 'c', 0], 't-deck': ['LilyGO T-Deck', 'k', 0],
  'tlora-pager': ['LilyGO T-LoRa Pager', 'k', 1],
};
const boardInfo = (b) => BOARD_INFO[b.name] || [b.label || b.name, '', 0];
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);

// En la lista: el nombre y, si la tiene, qué pantalla especial lleva
function boardLabel(b) {
  if (b.label) return b.label;
  const [n, k] = boardInfo(b);
  const tag = { c: T('pantalla a color'), e: T('pantalla e-ink'), k: T('pantalla a color y teclado') }[k];
  return tag ? `${n} · ${tag}` : n;
}

function boardTags(b) {
  const [, k, gps] = boardInfo(b);
  const t = [[ESP_CHIP[b.arch] || 'nRF52', '']];
  if (k === 'o') t.push(['OLED', '']);
  if (k === 'e') t.push([T('E-ink'), 't-e']);
  if (k === 'c' || k === 'k') t.push([T('A color'), 't-c']);
  if (k === 'k') t.push([T('Teclado'), 't-k']);
  if (gps) t.push(['GPS', 't-g']);
  return t.map(([x, c]) => `<span class="${c}">${x}</span>`).join('');
}

// Cuadrícula de placas con su dibujo, filtros y buscador. Elegir una cambia el <select> (que sigue
// siendo el que manda) y lanza su «change». «Ver como lista» deja solo el <select>; se recuerda.
const boardFilter = { chip: '', f: new Set(), q: '' };
function boardPasses(b) {
  const [n, k, gps] = boardInfo(b), f = boardFilter.f, esp = (b.arch || '').startsWith('esp32');
  if (boardFilter.chip === 'nrf' && esp) return false;
  if (boardFilter.chip === 'esp' && !esp) return false;
  if (f.has('pant') && !k) return false;
  if (f.has('c') && k !== 'c' && k !== 'k') return false;
  if (f.has('e') && k !== 'e') return false;
  if (f.has('k') && k !== 'k') return false;
  if (f.has('g') && !gps) return false;
  const q = boardFilter.q.trim().toLowerCase();
  return !q || `${n} ${b.name}`.toLowerCase().includes(q);
}
function renderBoardGrid() {
  if (!manifest) return;
  const cur = $('#boardSelect').value, vis = manifest.boards.filter(boardPasses);
  $('#boardCount').textContent = T('{0} de {1} placas', vis.length, manifest.boards.length);
  const grupos = [[false, T('nRF52840')], [true, T('ESP32 y ESP32-S3 · WiFi e iGate')]];
  let h = '';
  for (const [esp, tit] of grupos) {
    const l = vis.filter((b) => (b.arch || '').startsWith('esp32') === esp)
      .sort((a, b) => boardInfo(a)[0].localeCompare(boardInfo(b)[0]));
    if (!l.length) continue;
    h += `<div class="board-group">${tit}</div><div class="board-grid">` + l.map((b) =>
      `<button type="button" class="board-card" data-board="${b.name}" aria-pressed="${b.name === cur}">` +
      `${PLACA_SVG(b.name)}<b>${esc(boardInfo(b)[0])}</b><span class="board-tags">${boardTags(b)}</span></button>`).join('') + '</div>';
  }
  $('#boardGrid').innerHTML = h || `<p class="hint">${T('Ninguna placa cumple los filtros.')}</p>`;
  const b = selectedBoard();
  $('#boardChosen').innerHTML = b && !$('#boardPicker').hidden ? T('Elegida: <b>{0}</b>', esc(boardInfo(b)[0])) : '';
}
function setBoardView(lista) {
  $('#boardPicker').hidden = lista;
  $('#boardListLabel').hidden = !lista;
  $('#boardView').textContent = lista ? T('Ver con dibujos') : T('Ver como lista');
  try { localStorage.setItem('vistaPlacas', lista ? 'lista' : 'dibujos'); } catch { /* sin almacenamiento */ }
  renderBoardGrid();
}
function initBoardGrid() {
  $('#boardGrid').addEventListener('click', (e) => {
    const c = e.target.closest('.board-card');
    if (!c) return;
    $('#boardSelect').value = c.dataset.board;
    $('#boardSelect').dispatchEvent(new Event('change'));
    try { localStorage.setItem('placa', c.dataset.board); } catch { /* sin almacenamiento */ }
  });
  $$('#boardChip button').forEach((btn) => btn.addEventListener('click', () => {
    boardFilter.chip = btn.dataset.v;
    $$('#boardChip button').forEach((x) => x.classList.toggle('on', x === btn));
    renderBoardGrid();
  }));
  $$('.fchip').forEach((btn) => btn.addEventListener('click', () => {
    const f = boardFilter.f, k = btn.dataset.f;
    f.has(k) ? f.delete(k) : f.add(k);
    btn.classList.toggle('on', f.has(k));
    renderBoardGrid();
  }));
  $('#boardSearch').addEventListener('input', (e) => { boardFilter.q = e.target.value; renderBoardGrid(); });
  $('#boardView').addEventListener('click', () => setBoardView(!$('#boardPicker').hidden));
  let v = null;
  try { v = localStorage.getItem('vistaPlacas'); } catch { /* sin almacenamiento */ }
  setBoardView(v === 'lista');
}

function selectedBoard() {
  return manifest?.boards.find((b) => b.name === $('#boardSelect').value);
}

// Ficheros de la placa elegida en el idioma elegido (manifest antiguo: solo español)
function selectedFirmware() {
  const b = selectedBoard(), lang = $('#fwLang').value;
  if (!b) return null;
  return b.langs ? b.langs[lang] || null : lang === 'es' ? b : null;
}

// Estable o beta: solo se ofrece si hay una beta más nueva. No se recuerda: al volver a entrar
// sale otra vez la estable
async function initBeta(upd) {
  if (!manifest.beta) return;
  const sel = $('#fwVer'), all = { stable: [manifest, 'firmware/'] };
  try {
    all.beta = [await (await fetch('firmware/beta/manifest.json', { cache: 'no-store' })).json(), 'firmware/beta/'];
  } catch { return; }
  sel.options[0].textContent = T('Estable {0} (recomendada)', manifest.version);
  sel.options[1].textContent = T('Beta {0} (de prueba)', all.beta[0].version);
  sel.value = 'stable';
  sel.addEventListener('change', () => {
    [manifest, fwBase] = all[sel.value];
    $('#betaNote').hidden = sel.value !== 'beta';
    upd();
    renderBoardGrid();
  });
  $('#fwVerLabel').hidden = false;
}

async function loadBoards() {
  const sel = $('#boardSelect');
  $('#fwLang').value = I18N.lang === 'en' ? 'en' : 'es';
  try {
    manifest = await (await fetch('firmware/manifest.json', { cache: 'no-store' })).json();
    sel.innerHTML = '';
    const lista = manifest.boards.map((b) => [boardLabel(b), b.name]);
    lista.sort((a, b) => a[0].localeCompare(b[0]));
    for (const [l, n] of lista) sel.add(new Option(l, n));
    let guardada = null;
    try { guardada = localStorage.getItem('placa'); } catch { /* sin almacenamiento */ }
    if (guardada && manifest.boards.some((b) => b.name === guardada)) sel.value = guardada;
    const upd = () => {
      const f = selectedFirmware(), b = selectedBoard();
      const esp = (b?.arch || '').startsWith('esp32');
      $$('.nrf-only').forEach((el) => (el.hidden = esp));
      $('#espCard').hidden = !esp;
      if (esp) return espSetup(b, f);
      if (f) {
        $('#dlLink').href = fwBase + f.file;
        $('#dlLink').textContent = T('Descargar {0} (v{1})', f.file, manifest.version);
      } else {
        $('#dlLink').removeAttribute('href');
        $('#dlLink').textContent = T('No hay firmware en ese idioma para esta placa');
      }
    };
    sel.addEventListener('change', () => {
      upd();
      renderBoardGrid();
      try { localStorage.setItem('placa', sel.value); } catch { /* sin almacenamiento */ }
    });
    $('#fwLang').addEventListener('change', upd);
    upd();
    initBoardGrid();
    initBeta(upd);
  } catch {
    sel.innerHTML = `<option>${T('No hay firmware publicado todavía')}</option>`;
    $('#dlLink').removeAttribute('href');
    $('#btnUpdate').disabled = true;
  }
}

// ESP32: se instala con ESP Web Tools (copia fija en vendor/, se carga solo al elegir una placa ESP32).
// El manifiesto se hace aquí con la URL completa del .factory.bin, que va en la dirección 0x0.
// Sin «Erase device» solo se escribe hasta el final del firmware: la configuración (LittleFS,
// más adelante en la flash) se conserva.
const ESP_CHIP = { esp32: 'ESP32', esp32s3: 'ESP32-S3', esp32c3: 'ESP32-C3', esp32c6: 'ESP32-C6' };
let espTools = null, espManifestUrl = null;
function espSetup(b, f) {
  const dl = $('#dlEsp');
  if (!f?.factory) {
    dl.removeAttribute('href');
    dl.textContent = T('No hay firmware en ese idioma para esta placa');
    $('#espInstall').removeAttribute('manifest');
    return;
  }
  dl.href = fwBase + f.factory;
  dl.textContent = T('Descargar {0} (v{1})', f.factory, manifest.version);
  const m = {
    name: 'Chirptenna LoRa APRS', version: manifest.version, new_install_prompt_erase: true,
    builds: [{ chipFamily: ESP_CHIP[b.arch] || 'ESP32',
      parts: [{ path: new URL(fwBase + f.factory, location.href).href, offset: 0 }] }],
  };
  if (espManifestUrl) URL.revokeObjectURL(espManifestUrl);
  espManifestUrl = URL.createObjectURL(new Blob([JSON.stringify(m)], { type: 'application/json' }));
  $('#espInstall').setAttribute('manifest', espManifestUrl);
  espTools ??= import('./vendor/esp-web-tools/install-button.js')
    .catch(() => { espTools = null; toast(T('No se pudo cargar el instalador de ESP32 (¿sin Internet?)'), true); });
}

// El instalador de ESP32 abre el puerto por su cuenta: si la web tiene la placa conectada por
// USB, se desconecta al pulsar «Instalar firmware» (mientras se elige el puerto ya ha terminado).
$('#espInstall').addEventListener('click', () => {
  if (app.t instanceof SerialTransport) app.disconnect();
}, true);

function selectBoardFromDevice(name) {
  const sel = $('#boardSelect');
  if ([...sel.options].some((o) => o.value === name)) { sel.value = name; sel.dispatchEvent(new Event('change')); }
}

const updater = {
  firmware: null,
  setMsg(p, msg) {
    $('#updBox').hidden = false;
    if (p != null) $('#updBar').value = p;
    $('#updMsg').textContent = msg;
  },
  async get(f) {
    const r = await fetch(fwBase + f, { cache: 'no-store' });
    if (!r.ok) throw new Error(T('no se ha podido descargar {0} ({1})', f, r.status));
    return new Uint8Array(await r.arrayBuffer());
  },
  // Paso 1: descarga el firmware y reinicia la placa en el bootloader serie
  async start() {
    if (!('serial' in navigator)) return alert(T('Necesitas Chrome o Edge en escritorio (Web Serial).'));
    const b = selectedFirmware();
    if (!b?.bin || !b?.dat) return alert(T('No hay paquete de actualización para esta placa.'));
    const clean = $('#updClean').checked;
    if (clean && !(app.t instanceof SerialTransport && app.config))
      return alert(T('Para la actualización limpia, conecta antes la placa por USB: hay que leer sus ajustes para guardarlos.'));
    if (clean && !confirm(T('Se guardarán tus ajustes (también se descarga un .json), se borrará la memoria del equipo y se grabará el firmware. ¿Seguir?')))
      return;
    try {
      this.setMsg(0, T('Descargando firmware…'));
      const [bin, dat] = await Promise.all([this.get(b.bin), this.get(b.dat)]);
      if (!NrfDfu.check(bin, dat)) throw new Error(T('el firmware descargado está incompleto; no se ha tocado la placa. Prueba otra vez'));
      this.firmware = { bin, dat };
      if (clean) {
        backup.save(app.config, app.hello?.board);
        this.setMsg(0, T('Ajustes guardados. Borrando la memoria y reiniciando en modo actualización…'));
        await NrfDfu.enterBootloader(null, app, { erase: true });
      } else if (app.t instanceof SerialTransport) {
        this.setMsg(0, T('Reiniciando la placa en modo actualización…'));
        await NrfDfu.enterBootloader(null, app);
      } else {
        this.setMsg(0, T('Elige el puerto de la placa (el de Chirptenna APRS)…'));
        const port = await navigator.serial.requestPort();
        await NrfDfu.enterBootloader(port);
      }
      this.setMsg(0, T('Listo. Pulsa «2 · Elegir el puerto del bootloader» y selecciona el puerto nuevo que aparece.'));
      $('#btnPickBoot').hidden = false;
    } catch (e) {
      if (e.name !== 'NotFoundError') this.setMsg(0, T('Error: {0}', e.message));
    }
  },
  // Paso 2: el bootloader aparece como otro puerto; el navegador exige elegirlo a mano
  async flash() {
    try {
      const port = await navigator.serial.requestPort();
      $('#btnPickBoot').hidden = true;
      await NrfDfu.flash(port, this.firmware.bin, this.firmware.dat, (p, msg) => this.setMsg(p, msg));
      toast(T('Firmware actualizado'));
      if (backup.get()) {
        this.setMsg(1, T('Firmware actualizado. Espera unos segundos a que arranque y pulsa «3 · Restaurar ajustes»: elige el puerto de la placa y se cargarán tus ajustes.'));
        $('#btnRestore').hidden = false;
      }
    } catch (e) {
      if (e.name === 'NotFoundError') return;
      this.setMsg(null, T('Error: {0}. Si la placa no arranca, usa la instalación por .uf2.', e.message));
      $('#btnPickBoot').hidden = false;
    }
  },
};

// ------------------------------------------------------------ copia de ajustes (actualización limpia)
// Antes de borrar se guarda la configuración en el navegador (y se descarga un .json por si acaso).
// Al volver a conectar la placa tras grabar, se ofrece cargarla de nuevo.
const BACKUP_KEY = 'chirp.backup';
const backup = {
  get() { try { return JSON.parse(localStorage.getItem(BACKUP_KEY)); } catch { return null; } },
  save(config, board) {
    const b = { config, board, date: new Date().toISOString() };
    localStorage.setItem(BACKUP_KEY, JSON.stringify(b));
    const call = (config.callsign || 'equipo').replace(/[^A-Za-z0-9-]/g, '');
    const blob = new Blob([JSON.stringify(config, null, 2)], { type: 'application/json' });
    Object.assign(document.createElement('a'), {
      href: URL.createObjectURL(blob), download: `chirptenna-aprs-ajustes-${call}-${b.date.slice(0, 10)}.json`,
    }).click();
  },
  clear() { localStorage.removeItem(BACKUP_KEY); },
  // Llamado con la primera configuración que manda la placa al conectar
  async offer() {
    const b = this.get();
    if (!b?.config) return;
    if (b.board && app.hello?.board && b.board !== app.hello.board) {
      if (!confirm(T('Hay ajustes guardados de otra placa ({0}). ¿Cargarlos en esta ({1}) de todas formas?', b.board, app.hello.board))) return;
    } else if (!confirm(T('Hay ajustes guardados antes de la actualización ({0}). ¿Cargarlos en el equipo?', new Date(b.date).toLocaleString()))) {
      if (confirm(T('¿Descartar esa copia? (El .json descargado sigue en tu ordenador.)'))) this.clear();
      return;
    }
    if (!(await app.saveCfg(b.config))) return;  // la copia se queda: se ofrecerá otra vez
    this.clear();
    $('#btnRestore').hidden = true;
    toast(T('Ajustes restaurados'));
  },
};

// ------------------------------------------------------------------ arranque
$$('.tabs button').forEach((b) => b.addEventListener('click', () => {
  $$('.tabs button').forEach((x) => x.classList.toggle('active', x === b));
  $$('.tab').forEach((t) => t.classList.toggle('active', t.id === 'tab-' + b.dataset.tab));
  avisar('pestana', { tab: b.dataset.tab, conectado: !!app.t });
}));
$('#btnSerial').onclick = () => app.connect('serial');
$('#btnBle').onclick = () => app.connect('ble');
$('#bleRetry').onclick = () => { $('#bleDlg').close(); app.connect('ble'); };
$('#bleClose').onclick = () => $('#bleDlg').close();
// En el móvil el USB no sirve para esto: el botón destacado y primero es el del Bluetooth
if (MOVIL) {
  $('#btnSerial').classList.remove('primary');
  $('#btnBle').classList.add('primary');
  $('#btnWifi').after($('#btnSerial'));
}
// WiFi: la última IP (o nombre .local) y la clave de cada equipo; se recuerdan en este navegador
const wifiMem = {
  KEY: 'chirp.wifi',
  id: (h) => String(h || '').trim().toLowerCase().replace(/^\w+:\/\//, '').replace(/\/.*$/, '').replace(/:81$/, ''),
  load() {
    let w = {};
    try { w = JSON.parse(localStorage.getItem(this.KEY)) || {}; } catch {}
    const keys = Object.assign(Object.create(null), w.keys);
    if (w.key && w.host) keys[this.id(w.host)] ??= w.key;  // antes se guardaba una sola
    return { host: w.host || '', keys };
  },
  get(h) { return this.load().keys[this.id(h)] || ''; },
  set(h, key, last) {
    const w = this.load();
    if (key) w.keys[this.id(h)] = key; else delete w.keys[this.id(h)];
    if (last) w.host = h;
    try { localStorage.setItem(this.KEY, JSON.stringify(w)); } catch {}
  },
};
$('#btnWifi').onclick = () => {
  const { host } = wifiMem.load();
  $('#wifiHost').value = host;
  $('#wifiKey').value = wifiMem.get(host);
  $('#wifiDlg').showModal();
};
$('#wifiHost').onchange = (e) => ($('#wifiKey').value = wifiMem.get(e.target.value));
$('#wifiCancel').onclick = () => $('#wifiDlg').close();
$('#wifiForm').onsubmit = (e) => {
  e.preventDefault();
  const host = $('#wifiHost').value.trim(), key = $('#wifiKey').value.trim();
  if (!host) return;
  wifiMem.set(host, key, true);
  $('#wifiDlg').close();
  app.connect('wifi', host, key);
};
$('#btnDisconnect').onclick = () => app.disconnect();
$('#btnDfu').onclick = () => app.cmd({ cmd: 'dfu', mode: 'uf2' });
$('#btnUpdate').onclick = () => updater.start();
$('#btnPickBoot').onclick = () => updater.flash();
$('#btnRestore').onclick = () => app.connect('serial');
$('#btnReload').onclick = () => app.cmd({ cmd: 'get' });
$('#btnFactory').onclick = () => confirm(T('¿Borrar toda la configuración del equipo?')) && app.cmd({ cmd: 'factory' });
$('#btnBeacon').onclick = () => app.cmd({ cmd: 'beacon' });
$('#btnStatus').onclick = () => app.cmd({ cmd: 'status' });
$('#btnClear').onclick = () => ($('#log').innerHTML = '');
$('#btnExport').onclick = () => {
  const blob = new Blob([JSON.stringify(form.collect(), null, 2)], { type: 'application/json' });
  const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(blob), download: 'chirptenna-aprs-config.json' });
  a.click();
};
$('#importFile').onchange = async (e) => {
  const f = e.target.files[0];
  if (f) try { form.fill(JSON.parse(await f.text())); } catch { alert(T('Ese fichero no es una configuración de Chirptenna.')); }
};
$('#msgForm').onsubmit = (e) => {
  e.preventDefault();
  app.cmd({ cmd: 'msg', to: $('#msgTo').value.toUpperCase(), text: $('#msgText').value });
  $('#msgText').value = '';
};
setInterval(() => app.t && $('#tab-monitor').classList.contains('active') && app.cmd({ cmd: 'status' }), 5000);

form.init();
loadBoards();
// Tema claro / oscuro: sigue al sistema hasta que se pulsa ◐, entonces se guarda
$('#btnTheme')?.addEventListener('click', () => {
  const root = document.documentElement;
  const dark = root.dataset.theme ? root.dataset.theme === 'dark' : matchMedia('(prefers-color-scheme: dark)').matches;
  root.dataset.theme = dark ? 'light' : 'dark';
  try { localStorage.setItem('tema', root.dataset.theme); } catch {}
});

window.chirptenna = { app, form, monitor }; // para depurar desde la consola
