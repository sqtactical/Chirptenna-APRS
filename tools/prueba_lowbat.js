// Prueba en el PC de src/lowbat.h (batería baja en uno o dos escalones):  node tools/prueba_lowbat.js
// Pasa el propio fichero a JavaScript quitando los tipos, así que se prueba el código real.
const fs = require('fs'), path = require('path'), assert = require('assert');
let s = fs.readFileSync(path.join(__dirname, '../src/lowbat.h'), 'utf8').replace(/\r/g, '').replace(/\/\/.*$/gm, '');
s = s.slice(s.indexOf('struct LowBat {') + 'struct LowBat {'.length, s.lastIndexOf('};'));
s = s.replace(/enum class Event[^;]*;/, '')
  .replace(/static const uint8_t N_STOP = (\d+), N_SLEEP = (\d+);/, 'static N_STOP = $1; static N_SLEEP = $2;')
  .replace(/static constexpr float V_NONE = ([\d.]+)f;/, 'static V_NONE = $1;')
  .replace(/bool noTx = false;/, 'noTx = false;').replace(/uint8_t nStop = 0, nSleep = 0;/, 'nStop = 0; nSleep = 0;')
  .replace(/void reset\(\)/, 'reset()').replace(/Event step\(/, 'step(').replace(/static bool sleepAtBoot/, 'static sleepAtBoot')
  .replace(/\b(float|bool) (?=\w+[,)])/g, '').replace(/Event::(\w+)/g, '"$1"')
  .replace(/\b(N_STOP|N_SLEEP|V_NONE)\b(?! =)/g, 'LowBat.$1')
  .replace(/(?<![.\w])(nStop|nSleep|noTx)\b(?! = (0|false);(?! nStop| \}))/g, (m) => 'this.' + m)
  .replace(/^(\s{4,})(nStop|noTx) = /gm, '$1this.$2 = ').replace(/reset\(\);/g, 'this.reset();')
  .replace(/reset\(\) \{[^}]*\}/, 'reset() { this.noTx = false; this.nStop = this.nSleep = 0; }');
const LowBat = new Function(`class LowBat {${s}}; return LowBat;`)();

const run = (vs, two, b = new LowBat()) => vs.map((v) => b.step(v, 3.4, 3.2, 3.6, two));
const rep = (v, n) => Array(n).fill(v);
const cuenta = (r, e) => r.filter((x) => x === e).length;

// una bajada momentánea al transmitir no hace nada
assert.deepStrictEqual(run([3.7, 3.3, 3.3, 3.7, 3.1, 3.7], true), rep('None', 6));
// tres lecturas bajas: deja de transmitir, una sola vez
let r = run(rep(3.35, 20), true);
assert.strictEqual(r.indexOf('StopTx'), 2); assert.strictEqual(cuenta(r, 'StopTx'), 1); assert.strictEqual(cuenta(r, 'Sleep'), 0);
// entre los umbrales no vuelve; al pasar del de vuelta, sí
r = run([...rep(3.35, 3), ...rep(3.5, 10), 3.6], true);
assert.strictEqual(cuenta(r, 'Resume'), 1); assert.strictEqual(r[13], 'Resume');
// dos escalones: se duerme, y siempre después de avisar
r = run(rep(3.1, 7), true);
assert.ok(r.indexOf('StopTx') < r.indexOf('Sleep')); assert.strictEqual(r.indexOf('Sleep'), 5);
// un escalón: nunca se duerme
assert.strictEqual(cuenta(run(rep(3.0, 500), false), 'Sleep'), 0);
// una lectura buena en medio reinicia la cuenta del sueño
assert.strictEqual(cuenta(run([...rep(3.1, 5), 3.3, ...rep(3.1, 5)], true), 'Sleep'), 0);
// sin batería (divisor al aire) no se duerme
assert.strictEqual(cuenta(run(rep(2.1, 500), true), 'Sleep'), 0);
// arranque
assert.strictEqual(LowBat.sleepAtBoot(3.5, 3.2, 3.6, true), true);
assert.strictEqual(LowBat.sleepAtBoot(3.6, 3.2, 3.6, true), false);
assert.strictEqual(LowBat.sleepAtBoot(3.3, 3.2, 3.6, false), false);
assert.strictEqual(LowBat.sleepAtBoot(3.1, 3.2, 3.6, false), true);
assert.strictEqual(LowBat.sleepAtBoot(0, 3.2, 3.6, true), false);
console.log('lowbat: todo bien');
