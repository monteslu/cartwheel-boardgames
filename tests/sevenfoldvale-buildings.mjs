// Sevenfold Vale's buildings at the table camera, through romdev on GL and on WebGPU, with pictures to look at.
//
//   node tests/sevenfoldvale-buildings.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/sevenfoldvale-buildings]
//
// Per GPU (the self-playing cart, 1920 x 1080, the HUD off):
//   - the lineup (SEVENFOLDVALE_LINEUP=3: the five types side by side on two rows of the valley, the match held still,
//     no shadows) against the same hexes bare (LINEUP=4): the pixels that differ around each lineup hex are that
//     building as the table camera sees it. Per type: its on-screen width (the footprint across), height and area, at
//     native scale. Each type must be bigger than the one below it in rank (cottage, market, shrine, keep, sanctum)
//     by AREA_STEP in area, and every pair of types must differ by PAIR_MARGIN in width or height. Both rows (the
//     first seat's colour and the light third seat's) must pass.
//   - CONTROL: SEVENFOLDVALE_TEST_ONE_MODEL=1 draws every type with the cottage: the same measurement must fail.
//   - grounding: every lineup building's lowest point, read back from the scene, sits on its hex's top within
//     GROUND_UM micrometres; and so do the buildings of a four-player game near its end (frame LATE).
//     CONTROL: SEVENFOLDVALE_TEST_LIFT=0.05 (every building 5 cm up) must fail it.
//   - pictures: the lineup with shadows, a mid-game table and the crowded late-game valley.
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sevenfoldvale-buildings', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/sevenfoldvale-buildings');
mkdirSync(OUT, { recursive: true });
const APP = 'sevenfoldvale_auto';
const NAMES = ['', 'cottage', 'market', 'shrine', 'keep', 'sanctum'];
const AREA_STEP = 1.2;     // each type's on-screen area at least this many times the one below it in rank
const PAIR_MARGIN = 0.15;  // every pair of types: width or height apart by at least this (relative to the smaller)
const GROUND_UM = 1000;    // a building's foot within 1 mm of its hex's top
const HOLD = 150, MID = 700, LATE = 1420;
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

async function frameOf(gpu, env, frame, file) {
  const h = await openCart(APP, { gpu, seed: 1, tag: `sv-bld-${gpu}` });
  try {
    await h.command(`env SEVENFOLDVALE_CLEAN=1 ${env}`);
    await h.step(frame - h.frame);
    const st = await h.state();
    if (file) await h.shot(file);
    return st;
  } finally { await h.close(); }
}

// the buildings of the lineup as the camera sees them: the pixels that differ from the bare hexes, per lineup hex
function measure(withFile, bareFile, st, maskFile) {
  const a = readImage(withFile), b = readImage(bareFile);
  if (a.w !== b.w || a.h !== b.h) throw new Error('lineup pictures differ in size');
  const sc = a.w / st['sv.canvas'][0];
  const n = st['sv.lineup_n'], px = st['sv.lineup_px'], kind = st['sv.lineup_kind'], hex = st['sv.lineup_hex'];
  const mask = new Uint8Array(a.w * a.h);
  for (let i = 0; i < a.w * a.h; i++) {
    const d = Math.max(Math.abs(a.rgba[4 * i] - b.rgba[4 * i]), Math.abs(a.rgba[4 * i + 1] - b.rgba[4 * i + 1]), Math.abs(a.rgba[4 * i + 2] - b.rgba[4 * i + 2]));
    mask[i] = d > 24 ? 1 : 0;
  }
  const out = [], maskOut = maskFile ? new Uint8Array(a.w * a.h) : null;
  for (let row = 0; row < 2; row++) {
    const idx = [...Array(n).keys()].filter((i) => (row === 0 ? i < n / 2 : i >= n / 2));
    // pixels per metre along the row: the first and last hex are (col difference x 0.866) metres apart
    const first = idx[0], last = idx[idx.length - 1];
    const cols = hex[last] - hex[first]; // (one row: the index difference is the column difference)
    const ppm = Math.hypot(px[2 * last] - px[2 * first], px[2 * last + 1] - px[2 * first + 1]) * sc / (cols * 0.866);
    for (const i of idx) {
      const cx = px[2 * i] * sc, cy = px[2 * i + 1] * sc;
      const x0 = Math.max(0, Math.round(cx - 0.55 * ppm)), x1 = Math.min(a.w - 1, Math.round(cx + 0.55 * ppm));
      const y0 = Math.max(0, Math.round(cy - 1.5 * ppm)), y1 = Math.min(a.h - 1, Math.round(cy + 0.55 * ppm));
      // the building is the window's largest 8-connected patch of changed pixels (a stray ripple on the water
      // nearby is not); its area is its silhouette, each row filled between its patch's ends (dark windows that
      // match the land behind them still count)
      const W = x1 - x0 + 1, H = y1 - y0 + 1, comp = new Int32Array(W * H).fill(-1);
      let best = -1, bestN = 0, id = 0;
      for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
        if (!mask[(y0 + y) * a.w + x0 + x] || comp[y * W + x] >= 0) continue;
        let n = 0; const st = [y * W + x]; comp[y * W + x] = id;
        while (st.length) {
          const q = st.pop(), qx = q % W, qy = (q - qx) / W; n++;
          for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
            const nx = qx + dx, ny = qy + dy;
            if (nx < 0 || ny < 0 || nx >= W || ny >= H || comp[ny * W + nx] >= 0 || !mask[(y0 + ny) * a.w + x0 + nx]) continue;
            comp[ny * W + nx] = id; st.push(ny * W + nx);
          }
        }
        if (n > bestN) bestN = n, best = id;
        id++;
      }
      let area = 0, minx = 1e9, maxx = -1, miny = 1e9, maxy = -1;
      for (let y = 0; y < H; y++) {
        let l = -1, r = -1;
        for (let x = 0; x < W; x++) if (comp[y * W + x] === best) { if (l < 0) l = x; r = x; }
        if (l < 0) continue;
        area += r - l + 1;
        if (x0 + l < minx) minx = x0 + l; if (x0 + r > maxx) maxx = x0 + r; if (y0 + y < miny) miny = y0 + y; if (y0 + y > maxy) maxy = y0 + y;
        for (let x = l; x <= r; x++) if (maskOut) maskOut[(y0 + y) * a.w + x0 + x] = 1;
      }
      out.push({ row, kind: kind[i], hex: hex[i], area, w: maxx >= 0 ? maxx - minx + 1 : 0, h: maxy >= 0 ? maxy - miny + 1 : 0, ppm: Math.round(ppm) });
    }
  }
  if (maskFile) {
    const rgba = new Uint8Array(a.w * a.h * 4);
    for (let i = 0; i < a.w * a.h; i++) { const v = maskOut[i] ? 255 : mask[i] ? 90 : 0; rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = v; rgba[4 * i + 3] = 255; }
    writePng(maskFile, a.w, a.h, rgba);
  }
  return out;
}

// the rank and pair rules over one row's measurements: the problems (none: distinct)
function separation(rowM) {
  const p = [];
  const m = [...rowM].sort((x, y) => x.kind - y.kind);
  for (let i = 1; i < m.length; i++)
    if (!(m[i].area >= AREA_STEP * m[i - 1].area)) p.push(`${NAMES[m[i].kind]} area ${m[i].area} is not ${AREA_STEP}x the ${NAMES[m[i - 1].kind]}'s ${m[i - 1].area}`);
  for (let i = 0; i < m.length; i++)
    for (let j = i + 1; j < m.length; j++) {
      const dw = Math.abs(m[i].w - m[j].w) / Math.min(m[i].w, m[j].w), dh = Math.abs(m[i].h - m[j].h) / Math.min(m[i].h, m[j].h);
      if (!(Math.max(dw, dh) >= PAIR_MARGIN)) p.push(`${NAMES[m[i].kind]} and ${NAMES[m[j].kind]} differ by only ${(100 * dw).toFixed(0)}% in width and ${(100 * dh).toFixed(0)}% in height`);
    }
  for (const x of m) if (!(x.area > 200)) p.push(`${NAMES[x.kind]} on hex ${x.hex} drew only ${x.area} pixels`);
  return p;
}

const table = (ms) => ms.map((x) => `${NAMES[x.kind]} ${x.w}x${x.h} px, area ${x.area}`).join('; ');

for (const gpu of gpusArg(process.argv)) {
  const f = (name) => join(OUT, `${gpu}-${name}.png`);
  const bare = await frameOf(gpu, 'SEVENFOLDVALE_LINEUP=4', HOLD, f('lineup-bare'));
  const st = await frameOf(gpu, 'SEVENFOLDVALE_LINEUP=3', HOLD, f('lineup-noshadow'));
  check(st['sv.lineup_n'] === 10 && bare['sv.lineup_n'] === 10, `${gpu}: the lineup holds ten buildings (${st['sv.lineup_n']})`);
  if (st['sv.lineup_n'] !== 10) continue; // (nothing to measure)
  writeFileSync(join(OUT, `${gpu}-lineup-state.json`), JSON.stringify(st));
  const ms = measure(f('lineup-noshadow'), f('lineup-bare'), st, f('lineup-mask'));
  for (const row of [0, 1]) {
    const rm = ms.filter((x) => x.row === row);
    const p = separation(rm);
    check(p.length === 0, `${gpu}: row ${row + 1} (seat ${row === 0 ? 1 : 3}), ${rm[0].ppm} px a metre: ${table(rm)}${p.length ? ': ' + p.join('; ') : ''}`);
  }
  check(st['sv.grounded_checked'] === 10 && st['sv.ground_gap_um'] <= GROUND_UM,
    `${gpu}: the lineup's ten buildings stand on their hexes (${st['sv.grounded_checked']} checked, largest gap ${st['sv.ground_gap_um']} um)`);
  // CONTROL: one model for every type
  const one = await frameOf(gpu, 'SEVENFOLDVALE_LINEUP=3 SEVENFOLDVALE_TEST_ONE_MODEL=1', HOLD, f('control-one-model'));
  const cm = measure(f('control-one-model'), f('lineup-bare'), one);
  const cp = [0, 1].flatMap((row) => separation(cm.filter((x) => x.row === row)));
  check(cp.length > 0, `CONTROL ${gpu}: every type drawn with the cottage fails the lineup (${cp.length} problems, e.g. ${cp[0] || 'none'}): ${cp.length ? 'caught' : 'NOT CAUGHT'}`);
  // CONTROL: lifted off the hexes
  const lift = await frameOf(gpu, 'SEVENFOLDVALE_LINEUP=3 SEVENFOLDVALE_TEST_LIFT=0.05', HOLD, null);
  check(lift['sv.ground_gap_um'] > GROUND_UM, `CONTROL ${gpu}: buildings 5 cm up fail the grounding check (gap ${lift['sv.ground_gap_um']} um): ${lift['sv.ground_gap_um'] > GROUND_UM ? 'caught' : 'NOT CAUGHT'}`);
  // the pictures, and grounding in a real four-player game near its end
  await frameOf(gpu, 'SEVENFOLDVALE_LINEUP=1', HOLD, f('lineup'));
  await frameOf(gpu, 'SEVENFOLDVALE_SEATS=c1,c2,c0,c1', MID, f('mid-game'));
  const late = await frameOf(gpu, 'SEVENFOLDVALE_SEATS=c1,c2,c0,c1', LATE, f('late-game'));
  check(late['sv.grounded_checked'] >= 15 && late['sv.ground_gap_um'] <= GROUND_UM,
    `${gpu}: late in a four-player game ${late['sv.grounded_checked']} buildings stand on their hexes (largest gap ${late['sv.ground_gap_um']} um)`);
  console.log(`     ${gpu}: pictures in ${OUT}`);
}
console.log(failed ? `${failed} FAILED` : 'all ok');
process.exit(failed ? 1 : 0);
