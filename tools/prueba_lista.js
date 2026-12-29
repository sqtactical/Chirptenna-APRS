// Prueba en el PC de src/blocklist.h (la lista negra del digi):  node tools/prueba_lista.js
// Pasa el propio fichero a JavaScript quitando los tipos, así que se prueba el código real.
const fs = require('fs'), path = require('path'), assert = require('assert');
const src = fs.readFileSync(path.join(__dirname, '../src/blocklist.h'), 'utf8').replace(/\r/g, '').replace(/\/\/.*$/gm, '');
const cambia = (s, a, b) => { assert.ok(s.includes(a), `blocklist.h ha cambiado: ${a}`); return s.split(a).join(b); };
let c = src.slice(src.indexOf('struct BlockList {') + 'struct BlockList {'.length, src.lastIndexOf('\n};'));
c = cambia(c, 'static const int MAX = 64;', 'static MAX = 64;');
c = cambia(c, 'static const int SIZE = MAX * 10 + 1;', 'static SIZE = 64 * 10 + 1;');
c = cambia(c, 'static char upper(char c)', 'static upper(c)');
c = cambia(c, "c >= 'a' && c <= 'z' ? c - 32 : c", 'c ? c.toUpperCase() : c');
c = cambia(c, 'static bool sep(char c)', 'static sep(c)');
c = cambia(c, 'static bool has(const char* list, const char* call)', 'static has(list, call)');
c = cambia(c, 'static int clean(const char* in, char* out)', 'static clean(src, out)');
c = cambia(c, 'char word[10];', 'let word = [];');
c = cambia(c, 'out[0] = 0;', 'out.length = 0; out[0] = 0;');
c = cambia(c, 'in[i', 'src[i');
c = cambia(c, 'word[w] = 0;', 'word[w] = 0; const text = word.slice(0, w).join("");');
c = cambia(c, 'has(out, word)', 'has(txt(out), text)');
c = c.replace(/\b(upper|sep|has)\(/g, 'BlockList.$1(').replace(/static BlockList\./g, 'static ')
  .replace(/\bMAX\b(?! =)/g, 'BlockList.MAX').replace(/\b(int|bool|char) (?=\w)/g, 'let ');
const BlockList = new Function(`const txt = (a) => { let s = ''; for (let i = 0; a[i]; i++) s += a[i]; return s; };
  class BlockList {${c}}; BlockList.txt = txt; return BlockList;`)();

const limpia = (s) => { const out = []; const n = BlockList.clean(s, out); return [BlockList.txt(out), n]; };
const esta = (lista, call) => BlockList.has(lista, call);

assert.deepStrictEqual(limpia(' ea1abc, EB2XYZ-7;\n ea5jsq-15 '), ['EA1ABC,EB2XYZ-7,EA5JSQ-15', 3]);
assert.deepStrictEqual(limpia(''), ['', 0]);
// fuera lo que no puede ser un indicativo, y los repetidos (o ya cubiertos)
assert.deepStrictEqual(limpia('AB, -EA1, EA1-, EA1ABC-1-2, EA1ABC*, EA1ABCDEFG, EA1ABC, ea1abc, EA1ABC-7'), ['EA1ABC', 1]);
assert.deepStrictEqual(limpia('EA1ABC-7 EA1ABC'), ['EA1ABC-7,EA1ABC', 2]);

const L = 'EA1ABC,EB2XYZ-7,EA3DEF-1,EA4GHI-0';
assert.ok(esta(L, 'EA1ABC'));
assert.ok(esta(L, 'ea1abc-9'));
assert.ok(!esta(L, 'EA1ABCD'));
assert.ok(!esta(L, 'EA1AB'));
assert.ok(esta(L, 'EB2XYZ-7'));
assert.ok(!esta(L, 'EB2XYZ'));
assert.ok(!esta(L, 'EB2XYZ-9'));
assert.ok(esta(L, 'EA3DEF-1'));
assert.ok(!esta(L, 'EA3DEF-15'));
assert.ok(esta(L, 'EA4GHI'));
assert.ok(!esta(L, 'EA4GHI-5'));
assert.ok(!esta('', 'EA1ABC'));

// Capacidad: entran 64 de las largas y no se sale del sitio reservado
const muchas = Array.from({ length: 80 }, (_, i) => `EA${i % 10}${String.fromCharCode(65 + (i / 10 | 0))}AA-15`);
const [txt, n] = limpia(muchas.join(' '));
assert.strictEqual(n, 64);
assert.ok(txt.length < BlockList.SIZE, `${txt.length} >= ${BlockList.SIZE}`);
assert.ok(esta(txt, muchas[63]));
assert.ok(!esta(txt, muchas[64]));
console.log(`lista negra: todo bien (${n} estaciones en ${txt.length + 1} bytes)`);
