// Smalti's glass tiles read at the table: each tile's pattern stands out from its glass, each tile stands off every
// ground it lies on (the plaster player board, the clay displays, the green centre), and the five colours stay apart
// with normal vision and with protanopia, deuteranopia and tritanopia. Measured on the textures the game loads
// (games/smalti/assets/textures, made by games/smalti/art/make-art.mjs). No GPU.
//
//   node tests/smalti-tiles.mjs [--dir <textures>]
//
// pattern:   the relief (motif mask over 0.6) against the plain glass round it, WCAG ratio >= PATTERN (1.6:1: a
//            relief in the glass, not a print, but plain at a glance)
// stand-off: the better of the tile's rim and its body against each ground, >= 3:1 (WCAG 1.4.11, graphical objects)
// apart:     the body colours' smallest CIE76 distance under each vision >= 20 (BK_INKS_APART 12 is for text inks;
//            tiles are the game's whole language, so more)
// CONTROLS that must fail: the same tiles with the relief and the rim painted over in the plain glass colour (the
// tiles as a flat swatch); a pearl and a grey of one lightness.
import { join, resolve } from 'node:path';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';
import { COLOURS, motif } from '../games/smalti/art/make-art.mjs';
import { ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const DIR = resolve(argv.includes('--dir') ? argv[argv.indexOf('--dir') + 1] : join(ROOT, 'games/smalti/assets/textures'));
const PATTERN = 1.6, STANDOFF = 3, APART = 20;
const GROUND_FELT = [0xc4, 0xcc, 0xb6]; // src/view.c: the centre's felt

const lin = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; };
const lum = (c) => 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2]);
const ratio = (a, b) => (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
const enc = (v) => 255 * (v <= 0.0031308 ? v * 12.92 : 1.055 * v ** (1 / 2.4) - 0.055);
const CVD = [null,
  [0.152286, 1.052583, -0.204868, 0.114503, 0.786281, 0.099216, -0.003882, -0.048116, 1.051998],
  [0.367322, 0.860646, -0.227968, 0.280085, 0.672501, 0.047413, -0.011820, 0.042940, 0.968881],
  [1.255528, -0.076749, -0.178779, -0.078411, 0.930809, 0.147602, 0.004733, 0.691367, 0.303900]];
const VISION = ['normal vision', 'protanopia', 'deuteranopia', 'tritanopia'];
const see = (c, k) => {
  if (!CVD[k]) return c;
  const m = CVD[k], [r, g, b] = c.map(lin);
  return [m[0] * r + m[1] * g + m[2] * b, m[3] * r + m[4] * g + m[5] * b, m[6] * r + m[7] * g + m[8] * b].map((v) => enc(Math.min(1, Math.max(0, v))));
};
const lab = (c) => {
  const [r, g, b] = c.map(lin);
  const f = (t) => (t > 0.008856 ? Math.cbrt(t) : 7.787 * t + 16 / 116);
  const x = f((0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047), y = f(0.2126 * r + 0.7152 * g + 0.0722 * b), z = f((0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883);
  return [116 * y - 16, 500 * (x - y), 200 * (y - z)];
};
const dE = (a, b) => { const p = lab(a), q = lab(b); return Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]); };
const mean = (img, pick) => {
  const s = [0, 0, 0];
  let n = 0;
  for (let y = 0; y < img.h; y++) for (let x = 0; x < img.w; x++) if (pick(x, y)) { const o = (y * img.w + x) * 4; s[0] += img.rgba[o]; s[1] += img.rgba[o + 1]; s[2] += img.rgba[o + 2]; n++; }
  return s.map((v) => v / n);
};

function measure(tiles) {
  const board = readImage(join(DIR, 'board.png')), tray = readImage(join(DIR, 'tray.png'));
  const plaster = mean(board, (x, y) => x % 7 === 0 && y % 7 === 0); // mostly plaster, some cells and gold
  const clay = mean(tray, (x, y) => Math.hypot(x / tray.w * 2 - 1, y / tray.h * 2 - 1) < 0.6);
  const grounds = { 'player board': plaster, 'display well': clay, 'centre felt': GROUND_FELT };
  const rows = [], bodies = [];
  for (let k = 0; k < tiles.length; k++) {
    const img = tiles[k], N = img.w;
    const at = (x, y) => { const u = (x + 0.5) / N * 2 - 1, v = (y + 0.5) / N * 2 - 1; return { u, v, e: Math.max(Math.abs(u), Math.abs(v)), m: motif(k, u, v) }; };
    const relief = mean(img, (x, y) => { const p = at(x, y); return p.m > 0.6 && p.e < 0.85; });
    const body = mean(img, (x, y) => { const p = at(x, y); return p.m < 0.02 && p.e < 0.8; });
    const rim = mean(img, (x, y) => at(x, y).e > 0.96);
    bodies.push(body);
    const pattern = ratio(lum(relief), lum(body));
    const stand = Object.fromEntries(Object.entries(grounds).map(([g, c]) => [g, Math.max(ratio(lum(rim), lum(c)), ratio(lum(body), lum(c)))]));
    rows.push({ colour: COLOURS[k].name, pattern, stand });
  }
  let apart = Infinity, where = '';
  for (let v = 0; v < 4; v++) for (let i = 0; i < bodies.length; i++) for (let j = i + 1; j < bodies.length; j++) {
    const d = dE(see(bodies[i], v), see(bodies[j], v));
    if (d < apart) apart = d, where = `${COLOURS[i].name} and ${COLOURS[j].name}, ${VISION[v]}`;
  }
  return { rows, apart, where };
}
const judge = (m) => m.rows.every((r) => r.pattern >= PATTERN && Object.values(r.stand).every((s) => s >= STANDOFF)) && m.apart >= APART;

const tiles = COLOURS.map((c) => readImage(join(DIR, `tile_${c.name}.png`)));
const got = measure(tiles);
let failed = 0;
for (const r of got.rows) {
  const ok = r.pattern >= PATTERN && Object.values(r.stand).every((s) => s >= STANDOFF);
  if (!ok) failed++;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${r.colour}: pattern ${r.pattern.toFixed(2)}:1 (>= ${PATTERN}), stands off ${Object.entries(r.stand).map(([g, s]) => `${g} ${s.toFixed(2)}:1`).join(', ')} (>= ${STANDOFF})`);
}
const okA = got.apart >= APART;
if (!okA) failed++;
console.log(`${okA ? 'ok  ' : 'FAIL'} the five colours stay apart: closest ${got.apart.toFixed(1)} (${got.where}), >= ${APART}`);

// CONTROL: the tiles flattened to their plain glass colour (no relief, no rim)
const flat = tiles.map((img, k) => {
  const N = img.w, out = { w: img.w, h: img.h, rgba: new Uint8Array(img.rgba) };
  const body = mean(img, (x, y) => { const u = (x + 0.5) / N * 2 - 1, v = (y + 0.5) / N * 2 - 1; return motif(k, u, v) < 0.02 && Math.max(Math.abs(u), Math.abs(v)) < 0.8; });
  for (let i = 0; i < N * N; i++) out.rgba.set(body.map(Math.round), i * 4);
  return out;
});
const caughtFlat = !judge(measure(flat));
console.log(caughtFlat ? 'CONTROL the tiles as flat swatches fail: caught' : 'FAIL CONTROL not caught: flat swatches passed');
// CONTROL: a pearl and a grey of one lightness
const pearl = got.rows.length ? mean(tiles[4], () => true) : [200, 200, 200];
const g = Math.round(pearl.reduce((a, b) => a + b) / 3), caughtPair = dE(pearl, [g, g, g]) < APART;
console.log(caughtPair ? 'CONTROL a pearl and a grey of one lightness come together: caught' : 'FAIL CONTROL not caught: pearl and grey kept apart');
process.exit(failed || !caughtFlat || !caughtPair ? 1 : 0);
