// Tideholm's pieces checked against the rules' geometry and their colours, through romdev on GL and WebGPU, late in a
// seeded four-player game (the self-playing cart, seed 5, frame 2300, still in play: many paths, hamlets and towns):
//   - every path lies on its side: centred on the side's midpoint (within 3 mm, and at the land's height), turned along
//     it (within 2 degrees), flat (within 2 degrees); measured from the nodes' world transforms (`piececheck`);
//   - every hamlet and town is clear of the number tokens of its lands and of the paths' ends at its corner;
//   - every roof reads in its seat's colour: the median colour of a native-scale patch of each roof within 90 (RGB
//     distance) of the seat colour, for nine roofs in ten at least;
//   - the four seat colours are told apart under the three common colour blindnesses (simulated, CIELAB difference 20
//     at the least between any two).
//   - on a sea map (Crosswater, the same cart, seed 5, frame 2400): every ship at its place (within 2 mm of where the
//     rules put it) riding the water (its hull's waterline within 15 mm of the surface there, measured against the
//     water's own height function, `shipcheck`), and the pirate likewise;
// CONTROLS that must fail: a ship lifted 10 cm off the water (`shipcheck 0.1`); a path nudged 8 cm off its side (`piececheck 0.08`); the old dark roofs (TIDEHOLM_DARK_ROOFS=1);
// the old seat colours under deuteranopia. Pictures (whole frames, and close crops of a cluster of paths) in out/tideholm.
//   node tests/tideholm-pieces.mjs [--gpu gl,webgpu]
import { mkdirSync, readFileSync } from 'node:fs';
import { inflateSync } from 'node:zlib';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'tideholm-pieces', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = resolve(ROOT, 'out/tideholm');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

/* a PNG's pixels (8-bit RGB or RGBA, non-interlaced) */
function readPng(file) {
  const b = readFileSync(file);
  let w = 0, h = 0, type = 0;
  const idat = [];
  for (let o = 8; o < b.length;) {
    const len = b.readUInt32BE(o), t = b.toString('ascii', o + 4, o + 8), d = b.subarray(o + 8, o + 8 + len);
    if (t === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); type = d[9]; if (d[8] !== 8 || d[12]) throw new Error(`${file}: not an 8-bit plain PNG`); }
    if (t === 'IDAT') idat.push(d);
    o += 12 + len;
  }
  const bpp = type === 6 ? 4 : type === 2 ? 3 : 0;
  if (!bpp) throw new Error(`${file}: colour type ${type}`);
  const raw = inflateSync(Buffer.concat(idat)), px = Buffer.alloc(w * h * bpp), stride = w * bpp;
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], src = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    for (let x = 0; x < stride; x++) {
      const a = x >= bpp ? px[y * stride + x - bpp] : 0, up = y ? px[(y - 1) * stride + x] : 0, c = x >= bpp && y ? px[(y - 1) * stride + x - bpp] : 0;
      const p = a + up - c, pa = Math.abs(p - a), pb = Math.abs(p - up), pc = Math.abs(p - c);
      const pred = f === 0 ? 0 : f === 1 ? a : f === 2 ? up : f === 3 ? (a + up) >> 1 : pa <= pb && pa <= pc ? a : pb <= pc ? up : c;
      px[y * stride + x] = (src[x] + pred) & 255;
    }
  }
  return { w, h, bpp, px };
}
const SEAT = (() => { /* the seat colours, from the view's source */
  const m = /TH_SEAT_RGB\[TH_MAX_PLAYERS\] = \{ ([^}]*) \}/.exec(readFileSync(join(ROOT, 'games/tideholm/src/view.c'), 'utf8'));
  return m[1].split(',').map((s) => parseInt(s.trim(), 16));
})();
const rgbOf = (c) => [c >> 16 & 255, c >> 8 & 255, c & 255];
function roofColours(file, pts, n, k) {
  const img = readPng(file);
  let near = 0;
  const rows = [];
  for (let i = 0; i < n; i++) {
    const x = Math.round(pts[3 * i] * k), y = Math.round(pts[3 * i + 1] * k), seat = pts[3 * i + 2];
    const s = [[], [], []];
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) {
      const xx = Math.min(img.w - 1, Math.max(0, x + dx)), yy = Math.min(img.h - 1, Math.max(0, y + dy)), o = (yy * img.w + xx) * img.bpp;
      for (let ch = 0; ch < 3; ch++) s[ch].push(img.px[o + ch]);
    }
    const med = s.map((a) => a.sort((p, q) => p - q)[12]), want = rgbOf(SEAT[seat]);
    const d = Math.hypot(med[0] - want[0], med[1] - want[1], med[2] - want[2]);
    if (d <= 90) near++;
    rows.push(`${seat}:${d.toFixed(0)}`);
  }
  return { near, n, rows };
}

async function run(gpu, { dark = false } = {}) {
  const h = await openCart('tideholm_auto', { gpu, seed: 1, tag: `pieces-${gpu}${dark ? '-dark' : ''}` });
  try {
    await h.command(`env TIDEHOLM_SEATS=c1,c2,c0,c1 TIDEHOLM_SEED=5 TIDEHOLM_MAP=wild${dark ? ' TIDEHOLM_DARK_ROOFS=1' : ''}`);
    await h.step(2300 - h.frame);
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const st = await h.state();
    check(st['th.over'] === 0, `${gpu}: the game is still in play at frame 2300 (over ${st['th.over']}): the roofs are not under the results`);
    const file = join(OUT, `${gpu}-pieces${dark ? '-dark' : ''}.png`);
    await h.shot(file);
    const roofs = roofColours(file, st['th.roof_px'], st['th.roofs'], k);
    if (dark) {
      check(roofs.near < roofs.n * 0.9, `${gpu} CONTROL: the old dark roofs are not the seat colours (${roofs.near} of ${roofs.n} near: ${roofs.rows.join(' ')}): caught`);
      return;
    }
    check(roofs.n >= 8 && roofs.near >= roofs.n * 0.9, `${gpu}: the roofs are their seats' colours (${roofs.near} of ${roofs.n} within 90: ${roofs.rows.join(' ')})`);
    const asObj = (r) => (typeof r === 'string' ? JSON.parse(r) : r);
    const p = asObj(await h.command('piececheck'));
    check(p.paths >= 15 && p.pos_mm <= 3 && p.yaw_cdeg <= 200 && p.tilt_cdeg <= 200,
      `${gpu}: ${p.paths} paths on their sides (worst ${p.pos_mm} mm off the midpoint, ${p.yaw_cdeg / 100} degrees off the side, ${p.tilt_cdeg / 100} degrees tilted)`);
    check(p.buildings >= 8 && p.token_gap_mm >= 0 && p.path_gap_mm >= 0,
      `${gpu}: ${p.buildings} buildings clear of the number tokens (${p.token_gap_mm} mm at the closest) and of the paths' ends (${p.path_gap_mm} mm)`);
    if (gpu === gpus[0]) {
      const c = asObj(await h.command('piececheck 0.08'));
      check(c.pos_mm > 3, `${gpu} CONTROL: a path nudged 8 cm off its side is caught (${c.pos_mm} mm): caught`);
    }
  } finally {
    await h.close();
  }
}

async function sea(gpu) {
  const h = await openCart('tideholm_auto', { gpu, seed: 1, tag: `ships-${gpu}` });
  try {
    await h.command('env TIDEHOLM_SEATS=c1,c2,c0,c1 TIDEHOLM_SEED=5 TIDEHOLM_MAP=cross');
    await h.step(2400 - h.frame);
    await h.shot(join(OUT, `${gpu}-ships.png`));
    const asObj = (r) => (typeof r === 'string' ? JSON.parse(r) : r);
    const p = asObj(await h.command('shipcheck'));
    check(p.ships >= 4 && p.place_mm <= 2 && p.float_mm <= 15, `${gpu}: ${p.ships} ships at their places (worst ${p.place_mm} mm off) riding the water (worst ${p.float_mm} mm off the surface)`);
    check(p.pirate_float_mm >= 0 && p.pirate_float_mm <= 15, `${gpu}: the pirate rides the water (${p.pirate_float_mm} mm off the surface)`);
    if (gpu === gpus[0]) {
      const c = asObj(await h.command('shipcheck 0.1'));
      check(c.float_mm > 15, `${gpu} CONTROL: a ship lifted 10 cm off the water is caught (${c.float_mm} mm): caught`);
    }
  } finally {
    await h.close();
  }
}

/* the seat colours under colour blindness (Machado et al. 2009 matrices, severity 1), CIELAB differences */
function minDE(cols) {
  const lin = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); };
  const M = { none: null, deuteranopia: [[0.367, 0.861, -0.228], [0.280, 0.673, 0.047], [-0.012, 0.043, 0.969]],
    protanopia: [[0.152, 1.053, -0.205], [0.115, 0.786, 0.099], [-0.004, -0.048, 1.052]],
    tritanopia: [[1.256, -0.077, -0.179], [-0.078, 0.931, 0.148], [0.005, 0.691, 0.304]] };
  const lab = (r, g, b) => {
    const X = 0.4124 * r + 0.3576 * g + 0.1805 * b, Y = 0.2126 * r + 0.7152 * g + 0.0722 * b, Z = 0.0193 * r + 0.1192 * g + 0.9505 * b;
    const f = (t) => t > 0.008856 ? Math.cbrt(t) : 7.787 * t + 16 / 116;
    return [116 * f(Y) - 16, 500 * (f(X / 0.9505) - f(Y)), 200 * (f(Y) - f(Z / 1.089))];
  };
  let worst = Infinity, where = '';
  for (const [kind, m] of Object.entries(M)) {
    const L = cols.map((c) => { let v = rgbOf(c).map(lin); if (m) v = m.map((r) => Math.max(0, r[0] * v[0] + r[1] * v[1] + r[2] * v[2])); return lab(...v); });
    for (let i = 0; i < 4; i++) for (let j = i + 1; j < 4; j++) {
      const d = Math.hypot(...L[i].map((x, q) => x - L[j][q]));
      if (d < worst) worst = d, where = `${kind}, seats ${i + 1} and ${j + 1}`;
    }
  }
  return { worst, where };
}
const cb = minDE(SEAT), old = minDE([0xd5523f, 0x3f7fd6, 0x4fa65a, 0xe2b13c]);
check(cb.worst >= 20, `the four seat colours are told apart under colour blindness (smallest difference ${cb.worst.toFixed(1)}, ${cb.where})`);
check(old.worst < 20, `CONTROL: the old seat colours are too close (${old.worst.toFixed(1)}, ${old.where}): caught`);

const gpus = gpusArg(process.argv);
for (const gpu of gpus) await run(gpu);
for (const gpu of gpus) await sea(gpu);
await run(gpus[0], { dark: true });
console.log(failed ? `${failed} failed` : 'tideholm pieces: all passed');
process.exit(failed ? 1 : 0);
