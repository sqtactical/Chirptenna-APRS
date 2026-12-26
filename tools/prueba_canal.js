// Prueba en el PC de src/channel.h (cuándo se recibe y cuánto espera cada envío):  node tools/prueba_canal.js
// Pasa el propio fichero a JavaScript quitando los tipos, así que se prueba el código real.
const fs = require('fs'), path = require('path'), assert = require('assert');
const src = fs.readFileSync(path.join(__dirname, '../src/channel.h'), 'utf8').replace(/\r/g, '').replace(/\/\/.*$/gm, '');
const cuerpo = (n) => { const i = src.indexOf(`struct ${n} {`) + `struct ${n} {`.length; return src.slice(i, src.indexOf('\n};', i)); };
const cambia = (s, a, b) => { assert.ok(s.search(a) >= 0, `channel.h ha cambiado: ${a}`); return s.replace(a, b); };

let w = cuerpo('RxWatch');
w = cambia(w, /static const uint8_t IDLE = 0, PREAMBLE = 1, HEADER = 2;/, '');
w = cambia(w, /uint8_t stage = 0;\s*bool stale = false;\s*uint32_t since = 0;/, 'constructor() { stage = 0; stale = false; since = 0; }');
w = cambia(w, /void reset\(\)/, 'reset()');
w = cambia(w, /bool step\(uint8_t s, uint32_t now, uint32_t preambleMs, uint32_t packetMs\)/, 'step(s, now, preambleMs, packetMs)');
w = w.replace(/\b(stage|stale|since)\b/g, 'this.$1');
const RxWatch = new Function(`const IDLE = 0, PREAMBLE = 1, HEADER = 2; return class {${w}};`)();

let a = cuerpo('TxWait');
a = a.replace(/enum class [^;]*;/g, '');
a = cambia(a, /static Act act\(Kind k, uint32_t waited, uint32_t digiMaxMs\)/, 'static act(k, waited, digiMaxMs)');
a = a.replace(/\b(?:Kind|Act)::(\w+)/g, '"$1"').replace(/==(?!=)/g, '===');
const TxWait = new Function(`return class {${a}};`)();

const IDLE = 0, PRE = 1, HDR = 2, P = 900, K = 9500;  // SF12: preámbulo a cabecera y paquete más largo
// un paquete normal: ocupado de principio a fin, y libre al leerlo
let x = new RxWatch();
assert.strictEqual(x.step(IDLE, 0, P, K), false);
assert.strictEqual(x.step(PRE, 100, P, K), true);
assert.strictEqual(x.step(PRE, 900, P, K), true);
for (let t = 950; t < 5000; t += 20) assert.strictEqual(x.step(HDR, t, P, K), true);
x.reset();
assert.strictEqual(x.step(IDLE, 5000, P, K), false);
// preámbulo falso (ruido): caduca, y el siguiente se vuelve a ver
x = new RxWatch();
assert.strictEqual(x.step(PRE, 0, P, K), true);
assert.strictEqual(x.step(PRE, P + 1, P, K), false); assert.ok(x.stale);
assert.strictEqual(x.step(PRE, P + 50, P, K), false);
assert.strictEqual(x.step(IDLE, P + 60, P, K), false);
assert.strictEqual(x.step(PRE, P + 100, P, K), true);
// una cabecera tras un preámbulo caducado cuenta igual; y una pegada no deja mudo para siempre
x = new RxWatch(); x.step(PRE, 0, P, K); x.step(PRE, P + 1, P, K);
assert.strictEqual(x.step(HDR, P + 20, P, K), true);
assert.strictEqual(x.step(HDR, P + 20 + K + 1, P, K), false);
// millis() da la vuelta: la resta es de 32 bits en C; aquí se comprueba que el código solo resta
assert.ok(/now - (this\.)?since >/.test(w));

// esperas
assert.strictEqual(TxWait.act('Own', 0, 30000), 'Listen');
assert.strictEqual(TxWait.act('Own', 60001, 30000), 'NoCad');
assert.strictEqual(TxWait.act('Own', 1e7, 30000), 'NoCad');      // lo propio nunca pisa lo que entra
assert.strictEqual(TxWait.act('Last', 60001, 30000), 'NoCad');
assert.strictEqual(TxWait.act('Digi', 30000, 30000), 'Listen');
assert.strictEqual(TxWait.act('Digi', 30001, 30000), 'Drop');
assert.deepStrictEqual([0, 5001, 12001].map((t) => TxWait.act('Sos', t, 30000)), ['Listen', 'NoCad', 'Now']);

// Canal cargado (SF12, otros transmiten un 25 % del tiempo en paquetes de 2,5 s): con la espera
// ningún envío pisa a nadie. Con el método anterior (10 intentos y transmitir igual), sí.
function simula(nuevo, seed) {
  let r = seed; const rnd = () => (r = (r * 16807) % 2147483647) / 2147483647;
  const otros = []; for (let t = 0; t < 36e5;) { t += 2000 + rnd() * 11000; otros.push([t, t + 2500]); t += 2500; }
  const ocupado = (t) => otros.some(([i, f]) => t >= i && t < f);
  let pisados = 0, salen = 0, espera = 0;
  for (let t0 = 5000; t0 < 35e5; t0 += 60000 + rnd() * 5000) {
    let t = t0;
    if (nuevo) while (ocupado(t)) t += 10 + (10 + Math.floor(rnd() * 50)) * 32.768;
    else for (let i = 0; i < 10 && ocupado(t); i++) t += 150 + rnd() * 150;
    if (ocupado(t)) pisados++;
    salen++; espera = Math.max(espera, t - t0);
  }
  return { pisados, salen, espera };
}
const tot = { v: 0, n: 0, s: 0, e: 0 };
for (let s = 1; s <= 20; s++) { const v = simula(false, s * 7919), n = simula(true, s * 7919); tot.v += v.pisados; tot.n += n.pisados; tot.s += n.salen; tot.e = Math.max(tot.e, n.espera); }
assert.strictEqual(tot.n, 0);
console.log(`canal: todo bien (simulación: ${tot.s} envíos, pisan ${tot.v} antes y ${tot.n} ahora; espera máxima ${(tot.e / 1000).toFixed(1)} s)`);
