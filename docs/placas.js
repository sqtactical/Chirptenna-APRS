// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
//
// Dibujos de las placas para la pestaña Instalar. Redibujados y simplificados a partir de los de
// meshtastic/web-flasher (public/img/devices, GPL-3.0): misma forma, colores y piezas visibles.
// Todos en un lienzo de 160x100.
'use strict';

const PLACA_SVG = (() => {
  // ---------------------------------------------------------------- piezas
  const r = (x, y, w, h, c, rx = 0, extra = '') => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${rx}" fill="${c}" ${extra}/>`;
  const circ = (x, y, rr, c, extra = '') => `<circle cx="${x}" cy="${y}" r="${rr}" fill="${c}" ${extra}/>`;
  function pines(x, y, n, paso = 5, c = '#d9b35b', ag = '#1b1b1b') {  // fila de agujeros con pin
    let s = '';
    for (let i = 0; i < n; i++) s += circ(x + i * paso, y, 1.6, c) + circ(x + i * paso, y, .7, ag);
    return s;
  }
  function pinesV(x, y, n, paso = 5, c = '#d9b35b') {
    let s = '';
    for (let i = 0; i < n; i++) s += circ(x, y + i * paso, 1.6, c) + circ(x, y + i * paso, .7, '#1b1b1b');
    return s;
  }
  const usbC = (x, y, w = 9, h = 12) => r(x, y, w, h, '#c3c7cd', 2) + r(x + w * .25, y + h * .3, w * .5, h * .4, '#7c828b', 1);
  const usbCh = (x, y, w = 12, h = 7) => r(x, y, w, h, '#c3c7cd', 2) + r(x + w * .3, y + h * .25, w * .4, h * .5, '#7c828b', 1);
  const ipex = (x, y) => circ(x, y, 2.4, '#d9b35b') + circ(x, y, 1, '#8a6d2a');
  const boton = (x, y) => r(x, y, 6, 4, '#e8e8e8', 1) + r(x + 1.5, y + 1, 3, 2, '#9a9a9a', .5);
  const chipN = (x, y, w, h) => r(x, y, w, h, '#151515', .5);
  function sma(x, y, largo = 40) {  // antena de látigo con su conector dorado, hacia arriba desde (x, y)
    return r(x - 4, y - 8, 8, 9, '#d9b35b', 1) + r(x - 3, y - 12, 6, 5, '#bf9a46', 1) +
      r(x - 3.5, y - 12 - largo, 7, largo, '#1c1c1c', 3.5) + r(x - 2, y - 12 - largo + 3, 1.2, largo - 6, '#3a3a3a', .6);
  }
  // pantallas: o = OLED, e = e-ink, c = a color
  function pant(x, y, w, h, t, marco = 0) {
    let s = '';
    if (marco) s += r(x - marco, y - marco, w + 2 * marco, h + 2 * marco, '#1a1a1a', 2);
    const fondo = { o: '#020304', e: '#e4e3dc', c: '#0d131b' }[t];
    s += r(x, y, w, h, fondo, 1);
    const lh = Math.max(1.4, h / 11);
    const ln = (fy, fw, c) => r(x + w * .08, y + h * fy, w * fw, lh, c, .6);
    if (t === 'o') s += ln(.2, .5, '#6fd6ff') + ln(.45, .72, '#d8f3ff') + ln(.68, .4, '#d8f3ff');
    if (t === 'e') s += ln(.18, .55, '#202020') + ln(.43, .78, '#4a4a4a') + ln(.66, .5, '#4a4a4a');
    if (t === 'c') {
      s += r(x, y, w, h * .16, '#1b2431', 1) + r(x + w * .04, y + h * .035, w * .14, h * .09, '#3fc46e', .8) +
        ln(.28, .5, '#e9edf3') + ln(.48, .28, '#46c8dc') + ln(.68, .62, '#f2ac2c');
    }
    return s;
  }
  const svg = (inner) => `<svg viewBox="0 0 160 100" xmlns="http://www.w3.org/2000/svg">${inner}</svg>`;

  // ---------------------------------------------------------------- placas
  // Heltec WiFi LoRa 32: punta achaflanada a la derecha, USB-C a la izquierda, PRG/RST, muelle de
  // antena (V1-V3) y OLED grande con su cinta. V3 blanca, V4 negra con pines dorados y tornillos.
  function heltec(v) {
    const negra = v !== 3, pcb = negra ? '#141416' : '#f3f4f2', borde = negra ? '#000' : '#c9ccd0';
    const anillo = v === 3 ? '#b9bdc3' : '#d9b35b', ag = negra ? '#0a0a0a' : '#3a3a3a';
    const forma = v === 4 ? 'M22 22 h112 l12 12 v34 l-12 12 h-112 l-8 -8 v-42z' : 'M14 22 h120 l12 12 v34 l-12 12 h-120z';
    let s = `<path d="${forma}" fill="${pcb}" stroke="${borde}"/>`;
    for (let i = 0; i < 18; i++) {
      const x = 24 + i * 6.3;
      s += circ(x, 27, 2.1, anillo) + circ(x, 27, 1, ag) + circ(x, 75, 2.1, anillo) + circ(x, 75, 1, ag);
    }
    s += v >= 3 ? usbC(5, 41, 13, 20) : r(7, 44, 11, 14, '#c3c7cd', 1.5) + r(9, 48, 7, 6, '#7c828b', 1);
    const tecla = (x, y) => r(x, y, 10, 8, negra ? '#7a6a58' : '#6b5a4a', 1.5) + circ(x + 5, y + 4, 2.4, '#3a2f26');
    s += tecla(22, 32) + tecla(22, 61);
    s += `<text x="27" y="${negra ? 46 : 44}" font-size="3.6" text-anchor="middle" fill="${negra ? '#ddd' : '#333'}" font-family="sans-serif">PRG</text>`;
    if (v !== 4) for (let i = 0; i < 4; i++) s += `<ellipse cx="${38 + i * 1.6}" cy="36" rx="1.6" ry="4.2" fill="none" stroke="#d9a63a" stroke-width="1"/>`;
    else s += r(36, 34, 8, 5, '#2a2a2a', 1) + r(38, 60, 6, 6, '#2a2a2a', 1);
    // OLED con sus esquinas de montaje y la cinta
    s += r(48, 31, 74, 36, negra ? '#1d1d1f' : '#e4e5e3', 2);
    for (const [x, y] of [[53, 35], [117, 35], [53, 63], [117, 63]])
      s += v === 4 ? circ(x, y, 3.4, '#d6d6d6') + `<path d="M${x - 1.8} ${y - 1.8} l3.6 3.6 M${x + 1.8} ${y - 1.8} l-3.6 3.6" stroke="#555" stroke-width="1.1"/>`
                   : circ(x, y, 3, '#9a9da2');
    s += pant(58, 32, 54, 30, 'o') + r(76, 62, 18, 9, '#111', 1) + r(76, 68, 2, 3, '#d9a63a') + r(92, 68, 2, 3, '#d9a63a');
    const et = { 1: 'V1', 2: 'V2', 3: 'V3', 4: 'V4' }[v];
    s += r(126, 40, 13, 9, negra ? '#e8e8e8' : '#111', 1.5) +
      `<text x="132.5" y="47" font-size="6.5" font-style="italic" font-weight="700" text-anchor="middle" fill="${negra ? '#111' : '#fff'}" font-family="sans-serif">${et}</text>` +
      ipex(132.5, 58);
    return svg(s);
  }
  // LilyGO T-LoRa / T3: placa negra, LILYGO en vertical, OLED enmarcado con su cinta dorada,
  // antena SMA arriba a la derecha, ranura de tarjeta y USB a la derecha. T3-S3: USB-C y BOOT.
  function tlora(s3 = false) {
    let s = r(14, 48, 130, 44, '#17181b', 4, 'stroke="#000"');
    for (let i = 0; i < 16; i++) {
      const x = 36 + i * 5.4;
      s += circ(x, 53, 1.9, '#e6e6e6') + circ(x, 53, .9, '#111') + circ(x, 87, 1.9, '#e6e6e6') + circ(x, 87, .9, '#111');
    }
    s += circ(20, 53, 2.4, '#6c6c6c') + circ(20, 87, 2.4, '#6c6c6c');
    s += r(17, 59, 9, 22, '#e9e9e9', 1) + `<text x="21.5" y="70" font-size="4.2" font-weight="700" text-anchor="middle" fill="#222" font-family="sans-serif" transform="rotate(-90 21.5 70)">LILYGO</text>`;
    s += r(32, 59, 62, 24, 'none', 1, 'stroke="#3a3c40" stroke-width="1"') + pant(38, 60, 50, 18, 'o', 1.5) +
      r(56, 79, 14, 5, '#111', .5) + r(56, 81, 2, 4, '#d9a63a') + r(68, 81, 2, 4, '#d9a63a');
    s += r(128, 56, 10, 26, '#bfc3c8', 1) + r(130, 58, 6, 22, '#9ea3a9', .5);   // ranura microSD
    s += s3 ? usbCh(132, 84, 12, 7) + r(116, 70, 6, 6, '#d8d8d8', 1) + circ(119, 73, 1.6, '#555')
            : r(132, 84, 11, 6, '#c3c7cd', 1) + r(134, 85.5, 7, 3, '#7c828b', .5);
    s += r(100, 62, 8, 8, '#2a2a2a', .5) + r(110, 62, 4, 4, '#2a2a2a', .5) + sma(122, 50, 34);
    return svg(s);
  }
  function tbeam() {
    return svg(r(8, 44, 144, 46, '#152331', 3) + pines(14, 48, 27, 5) + pines(14, 86, 27, 5) + pant(16, 56, 28, 18, 'o', 2) +
      r(16, 55, 32, 20, 'none', 1, 'stroke="#2f6fd0" stroke-width="2"') + r(56, 56, 22, 22, '#e9ece9', 1) + r(60, 60, 14, 14, '#3e8a52', 1) +
      r(86, 58, 18, 18, '#cfd3d6', 1) + chipN(110, 60, 12, 12) + usbCh(70, 80) + sma(98, 46, 34));
  }
  function tbeamS3() {
    return svg(r(36, 52, 116, 36, '#2a2f36', 3) + pines(42, 56, 21) + pines(42, 84, 21) + r(60, 62, 30, 18, '#20242a', 1) +
      r(96, 62, 22, 16, '#cfd3d6', 1) + r(124, 62, 20, 16, '#e9ece9', 1) + usbCh(130, 46) +
      r(10, 62, 30, 7, '#d9b35b', 1) + r(4, 28, 7, 42, '#1c1c1c', 3.5));
  }
  function tbeam1w() {
    return svg(r(56, 30, 48, 66, '#151515', 3) + pinesV(60, 36, 12) + pinesV(100, 36, 12) + pant(66, 40, 28, 16, 'o', 1.5) +
      r(66, 62, 28, 16, '#2b2f35', 1) + r(70, 82, 20, 10, '#3a3e45', 1) + sma(80, 32, 22));
  }
  function wisblock(modulo = '#e9efe9', alto = false) {
    return svg(r(56, 8, 48, 88, '#121212', 3) + usbCh(74, 4, 12, 7) + pinesV(60, 30, 12, 5, '#c9a24a') + pinesV(100, 30, 12, 5, '#c9a24a') +
      r(66, 18, 28, 26, modulo, 1.5) + r(70, 22, 20, 8, '#3f6e9e', 1) + r(70, 33, 20, 3, '#9aa', .5) +
      r(66, 50, 28, 20, '#ece7d8', 1.5) + r(70, 54, 12, 6, '#555', .5) + ipex(88, 64) +
      (alto ? r(64, 74, 32, 16, '#2b2f35', 1) : chipN(70, 76, 20, 10)));
  }
  // Nodos DIY: Pro Micro nRF52840 (negro, chip en diagonal, USB-C) con el módulo de radio encima
  function diy(radio) {
    let s = r(14, 30, 120, 44, '#121316', 4, 'stroke="#000"');
    for (let i = 0; i < 12; i++) {
      const x = 22 + i * 9.6;
      s += circ(x, 35, 2.4, '#d9b35b') + circ(x, 35, 1.1, '#111') + circ(x, 69, 2.4, '#d9b35b') + circ(x, 69, 1.1, '#111');
    }
    s += usbC(4, 43, 14, 18) + r(26, 44, 12, 6, '#c8343a', 1) + r(26, 54, 12, 6, '#2b2d31', 1) +
      `<rect x="44" y="44" width="16" height="16" fill="#060606" transform="rotate(45 52 52)"/>` + circ(52, 52, 1.3, '#333');
    // módulo de radio plateado con su conector y antena de hilo
    s += r(76, 38, 46, 28, '#e3e5e8', 2, 'stroke="#b8bcc2"') + r(80, 42, 38, 20, '#c9ccd1', 1.5) +
      `<text x="99" y="55" font-size="7" font-weight="700" text-anchor="middle" fill="#4a4f57" font-family="sans-serif">${radio}</text>` +
      ipex(116, 43) + `<path d="M116 43 C126 36 136 30 150 12" stroke="#1c1c1c" stroke-width="1.6" fill="none"/>`;
    return svg(s);
  }
  function devkit() {
    return svg(r(22, 30, 116, 44, '#141414', 3) + pines(28, 34, 22) + pines(28, 70, 22) + r(84, 40, 46, 26, '#b9bec5', 1.5) +
      r(88, 44, 38, 18, '#a2a8b0', 1) + usbC(14, 46) + boton(30, 41) + boton(30, 58) + chipN(48, 44, 14, 16));
  }
  function xiao() {
    return svg(r(10, 36, 54, 34, '#111', 3) + r(22, 46, 30, 14, '#2a2a2a', 1) + r(56, 30, 40, 40, '#2a5fa8', 4) + r(64, 36, 24, 18, '#c3c7cd', 1) +
      usbCh(70, 64, 12, 7) + r(118, 20, 12, 62, '#1c1c1c', 5) + `<path d="M90 44 C110 44 104 80 124 80" stroke="#222" stroke-width="2" fill="none"/>`);
  }
  function caja(nombre, ventana = true) {  // B&Q Station / Nano: caja gris oscura con el logo
    return svg(r(46, 8, 68, 88, '#33363c', 6) + circ(52, 14, 1.6, '#555') + circ(108, 14, 1.6, '#555') + circ(52, 90, 1.6, '#555') + circ(108, 90, 1.6, '#555') +
      `<path d="M70 44 L77 32 L84 44 M78 44 L85 32 L92 44" stroke="#e8e8e8" stroke-width="2.4" fill="none"/>` +
      `<text x="80" y="54" font-size="6.5" text-anchor="middle" fill="#d8d8d8" font-family="sans-serif">${nombre}</text>` +
      (ventana ? pant(64, 62, 32, 16, 'o', 0) : '') + r(77, 2, 6, 8, '#d9b35b', 1) +
      circ(108, 40, 2, '#777') + circ(108, 48, 2, '#777') + circ(108, 56, 2, '#777'));
  }
  function stationG3() {
    return svg(r(52, 10, 56, 86, '#141414', 3) + pinesV(56, 18, 14) + pinesV(104, 18, 14) + r(64, 22, 32, 28, '#b7bcc2', 1.5) +
      `<g stroke="#8d939b" stroke-width="1.2">${[0, 1, 2, 3, 4, 5].map((i) => `<line x1="66" y1="${26 + i * 4}" x2="94" y2="${26 + i * 4}"/>`).join('')}</g>` +
      pant(66, 58, 28, 14, 'o', 1) + r(66, 78, 28, 12, '#2a2a2a', 1) + r(77, 4, 6, 8, '#d9b35b', 1));
  }
  function thinknodeM2() {
    return svg(r(56, 28, 48, 66, '#1d1d1f', 9) + r(60, 32, 40, 58, '#2a2a2d', 7) + pant(66, 42, 28, 18, 'o', 0) +
      r(72, 70, 16, 4, '#b83a3a', 2) + r(74, 2, 12, 30, '#1c1c1c', 5) + r(103, 50, 3, 10, '#444', 1.5));
  }
  function t114() {
    return svg(`<path d="M14 26 h132 a6 6 0 0 1 6 6 v40 a6 6 0 0 1 -6 6 h-132 a6 6 0 0 1 -6 -6 v-14 h4 v-12 h-4 v-14 a6 6 0 0 1 6 -6z" fill="#d6d9dd" stroke="#b5b9be"/>` +
      pant(34, 33, 86, 38, 'c', 2) + usbC(144, 46) + ipex(22, 34) + r(18, 64, 6, 4, '#9aa', 1));
  }
  function t190() {
    return svg(r(10, 22, 140, 58, '#d6d9dd', 5, 'stroke="#b5b9be"') + r(24, 26, 114, 50, '#1a1a1a', 3) + pant(28, 29, 106, 44, 'c') +
      usbC(4, 45) + r(140, 30, 6, 6, '#bbb', 1) + r(140, 66, 6, 6, '#bbb', 1) + r(17, 30, 4, 10, '#e0a040', 1));
  }
  function paper() {
    return svg(r(12, 26, 136, 52, '#f2f3f1', 4, 'stroke="#c9ccd0"') + r(20, 32, 108, 40, '#d0d0ca', 2) + pant(26, 35, 98, 34, 'e') +
      r(16, 38, 6, 28, '#e3992c', 1) + usbC(146, 46) + circ(140, 32, 2.2, '#c9ccd0') + circ(140, 72, 2.2, '#c9ccd0'));
  }
  function tracker() {
    return svg(r(18, 30, 132, 44, '#121212', 3) + pines(26, 34, 24) + pines(26, 70, 24) + usbC(10, 46) +
      pant(44, 42, 44, 20, 'c', 1.5) + r(44, 41, 46, 22, 'none', 1, 'stroke="#2bb3b3" stroke-width="1.4"') +
      r(98, 39, 26, 26, '#f4f4f2', 1.5) + r(104, 45, 14, 14, '#dcdcd6', 1) + chipN(130, 44, 12, 14) + ipex(30, 44));
  }
  function trackerV2() {
    return svg(r(26, 22, 124, 60, '#f2b01e', 6) + r(26, 22, 124, 60, 'none', 6, 'stroke="#d38c00" stroke-width="1.5"') +
      `<text x="36" y="33" font-size="7.5" font-style="italic" font-weight="700" fill="#2a1d00" font-family="sans-serif">WirelessTracker</text>` +
      pant(36, 38, 64, 32, 'c', 0) + r(14, 42, 14, 20, '#b9bdc3', 3) + r(17, 47, 8, 10, '#7c828b', 1.5) +
      `<text x="36" y="78" font-size="5" fill="#2a1d00" font-family="sans-serif">ESP32-S3</text>`);
  }
  function tdeck() {
    let k = '';
    for (let f = 0; f < 4; f++) for (let c = 0; c < 10; c++) if (!(f === 3 && (c < 2 || c > 7))) k += r(51 + c * 6, 64 + f * 7, 4.6, 5, '#e9e9e9', 1.2);
    return svg(r(44, 2, 72, 96, '#1b1b1d', 12) + r(46, 4, 68, 92, '#26262a', 11) + `<text x="80" y="11" font-size="4.5" text-anchor="middle" fill="#bbb" font-family="sans-serif">LILYGO</text>` +
      pant(52, 14, 56, 38, 'c', 1.5) + r(52, 56, 56, 4, '#333', 2) + circ(80, 58, 3.4, '#d8d8d8') + circ(80, 58, 1.6, '#aaa') + k);
  }
  function pager() {
    let k = '';
    for (let f = 0; f < 3; f++) for (let c = 0; c < 10; c++) k += circ(29 + c * 9.4, 64 + f * 8, 3.4, '#4b4f57') + circ(29 + c * 9.4, 63.5 + f * 8, 2.4, '#5c616a');
    return svg(r(36, 2, 8, 22, '#5b5f66', 3) + r(116, 2, 8, 22, '#5b5f66', 3) + r(16, 16, 128, 82, '#8d9198', 12) + r(20, 20, 120, 74, '#9ea2a8', 10) +
      pant(48, 25, 64, 30, 'c', 3) + k + circ(132, 90, 9, '#f08c2a') + circ(132, 90, 5, '#ffb45a') + r(70, 88, 20, 5, '#f08c2a', 2.5));
  }
  function techo() {
    return svg(r(110, 2, 12, 46, '#1c1c1c', 5) + r(48, 30, 74, 66, '#c8cbcf', 10) + r(52, 34, 66, 58, '#dadde0', 8) +
      pant(58, 44, 54, 44, 'e', 2) + r(90, 35, 22, 6, '#2f6fd0', 1.5) +
      `<text x="101" y="39.8" font-size="4" text-anchor="middle" fill="#fff" font-family="sans-serif">LILYGO</text>`);
  }
  function generica() { return devkit(); }

  const D = {
    heltec_v1: () => heltec(1), heltec_v2: () => heltec(2), heltec_v2_1: () => heltec(2),
    heltec_v3: () => heltec(3), heltec_v4: () => heltec(4),
    tlora_v1: () => tlora(), tlora_v1_3: () => tlora(), tlora_v2: () => tlora(), tlora_v2_1_16: () => tlora(),
    tlora_v2_1_18: () => tlora(), tlora_t3s3_v1: () => tlora(true),
    tbeam: tbeam, tbeam_v07: tbeam, tbeam_s3_core: tbeamS3, t_beam_1w: tbeam1w,
    rak4631: () => wisblock(), rak3401_lr2021: () => wisblock('#e4efe4', true), rak11200: () => wisblock('#d8dde3'), rak3312: () => wisblock('#e9efe9', true),
    nrf52_promicro_diy_tcxo: () => diy('E22'), nrf52_promicro_diy_nicerf_lr2021: () => diy('LR2021'),
    station_g1: () => caja('Station G1'), station_g2: () => caja('Station G2'), station_g3: stationG3,
    nano_g1: () => caja('Nano G1'), nano_g1_explorer: () => caja('Nano G1 Explorer'),
    thinknode_m2: thinknodeM2, seeed_xiao_s3: xiao,
    heltec_mesh_node_t114: t114, heltec_vision_master_t190: t190, heltec_wireless_paper: paper,
    heltec_wireless_tracker: tracker, heltec_wireless_tracker_v2: trackerV2,
    't-deck': tdeck, 'tlora-pager': pager, 't-echo': techo,
  };
  return (nombre) => (D[nombre] || generica)();
})();
