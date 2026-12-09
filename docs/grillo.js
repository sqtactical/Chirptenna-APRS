// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
//
// Cricky, el grillo asistente (guiño a Clippy, como en Chirptenna VNA).
// Reglas de convivencia: habla solo cuando haces algo (nunca por tiempo), no bloquea nada,
// se cierra de un clic y se puede silenciar para siempre. Clic en el grillo: repite su último
// consejo o, si no hay, uno sobre la pestaña en la que estás.
// Escucha los eventos «chirp» que lanza app.js y los cambios del formulario; no toca nada.
(() => {
  const NOMBRE = 'Cricky';
  const CLAVE = 'grillo';
  const IMG = 'img/grillo/';
  const q = (s) => document.querySelector(s);
  const campo = (n) => q(`[name="${n}"]`);
  const modo = () => q('[name="opmode"]:checked')?.value || 'tracker';

  // ---------- qué dice ----------
  const PESTANA = {
    flash: () => ({ id: 'tab-flash', img: 'flasheo', texto: T('Elige tu placa con el mismo nombre que en Meshtastic. Si ya lleva Chirptenna APRS, «Actualizar firmware» y listo. Si no, la «Primera instalación»: doble pulsación de RESET y arrastras el .uf2.') }),
    config: (con) => con
      ? { id: 'tab-config', img: 'lupa', texto: T('Lo básico es arriba: indicativo, SSID, modo y región. Lo demás viene bien de fábrica. Cuando acabes, «Guardar en el equipo».') }
      : { id: 'tab-config-sin', img: 'portatil', texto: T('Para configurar, conecta la placa con «Conectar USB» (Chrome o Edge) o «Conectar Bluetooth». Leo lo que tiene y lo cambias aquí.') },
    monitor: (con) => con
      ? { id: 'tab-monitor', img: 'rx', texto: T('RX es lo que oye el equipo, TX lo que envía y LOG lo que cuenta. «Baliza ahora» manda tu posición para probar.') }
      : { id: 'tab-monitor-sin', img: 'rx', texto: T('Aquí verás lo que oye y envía el equipo en directo. Conéctalo primero.') },
  };

  const MODO = {
    tracker: { id: 'modo-tracker', img: 'tracker', texto: T('Tracker: envía tu posición. Con SmartBeaconing manda más a menudo cuando vas rápido o giras, y casi nada si estás parado.') },
    digi: { id: 'modo-digi', img: 'digi', texto: T('Digipeater: repite a los demás desde un sitio fijo. Pon su posición («Usar mi ubicación» ayuda) y deja marcado WIDE1-1.') },
    tracker_digi: { id: 'modo-td', img: 'digi', texto: T('Tracker + Digi: te mueves y además repites a los de alrededor que piden WIDE1-1. Va bien en el coche o en casa si hay poca cobertura.') },
    rx: { id: 'modo-rx', img: 'rx', texto: T('Solo escucha: no transmite nunca. Sirve para ver la red sin licencia o para vigilar la frecuencia.') },
  };

  const PATH = {
    'WIDE1-1': { id: 'path-1', img: 'cara-consejo', texto: T('1 salto: te repite el digi más cercano y de ahí al iGate. Lo normal casi siempre.') },
    'WIDE1-1,WIDE2-1': { id: 'path-2', img: 'cara-consejo', texto: T('2 saltos: uno más por los digis grandes. Bien si el iGate más cercano te queda lejos.') },
    'WIDE1-1,WIDE2-2': { id: 'path-3', img: 'cara-aviso', texto: T('3 saltos: solo para monte o zonas sin cobertura. Cada salto vuelve a ocupar la frecuencia para todos.') },
    '': { id: 'path-0', img: 'cara-nota', texto: T('Directo: nadie te repite. Útil si tienes un iGate al lado o para hacer pruebas.') },
  };

  // Suma los saltos que pide un path a mano: WIDE1-1 = 1, WIDE2-2 = 2…
  function saltos(p) {
    return p.toUpperCase().split(',').reduce((s, h) => {
      const m = /^WIDE(\d)-(\d)$/.exec(h.trim());
      return s + (m ? +m[2] : 0);
    }, 0);
  }

  function avisoSsid() {
    const s = +campo('ssid')?.value, m = modo();
    if ((m === 'digi') && [7, 9, 14].includes(s))
      return T('Para un digi se suele usar SSID -10 o ninguno; el -{0} es de móvil.', s);
    if ((m === 'tracker' || m === 'tracker_digi') && s === 10)
      return T('El -10 se suele usar para digis e iGates; para un tracker, -7 a pie o -9 en coche.');
    return '';
  }

  // Mensaje del modo y, si el SSID no casa, el aviso detrás
  const conSsid = (t) => { const a = avisoSsid(); return a ? t + ' ' + T('Por cierto:') + ' ' + a.charAt(0).toLowerCase() + a.slice(1) : t; };

  function porCambio(el) {
    const n = el.name || el.id;
    switch (n) {
      case 'opmode': {
        const m = MODO[el.value];
        return m && { ...m, texto: conSsid(m.texto) };
      }
      case 'ssid': {
        const a = avisoSsid();
        return a && { id: 'ssid-' + el.value, img: 'cara-consejo', texto: a };
      }
      case 'pathPreset':
        if (el.value === 'custom') return { id: 'path-otro', img: 'cara-nota', texto: T('Escribe el path separado por comas, por ejemplo WIDE1-1,WIDE2-1. Sin espacios.') };
        return PATH[el.value];
      case 'path': {
        const n2 = saltos(el.value);
        if (n2 > 3) return { id: 'path-largo', img: 'cara-peligro', texto: T('Ese path pide {0} saltos y satura la red. Más allá de WIDE1-1,WIDE2-2 suele estar mal visto.', n2) };
        return null;
      }
      case 'preset':
        if (el.value === 'g24') return { id: 'preset-24', img: 'cara-aviso', texto: T('2,4 GHz es experimental: solo te oirán otros equipos de 2,4 GHz. Para la red de siempre, el preset de tu zona.') };
        if (el.value === 'custom') return { id: 'preset-mano', img: 'cara-nota', texto: T('Con la frecuencia a mano, si no coincide con la de tu zona nadie te entenderá. Para probar está bien.') };
        return { id: 'preset-' + el.value, img: 'cara-consejo', texto: T('Con el preset de tu zona te entienden todos los de alrededor. No hace falta tocar nada más de la radio.') };
      case 'radio.power':
        return +el.value >= 20 ? { id: 'potencia', img: 'cara-consejo', texto: T('Más potencia gasta más batería y no siempre llega más lejos: la antena y la altura importan mucho más.') } : null;
      case 'tracker.smart':
        return el.checked ? null : { id: 'smart-off', img: 'cara-nota', texto: T('Sin SmartBeaconing envías cada X segundos fijos. En la red normal no bajes de 60 s, o saturas la frecuencia.') };
      case 'tracker.interval':
        return +el.value < 60 ? { id: 'intervalo', img: 'cara-aviso', texto: T('Menos de 60 s entre balizas satura la red. Para pruebas vale; para el día a día, 2 min o más.') } : null;
      case 'digi.wide1':
        return el.checked ? null : { id: 'wide1-off', img: 'cara-aviso', texto: T('Sin WIDE1-1 casi no repetirás nada: es lo que piden los trackers.') };
      case 'digi.wideN':
        return el.checked ? { id: 'widen-on', img: 'cara-aviso', texto: T('WIDEn-N te convierte en digi «grande». Solo si estás en un sitio alto y despejado, y con máx. saltos 2.') } : null;
      case 'digi.maxHops':
        return +el.value > 2 ? { id: 'hops', img: 'cara-aviso', texto: T('Atender paths de más de 2 saltos hace que los paquetes den vueltas por toda la red. Lo habitual es 2.') } : null;
      case 'sos.noCall':
        return el.checked ? null : { id: 'sos-off', img: 'sos', texto: T('Sin esta casilla, un equipo sin indicativo no puede pedir ayuda. Te recomiendo dejarla marcada: solo actúa con 5 pulsaciones.') };
      case 'ble.kiss':
        return el.checked ? { id: 'kiss', img: 'portatil', texto: T('Con el TNC KISS, la app aprs.fi del móvil usa el equipo como módem: ves el mapa y mandas mensajes desde el teléfono. Reinicia el equipo para que aparezca.') } : null;
      case 'usb.kiss':
        return el.checked ? { id: 'usbkiss', img: 'portatil', texto: T('Con KISS por USB, APRSdroid usa el equipo como módem por cable OTG. Elige KISS y conexión USB en APRSdroid.') } : null;
      case 'digi.telem':
        return el.checked ? { id: 'telem', img: 'portatil', texto: T('Con telemetría verás desde casa la batería y el tráfico del digi en las gráficas de aprs.fi. Son 1 paquete cada intervalo y 4 más de vez en cuando.') } : null;
      case 'battery.lowCut':
        return el.checked ? { id: 'lowcut', img: 'cara-consejo', texto: T('Para una LiPo con placa solar van bien 3,2 V para cortar y 3,4 V para volver: así no se enciende y apaga cada vez que pasa una nube.') } : null;
      case 'gps.mode':
        return +el.value === 0 && modo() !== 'digi' ? { id: 'gps-off', img: 'cara-aviso', texto: T('Sin GPS el tracker no sabe dónde estás y no enviará posición.') } : null;
      case 'advanced':
        return el.checked ? { id: 'avanzado', img: 'lupa', texto: T('Modo avanzado: aquí está todo. Si no sabes qué es algo, déjalo como viene.') } : null;
      case 'callsign':
        return null;
    }
    return null;
  }

  function porEvento(d) {
    switch (d.tipo) {
      case 'pestana': return PESTANA[d.tab]?.(d.conectado);
      case 'conectado':
        return d.callOk
          ? { id: 'conectado', img: 'lupa', texto: T('Conectado: he leído la configuración del equipo. Revisa modo, path y región, y «Guardar en el equipo».') }
          : { id: 'conectado-sin', img: 'cara-nota', texto: T('Conectado. Sin indicativo de radioaficionado el equipo solo escucha. Si tienes licencia, escribe tu indicativo y elige un modo.') };
      case 'desconectado': return { id: 'desconectado', img: 'cara-aviso', texto: T('Se ha desconectado. Lo que no hayas guardado sigue aquí: vuelve a conectar y pulsa «Guardar en el equipo».') };
      case 'guardado': return { id: 'guardado', img: 'boton', texto: T('Guardado en el equipo; se conserva al actualizar. Pruébalo en «3 · Monitor» con «Baliza ahora».') };
      case 'error': return { id: 'error', img: 'frito', texto: d.msg ? T('El equipo se queja: «{0}». Revisa ese campo y vuelve a guardar.', T(d.msg))
        : T('El equipo se queja. Revisa ese campo y vuelve a guardar.') };
    }
    return null;
  }

  // ---------- DOM ----------
  const raiz = document.createElement('div');
  raiz.id = 'grillo';
  raiz.innerHTML = `
    <div id="grillo-burbuja" role="status" aria-live="polite" hidden>
      <p id="grillo-texto"></p>
      <div class="grillo-botones"><button type="button" id="grillo-vale">${T('Vale')}</button><button type="button" id="grillo-no" class="enlace">${T('No volver a mostrar')}</button></div>
    </div>
    <img id="grillo-img" src="${IMG}portada.png" alt="${T('{0}, el grillo asistente', NOMBRE)}" width="96" height="96" tabindex="0"
         title="${T('{0}, el grillo asistente (clic para ver un consejo)', NOMBRE)}">`;
  document.body.append(raiz);
  const burbuja = q('#grillo-burbuja'), texto = q('#grillo-texto'), img = q('#grillo-img');

  let silenciado = false, ultimo = null, idPrevio = null;
  try { silenciado = localStorage.getItem(CLAVE) === 'off'; } catch { /* sin almacenamiento */ }

  const interruptor = document.createElement('a');
  interruptor.href = '#';
  q('footer')?.append(' · ', interruptor);
  function pintar() {
    raiz.hidden = silenciado;
    interruptor.textContent = silenciado ? T('Mostrar a {0}, el grillo asistente', NOMBRE) : T('Silenciar a {0}', NOMBRE);
  }
  function silenciar(si) {
    silenciado = si;
    try { localStorage.setItem(CLAVE, si ? 'off' : 'on'); } catch { /* sin almacenamiento */ }
    if (si) burbuja.hidden = true;
    pintar();
    if (!si) decir(consejoActual());
  }
  interruptor.onclick = (e) => { e.preventDefault(); silenciar(!silenciado); };
  pintar();

  function decir(msg) {
    if (!msg || silenciado) return;
    ultimo = msg;
    img.src = IMG + msg.img + '.png';
    if (msg.id === idPrevio && !burbuja.hidden) return;
    idPrevio = msg.id;
    texto.textContent = msg.texto;
    burbuja.hidden = false;
  }

  function consejoActual() {
    const tab = document.querySelector('.tabs button.active')?.dataset.tab || 'flash';
    const con = !q('#btnDisconnect')?.hidden;
    if (tab === 'config' && con) return MODO[modo()] ? { ...MODO[modo()], texto: conSsid(MODO[modo()].texto) } : PESTANA.config(con);
    return PESTANA[tab]?.(con);
  }

  q('#grillo-vale').onclick = () => { burbuja.hidden = true; };
  q('#grillo-no').onclick = () => silenciar(true);
  img.onclick = () => {
    if (!burbuja.hidden) { burbuja.hidden = true; return; }
    decir(ultimo || consejoActual());
    burbuja.hidden = false;
  };
  img.onkeydown = (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); img.onclick(); } };

  document.addEventListener('chirp', (e) => decir(porEvento(e.detail)));
  // Solo «change» (lo que hace la persona): al rellenar desde el equipo app.js lanza «input»
  document.addEventListener('change', (e) => {
    if (raiz.contains(e.target)) return;
    decir(porCambio(e.target));
  });

  // Saludo, una vez por visita
  decir({ id: 'hola', img: 'portada', texto: T('¡Hola! Soy {0}. ¿Primera vez? Elige tu placa e instala el firmware; luego «2 · Configurar». Si me necesitas, pincha en mí.', NOMBRE) });
})();
