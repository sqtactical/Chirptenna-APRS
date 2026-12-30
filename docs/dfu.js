// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Actualización por USB con el bootloader Adafruit nRF52 (DFU "legacy" de Nordic por serie,
// HCI + SLIP), el mismo protocolo que usa adafruit-nrfutil / `pio run -t upload`.
// Necesita firmware.bin + firmware.dat (los genera la CI a partir del .zip de PlatformIO).
'use strict';

const NrfDfu = (() => {
  const START = 3, INIT = 1, DATA = 4, STOP = 5, MODE_APP = 4;
  const CHUNK = 512, PAGE = 4096;
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  let seq = 0;

  const u32 = (v) => [v & 0xff, (v >> 8) & 0xff, (v >> 16) & 0xff, (v >>> 24) & 0xff];

  function crc16(bytes) {
    let crc = 0xffff;
    for (const b of bytes) {
      crc = ((crc >> 8) & 0x00ff) | ((crc << 8) & 0xff00);
      crc ^= b;
      crc ^= (crc & 0x00ff) >> 4;
      crc = (crc ^ ((crc << 8) << 4)) & 0xffff;
      crc = (crc ^ (((crc & 0x00ff) << 4) << 1)) & 0xffff;
    }
    return crc;
  }

  function hciPacket(payload) {
    seq = (seq + 1) % 8;
    const len = payload.length;
    const h = [
      seq | (((seq + 1) % 8) << 3) | (1 << 6) | (1 << 7),
      14 | ((len & 0x000f) << 4),
      (len & 0x0ff0) >> 4,
    ];
    h.push((~(h[0] + h[1] + h[2]) + 1) & 0xff);
    const body = [...h, ...payload];
    const crc = crc16(body);
    body.push(crc & 0xff, (crc >> 8) & 0xff);
    const out = [0xc0];
    for (const b of body) {
      if (b === 0xc0) out.push(0xdb, 0xdc);
      else if (b === 0xdb) out.push(0xdb, 0xdd);
      else out.push(b);
    }
    out.push(0xc0);
    return { bytes: new Uint8Array(out) };
  }

  class Link {
    constructor(port) { this.port = port; this.rx = []; }
    async open() {
      await this.port.open({ baudRate: 115200, flowControl: 'none' });
      this.writer = this.port.writable.getWriter();
      this.reader = this.port.readable.getReader();
      this.reading = (async () => {
        try {
          for (;;) {
            const { value, done } = await this.reader.read();
            if (done) break;
            this.rx.push(...value);
          }
        } catch {}
      })();
    }
    // Espera una trama SLIP completa (ACK) y devuelve su número de ack
    async ack(timeoutMs) {
      const t0 = performance.now();
      while (performance.now() - t0 < timeoutMs) {
        const s = this.rx.indexOf(0xc0);
        const e = s >= 0 ? this.rx.indexOf(0xc0, s + 1) : -1;
        if (e > s + 1) {
          const frame = this.rx.splice(0, e + 1).slice(s + 1, e);
          return (frame[0] >> 3) & 0x07;
        }
        if (e === s + 1) this.rx.splice(0, s + 1);  // dos 0xC0 seguidos
        await sleep(5);
      }
      return -1;
    }
    // Igual que adafruit-nrfutil: basta con recibir una trama de ACK (no valida su número)
    async send(payload, timeoutMs = 1000) {
      const p = hciPacket(payload);
      await this.writer.write(p.bytes);
      if ((await this.ack(timeoutMs)) < 0) throw new Error(T('El bootloader no responde (sin ACK)'));
    }
    async close() {
      try { await this.reader.cancel(); } catch {}
      try { this.reader.releaseLock(); this.writer.releaseLock(); } catch {}
      try { await this.port.close(); } catch {}
    }
  }

  // Reinicia una placa con Chirptenna (o cualquier firmware Adafruit con TinyUSB) al bootloader
  // serie: primero lo pide por el protocolo; si no contesta, "toque" a 1200 baudios.
  async function enterBootloader(port, alreadyOpenApp, extra = {}) {
    if (alreadyOpenApp) {
      await alreadyOpenApp.cmd({ cmd: 'dfu', mode: 'serial', ...extra });
      await sleep(300);
      await alreadyOpenApp.disconnect();
      return;
    }
    await port.open({ baudRate: 1200 });
    await sleep(100);
    await port.close();
  }

  // ¿Está entero lo descargado? El .dat acaba con el CRC16 del .bin. Se mira antes de borrar nada
  function check(bin, dat) {
    return bin.length > 4096 && dat.length >= 12 && (dat[dat.length - 2] | (dat[dat.length - 1] << 8)) === crc16(bin);
  }

  async function flash(port, bin, dat, onProgress = () => {}) {
    seq = 0;
    const link = new Link(port);
    await link.open();
    try {
      onProgress(0, T('Iniciando…'));
      // El borrado de flash tarda: el ACK del START puede llegar tarde
      const eraseMs = Math.max(500, (Math.floor(bin.length / PAGE) + 1) * 89.7);
      await link.send([...u32(START), ...u32(MODE_APP), ...u32(0), ...u32(0), ...u32(bin.length)],
        eraseMs + 2000);
      await sleep(eraseMs);
      onProgress(0, T('Paquete de inicio…'));
      await link.send([...u32(INIT), ...dat, 0, 0]);
      const total = Math.ceil(bin.length / CHUNK);
      for (let i = 0; i < total; i++) {
        await link.send([...u32(DATA), ...bin.subarray(i * CHUNK, (i + 1) * CHUNK)]);
        if (i % 8 === 0) await sleep(110);  // escritura de página (4 KB) en flash
        onProgress((i + 1) / total, T('Grabando {0}/{1}', i + 1, total));
      }
      await sleep(110);
      await link.send(u32(STOP), 3000);
      onProgress(1, T('Hecho: la placa se reinicia con el firmware nuevo'));
    } finally {
      await link.close();
    }
  }

  return { enterBootloader, flash, check };
})();
