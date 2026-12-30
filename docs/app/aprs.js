// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Decodificador APRS (TNC2) para la app: el mismo criterio que src/aprs.cpp del firmware.
'use strict';

const Aprs = (() => {
  const num = (s) => parseFloat(s);
  const inRange = (lat, lon) => Math.abs(lat) <= 90 && Math.abs(lon) <= 180;  // con NaN también es falso

  // Posición sin comprimir o comprimida a partir de s (justo tras el tipo o la hora).
  // Devuelve { lat, lon, table, sym, course, speed, alt, rest } o null.
  function position(s) {
    if (!s || s.length < 13) return null;
    if (/^\d/.test(s)) {  // DDMM.mmN/DDDMM.mmE$
      if (s.length < 19) return null;
      let lat = num(s.slice(0, 2)) + num(s.slice(2, 7).replace(/ /g, '0')) / 60;
      if (s[7] === 'S') lat = -lat;
      let lon = num(s.slice(9, 12)) + num(s.slice(12, 17).replace(/ /g, '0')) / 60;
      if (s[17] === 'W') lon = -lon;
      if (!inRange(lat, lon)) return null;
      const p = { lat, lon, table: s[8], sym: s[18], rest: s.slice(19) };
      const cs = /^(\d{3})\/(\d{3})/.exec(p.rest);  // rumbo/velocidad (nudos)
      if (cs) { p.course = +cs[1]; p.speed = +cs[2] * 1.852; p.rest = p.rest.slice(7); }
      return p;
    }
    // Comprimida: T YYYY XXXX $ cs T
    const c = (i) => s.charCodeAt(i) - 33;
    let y = 0, x = 0;
    for (let i = 1; i <= 4; i++) y = y * 91 + c(i);
    for (let i = 5; i <= 8; i++) x = x * 91 + c(i);
    const lat = 90 - y / 380926, lon = -180 + x / 190463;
    if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return null;
    let table = s[0];
    if (/[a-j]/.test(table)) table = String.fromCharCode(table.charCodeAt(0) - 49);  // overlay 0-9
    const p = { lat, lon, table, sym: s[9], rest: s.slice(13) };
    if (s[10] !== ' ' && s.length >= 13) {
      const cc = c(10), ss = c(11), t = c(12);
      if (((t >> 3) & 3) === 2) p.alt = Math.pow(1.002, cc * 91 + ss) * 0.3048;  // GGA: altitud
      else if (cc >= 0 && cc <= 89) { p.course = cc * 4; p.speed = (Math.pow(1.08, ss) - 1) * 1.852; }
    }
    return p;
  }

  // Mic-E (APRS 1.0.1, cap. 10), igual que decodeMicE del firmware
  function micE(dest, info) {
    if (info.length < 9) return null;
    const d = dest.split('-')[0];
    if (d.length !== 6) return null;
    const dig = [], bit = [];
    for (const ch of d) {
      if (ch >= '0' && ch <= '9') { dig.push(+ch); bit.push(false); }
      else if (ch >= 'A' && ch <= 'J') { dig.push(ch.charCodeAt(0) - 65); bit.push(true); }
      else if (ch === 'K' || ch === 'Z') { dig.push(0); bit.push(true); }
      else if (ch === 'L') { dig.push(0); bit.push(false); }
      else if (ch >= 'P' && ch <= 'Y') { dig.push(ch.charCodeAt(0) - 80); bit.push(true); }
      else return null;
    }
    let lat = dig[0] * 10 + dig[1] + (dig[2] * 10 + dig[3] + (dig[4] * 10 + dig[5]) / 100) / 60;
    if (!bit[3]) lat = -lat;
    const b = (i) => info.charCodeAt(i) - 28;
    let lonD = b(1);
    if (bit[4]) lonD += 100;
    if (lonD >= 180 && lonD <= 189) lonD -= 80;
    else if (lonD >= 190 && lonD <= 199) lonD -= 190;
    let lonM = b(2);
    if (lonM >= 60) lonM -= 60;
    let lon = lonD + (lonM + b(3) / 100) / 60;
    if (bit[5]) lon = -lon;
    const sp = b(4), dc = b(5), se = b(6);
    let kn = sp * 10 + Math.floor(dc / 10);
    if (kn >= 800) kn -= 800;
    let crs = (dc % 10) * 100 + se;
    if (crs >= 400) crs -= 400;
    if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return null;
    return {
      lat, lon, sym: info[7], table: info[8], course: crs, speed: kn * 1.852,
      emergency: !bit[0] && !bit[1] && !bit[2], rest: info.slice(9),
    };
  }

  // Mensaje ":DESTINO  :texto{id"
  function message(info) {
    if (info[0] !== ':') return null;
    // Lo normal es el destinatario relleno a 9 caracteres (:EA1ABC-7 :); algunos equipos no lo
    // rellenan (:EA1ABC-7:) y se acepta igual
    const sep = info.indexOf(':', 1);
    if (sep < 2 || sep > 10) return null;
    const to = info.slice(1, sep).trim();
    if (!to || (sep < 10 && !/^[A-Za-z0-9-]+$/.test(to))) return null;
    let body = info.slice(sep + 1);
    const ar = /^(ack|rej)([A-Za-z0-9]{1,5})/.exec(body);
    if (ar) return { to, ack: ar[1] === 'ack', rej: ar[1] === 'rej', id: ar[2], text: '' };
    let id = '';
    const b = body.lastIndexOf('{');
    if (b >= 0) {
      id = body.slice(b + 1);
      const e = id.indexOf('}');
      if (e >= 0) id = id.slice(0, e);
      id = id.slice(0, 5);
      body = body.slice(0, b);
    }
    // Telemetría y boletines también van como mensaje; se marcan para no llenar el chat
    const bulletin = /^(BLN|NWS)/.test(to);
    const telem = /^(PARM|UNIT|EQNS|BITS)\./.test(body);
    return { to, text: body, id, ack: false, rej: false, bulletin, telem };
  }

  // Meteo tras el símbolo '_' : ccc/sssgggtTTTrRRRpPPPPhHHbBBBBB
  function weather(rest) {
    const w = {};
    const m = (re) => { const r = re.exec(rest); return r ? r[1] : null; };
    const t = m(/t(-?\d{2,3})/); if (t != null) w.tempC = ((+t) - 32) * 5 / 9;
    const h = m(/h(\d{2})/); if (h != null) w.hum = +h === 0 ? 100 : +h;
    const b = m(/b(\d{5})/); if (b != null) w.hPa = +b / 10;
    const g = m(/g(\d{3})/); if (g != null) w.gustKmh = +g * 1.609;
    const r = m(/r(\d{3})/); if (r != null) w.rainMm = +r * 0.254;
    return Object.keys(w).length ? w : null;
  }

  // Paquete TNC2 completo -> objeto. Uno de terceros (iGate>…:}ORIGEN>…:texto) se abre una sola vez:
  // cuenta el de dentro, que ha venido por internet; gate es quien lo ha pasado a la radio
  function parse(tnc2, inner) {
    const gt = tnc2.indexOf('>'), colon = tnc2.indexOf(':');
    if (gt <= 0 || colon < gt) return null;
    const src = tnc2.slice(0, gt);
    const hdr = tnc2.slice(gt + 1, colon).split(',');
    const p = { raw: tnc2, src, dest: hdr[0], path: hdr.slice(1), info: tnc2.slice(colon + 1) };
    const info = p.info, t = info[0];
    if (t === '}' && !inner) {
      const q = parse(info.slice(1), true);
      return q ? Object.assign(q, { raw: tnc2, gate: src }) : Object.assign(p, { type: 'other' });
    }
    p.type = 'other';
    let pos = null;
    if (t === '!' || t === '=') { pos = position(info.slice(1)); p.type = 'pos'; }
    else if (t === '/' || t === '@') { pos = position(info.slice(8)); p.type = 'pos'; }
    else if (t === '`' || t === "'" || t === '\x1c' || t === '\x1d') { pos = micE(p.dest, info); p.type = 'pos'; }
    else if (t === ';' && info.length > 18) {  // objeto: ;NOMBRE...*DDHHMMz
      p.type = 'object';
      p.object = info.slice(1, 10).trim();
      p.alive = info[10] === '*';
      pos = position(info.slice(18));
    } else if (t === ')') {  // item
      const m = /^\)([^!_]{3,9})([!_])/.exec(info);
      if (m) { p.type = 'object'; p.object = m[1]; p.alive = m[2] === '!'; pos = position(info.slice(m[0].length)); }
    } else if (t === ':') { p.msg = message(info); p.type = p.msg ? 'msg' : 'other'; }
    else if (t === '>') { p.type = 'status'; p.comment = info.slice(1); }
    else if (t === 'T') { p.type = 'telem'; }
    else if (t === '_') { p.type = 'wx'; p.wx = weather(info.slice(9)); }
    if (pos) {
      Object.assign(p, pos);
      p.comment = (pos.rest || '').trim();
      delete p.rest;
      const alt = /\/A=(-?\d{6})/.exec(p.comment);
      if (alt) { p.alt = +alt[1] * 0.3048; p.comment = p.comment.replace(alt[0], '').trim(); }
      if (p.sym === '_') {  // estación meteo: rumbo/velocidad son el viento
        p.wx = weather(pos.rest || '') || {};
        if (p.speed != null) { p.wx.windDir = p.course; p.wx.windKmh = p.speed; }
        delete p.course; delete p.speed;
        p.comment = p.comment.replace(/^(?:[gtrpPhbLls]-?[\d.]{2,5})+/, '').trim();
      }
    } else if (t === '!' || t === '=' || t === '/' || t === '@') p.type = 'other';
    // Emergencia: estado «>EMERGENCY», Mic-E «Emergency» (ya marcado) o el símbolo \! (el
    // que pone el SOS de Chirptenna, y aprs.fi dibuja como triángulo de peligro)
    if (info.startsWith('>EMERGENCY') || (p.table === '\\' && p.sym === '!')) p.emergency = true;
    return p;
  }

  function distanceKm(lat1, lon1, lat2, lon2) {
    const r = Math.PI / 180, dLat = (lat2 - lat1) * r, dLon = (lon2 - lon1) * r;
    const a = Math.sin(dLat / 2) ** 2 + Math.cos(lat1 * r) * Math.cos(lat2 * r) * Math.sin(dLon / 2) ** 2;
    return 6371 * 2 * Math.atan2(Math.sqrt(a), Math.sqrt(1 - a));
  }

  function bearing(lat1, lon1, lat2, lon2) {
    const r = Math.PI / 180;
    const y = Math.sin((lon2 - lon1) * r) * Math.cos(lat2 * r);
    const x = Math.cos(lat1 * r) * Math.sin(lat2 * r) - Math.sin(lat1 * r) * Math.cos(lat2 * r) * Math.cos((lon2 - lon1) * r);
    return (Math.atan2(y, x) / r + 360) % 360;
  }

  // Cuadrícula Maidenhead de 6 caracteres
  function locator(lat, lon) {
    if (!inRange(lat, lon)) return '';
    let x = lon + 180, y = lat + 90;
    const A = 'ABCDEFGHIJKLMNOPQRSTUVWX';
    const s = A[Math.floor(x / 20)] + A[Math.floor(y / 10)];
    x %= 20; y %= 10;
    const d = String(Math.floor(x / 2)) + String(Math.floor(y));
    x %= 2; y %= 1;
    return s + d + A[Math.floor(x * 12)].toLowerCase() + A[Math.floor(y * 24)].toLowerCase();
  }

  // Por dónde ha llegado: { is, hops, digis, wide }. hops: digis que lo han repetido (0 = directo);
  // wide: los WIDE gastados ('W1-1', 'W2-2', 'W1-1 W2-1'), o '' si el camino no lo deja claro.
  // Todo lo que hay hasta el último '*' está usado (en TNC2 solo lo lleva el último salto).
  // last: indicativo del digi que ha transmitido la copia oída, o '' si el camino no lo dice.
  // Con pinta de indicativo: fuera alias como RELAY, TRACE o NOGATE
  const CALL = /^[A-Z0-9]{1,3}\d[A-Z]{1,4}(-[A-Z0-9]{1,2})?$/i;
  function route(p) {
    const r = { is: !!p.gate || p.path.some((x) => /^qA/.test(x)), hops: 0, digis: [], wide: '', last: '' };
    const last = p.path.reduce((l, x, i) => (x.endsWith('*') ? i : l), -1);
    const wide = [];
    let sin = 0;  // digis todavía sin saber qué WIDE gastaron
    for (const x of p.path.slice(0, last + 1)) {
      const h = x.replace(/\*$/, ''), m = /^WIDE(\d)(?:-\d)?$/i.exec(h);
      if (!m) { r.digis.push(h); r.hops++; sin++; r.last = CALL.test(h) ? h : ''; continue; }
      // WIDEn gastado del todo: es de los digis de delante. Sin ninguno, hubo uno que no se apuntó
      if (!sin) { r.hops++; r.last = ''; continue; }
      const k = Math.min(sin, +m[1]);
      wide.push([m[1], k]);
      sin -= k;
    }
    // WIDEn-N a medias: solo es seguro si el WIDE1 ya está contado. Hay digis (CA2RXU) que cambian
    // WIDE1-1 por su indicativo, y «DIGI*,WIDE2-1» puede ser tanto W1-1 como W2-1
    const next = /^WIDE(\d)-(\d)$/i.exec(p.path[last + 1] || '');
    if (sin && next && next[1] - next[2] === sin && wide.some(([n]) => n === '1')) wide.push([next[1], sin]);
    if (wide.reduce((s, [, k]) => s + k, 0) === r.hops) r.wide = wide.map(([n, k]) => `W${n}-${k}`).join(' ');
    return r;
  }

  // Lo mismo en corto: '' directo, 'IS' por internet o los digis por los que ha pasado
  function via(p) {
    const r = route(p);
    return r.is ? 'IS' : r.hops ? r.digis.join(', ') || 'digi' : '';
  }

  return { parse, distanceKm, bearing, locator, route, via };
})();
