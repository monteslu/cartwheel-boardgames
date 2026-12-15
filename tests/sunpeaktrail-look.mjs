// Sunpeak Trail's map reads at the table camera, through romdev on GL and WebGPU, on native-scale 4K frames:
//
//   kinds     every hex on screen that nothing covers (the game reports each hex's kind, strength and place:
//             sunpeaktrail.hex_px) is cut out as a disc of its top at native scale and described by its look: mean
//             CIE L*, a*, b* and the spread of L* (the dressing: trees, huts, rocks). Each hex is then named by the
//             nearest kind's average look, itself left out of that average (leave-one-out nearest centroid). The kinds
//             are told apart when at least 90% of all hexes and at least 75% of each kind's are named right.
//             CONTROL that must fail: SUNPEAKTRAIL_TEST_LOOK=1 dresses villages as jungle (the colour and the trees),
//             two kinds sharing a look, and the villages are then named wrong.
//   grounding sunpeaktrail.props scenery pieces are placed and sunpeaktrail.floating of them stand above the ground under
//             any of their foot (the game measures every foot vertex against the hex or table under it). Must be 0.
//             CONTROL that must fail: SUNPEAKTRAIL_TEST_LIFT=1 lifts every piece a little.
//   cost      the map's triangles and meshes and one explorer's triangles (reported; frame time is
//             tests/sunpeaktrail-look.mjs --timing).
//
// Frames: the self-playing cart mid-game on three routes (every kind of hex between them), with the HUD hidden (BK_NO_HUD)
// for the kinds, and the same frames with the HUD for the record; all in out/gate/sunpeaktrail-look/<gpu>-*.png, plus
// native-scale crops of the explorers (pawns-*.png) and of the terrace and its peak (peak-*.png).
//
//   node tests/sunpeaktrail-look.mjs [--gpu gl|webgpu|gl,webgpu] [--report]
//   node tests/sunpeaktrail-look.mjs --timing [--gpu ...]      frame time: the same frames timed in one romdev call
//   BG_CART_DIR=build/before-carts node tests/sunpeaktrail-look.mjs --report   (another build, numbers only)
import { spawnSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sunpeaktrail-look', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const REPORT = process.argv.includes('--report'), TIMING = process.argv.includes('--timing');
const TAG = process.env.BG_CART_DIR ? 'other-' : '';
const controls = !TAG || process.argv.includes('--controls');
const OUT = join(ROOT, 'out', 'gate', 'sunpeaktrail-look');
mkdirSync(OUT, { recursive: true });
const KINDS = ['jungle', 'water', 'village', 'rubble', 'camp', 'mountain', 'cave', 'terrace'];
const LIMIT = { all: 0.9, kind: 0.75, judged: 5 };
// the frames: route, seed, frame (the self-playing cart, four Normal CPUs)
const SHOTS = [
  { name: 'riverbend', env: 'SUNPEAKTRAIL_ROUTE=0 SUNPEAKTRAIL_SEED=4', frame: 2600 },
  { name: 'highland', env: 'SUNPEAKTRAIL_ROUTE=1 SUNPEAKTRAIL_SEED=8', frame: 1200 },
  { name: 'market', env: 'SUNPEAKTRAIL_ROUTE=2 SUNPEAKTRAIL_SEED=3', frame: 2400 },
  { name: 'late', env: 'SUNPEAKTRAIL_ROUTE=3 SUNPEAKTRAIL_SEED=5', frame: 4500 },
];

// ── colour maths ──
const lin = (c) => { c /= 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; };
const LIN = Array.from({ length: 256 }, (_, i) => lin(i));
function lab(r, g, b) {
  const R = LIN[r], G = LIN[g], B = LIN[b];
  const X = (0.4124 * R + 0.3576 * G + 0.1805 * B) / 0.95047, Y = 0.2126 * R + 0.7152 * G + 0.0722 * B, Z = (0.0193 * R + 0.1192 * G + 0.9505 * B) / 1.08883;
  const f = (t) => (t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116);
  const fx = f(X), fy = f(Y), fz = f(Z);
  return [116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)];
}
const mean = (v) => v.reduce((a, b) => a + b, 0) / v.length;

function describe(im, cx, cy, r) { /* the look of a disc: mean L*, a*, b*, spread of L* */
  const L = [], A = [], B = [];
  for (let y = Math.floor(cy - r); y <= Math.ceil(cy + r); y++)
    for (let x = Math.floor(cx - r); x <= Math.ceil(cx + r); x++) {
      if ((x - cx) ** 2 + (y - cy) ** 2 > r * r || x < 0 || y < 0 || x >= im.w || y >= im.h) continue;
      const i = (y * im.w + x) * 4, c = lab(im.rgba[i], im.rgba[i + 1], im.rgba[i + 2]);
      L.push(c[0]), A.push(c[1]), B.push(c[2]);
    }
  const m = mean(L);
  return [m, mean(A), mean(B), Math.sqrt(mean(L.map((v) => (v - m) ** 2)))];
}

async function capture(gpu, shot, extraEnv = '', hud = false) {
  const h = await openCart('sunpeaktrail_auto', { gpu, seed: null, tag: `look-${shot.name}-${gpu}`, load: { preferredSize: { width: 3840, height: 2160 } } });
  const file = join(OUT, `${TAG}${gpu}-${shot.name}${hud ? '-hud' : ''}${extraEnv ? '-control' : ''}.png`);
  try {
    await h.command(`env ${shot.env}${hud ? '' : ' BK_NO_HUD=1'}${extraEnv ? ' ' + extraEnv : ''}`);
    await h.step(shot.frame - h.frame);
    await h.shot(file);
    const st = await h.state();
    return { file, im: readImage(file), st };
  } finally { await h.close(); }
}

function samples(c) { /* every uncovered hex fully on screen: its kind and look */
  const px = c.st['sunpeaktrail.hex_px'] || [], out = [];
  const k = c.im.w / 1280; // canvas units to pixels
  for (let i = 0; i + 5 < px.length; i += 6) {
    const [kind, need, x, y, r, covered] = px.slice(i, i + 6);
    if (kind < 0 || covered) continue;
    const X = x * k, Y = y * k, R = r * k * 0.6;
    if (R < 10 || X - R < 0 || Y - R < 0 || X + R >= c.im.w || Y + R >= c.im.h) continue;
    out.push({ kind, need, f: describe(c.im, X, Y, R) });
  }
  return out;
}

function classify(all) { /* leave-one-out nearest centroid on standardised looks */
  const dims = all[0].f.length, mu = [], sd = [];
  for (let d = 0; d < dims; d++) { const v = all.map((s) => s.f[d]); mu[d] = mean(v); sd[d] = Math.sqrt(mean(v.map((x) => (x - mu[d]) ** 2))) || 1; }
  const z = all.map((s) => ({ ...s, z: s.f.map((v, d) => (v - mu[d]) / sd[d]) }));
  const by = {};
  for (const s of z) (by[s.kind] ||= []).push(s);
  const kinds = Object.keys(by).map(Number).filter((k) => by[k].length >= 2);
  const right = {}, count = {}, confused = {};
  for (const s of z) {
    if (!kinds.includes(s.kind)) continue;
    let best = -1, bd = Infinity;
    for (const k of kinds) {
      const g = by[k].filter((t) => t !== s);
      const c = s.z.map((_, d) => mean(g.map((t) => t.z[d])));
      const dist = Math.hypot(...s.z.map((v, d) => v - c[d]));
      if (dist < bd) bd = dist, best = k;
    }
    count[s.kind] = (count[s.kind] || 0) + 1;
    if (best === s.kind) right[s.kind] = (right[s.kind] || 0) + 1;
    else (confused[s.kind] ||= {})[KINDS[best]] = ((confused[s.kind] || {})[KINDS[best]] || 0) + 1;
  }
  const per = Object.fromEntries(kinds.map((k) => [KINDS[k], { n: count[k], right: (right[k] || 0) / count[k], as: confused[k] || {} }]));
  const n = kinds.reduce((a, k) => a + count[k], 0), r = kinds.reduce((a, k) => a + (right[k] || 0), 0);
  return { all: n ? r / n : 0, n, per };
}
// (a kind seen on fewer than LIMIT.judged uncovered hexes is reported, not judged: two samples are no measurement)
const passes = (c) => c.all >= LIMIT.all && Object.values(c.per).every((p) => p.n < LIMIT.judged || p.right >= LIMIT.kind);

function crop(src, out, x0, y0, w, h) { /* a native-scale crop */
  const im = readImage(src);
  x0 = Math.max(0, Math.min(im.w - w, Math.round(x0))), y0 = Math.max(0, Math.min(im.h - h, Math.round(y0)));
  const b = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) b.set(im.rgba.subarray(((y0 + y) * im.w + x0) * 4, ((y0 + y) * im.w + x0 + w) * 4), y * w * 4);
  writePng(out, w, h, b);
}

let failed = 0;
const check = (ok, msg) => { if (REPORT) { console.log(`info ${msg}`); return; } console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const results = {};

if (TIMING) {
  for (const gpu of gpusArg(process.argv)) {
    const h = await openCart('sunpeaktrail_auto', { gpu, seed: 1, tag: `look-timing-${gpu}`, load: gpu === 'webgpu' ? { gpuTiming: true } : {} });
    try {
      await h.command('env SUNPEAKTRAIL_ROUTE=0 SUNPEAKTRAIL_SEED=4');
      await h.step(1500 - h.frame);
      const t = await h.timing({ warmup: 60, frames: 600, debugFields: ['sunpeaktrail.map_tris'] });
      writeFileSync(join(OUT, `${TAG}${gpu}-timing.json`), JSON.stringify(t, null, 1));
      const pick = (o) => o && typeof o === 'object' ? ['mean', 'p50', 'p95', 'max'].map((k) => `${k} ${o[k]?.toFixed?.(2) ?? o[k]}`).join(' ') : String(o);
      console.log(`${TAG}${gpu} timing: wall ${pick(t.wallMs)} | cpu ${pick(t.cpuMs)} | gpu ${pick(t.gpuMs)} | on ${JSON.stringify(t.gpu || t.device || '').slice(0, 160)}`);
    } finally { await h.close(); }
  }
  process.exit(0);
}

for (const gpu of gpusArg(process.argv)) {
  const all = [], shots = {};
  for (const shot of SHOTS) {
    const c = await capture(gpu, shot);
    shots[shot.name] = c;
    const s = samples(c);
    all.push(...s);
    const st = c.st;
    console.log(`${TAG}${gpu} ${shot.name}: ${s.length} hexes measured; map ${st['sunpeaktrail.map_tris']} triangles in ${st['sunpeaktrail.map_draws']} meshes, explorer ${st['sunpeaktrail.pawn_tris']} triangles, ${st['sunpeaktrail.props']} scenery pieces, ${st['sunpeaktrail.floating']} floating`);
    if (controls) check(st['sunpeaktrail.props'] > 0 && st['sunpeaktrail.floating'] === 0, `${gpu} ${shot.name}: nothing floats (${st['sunpeaktrail.floating']} of ${st['sunpeaktrail.props']} pieces)`);
    if (shot.name === 'riverbend') await capture(gpu, shot, '', true);
  }
  const c = classify(all);
  results[gpu] = c;
  console.log(`${TAG}${gpu} kinds: ${(c.all * 100).toFixed(1)}% of ${c.n} hexes named right; ` + Object.entries(c.per).map(([k, p]) => `${k} ${(p.right * 100).toFixed(0)}% of ${p.n}${Object.keys(p.as).length ? ' (as ' + JSON.stringify(p.as) + ')' : ''}`).join(', '));
  check(passes(c), `${gpu}: hex kinds told apart (>= ${LIMIT.all * 100}% overall, >= ${LIMIT.kind * 100}% each)`);
  // the crops the eye checks: explorers at native scale, the terrace and its peak
  const late = shots.late, px = late.st['sunpeaktrail.hex_px'] || [];
  let gx = 0, gy = 0, gn = 0;
  for (let i = 0; i + 5 < px.length; i += 6) if (px[i] === 7) gx += px[i + 2], gy += px[i + 3], gn++;
  if (gn) crop(late.file, join(OUT, `${TAG}${gpu}-peak.png`), gx / gn * 3 - 700, gy / gn * 3 - 700, 1400, 900);
  crop(shots.riverbend.file, join(OUT, `${TAG}${gpu}-pawns.png`), 3840 / 2 - 800, 2160 / 2 - 450, 1600, 900);
  if (controls) {
    // CONTROLS: villages dressed as jungle must be told apart no longer; lifted scenery must float
    const ctl = [];
    for (const shot of SHOTS.filter((s) => s.name === 'riverbend' || s.name === 'market')) ctl.push(...samples(await capture(gpu, shot, 'SUNPEAKTRAIL_TEST_LOOK=1')));
    const cc = classify(ctl);
    console.log(`${gpu} control kinds: ${(cc.all * 100).toFixed(1)}% of ${cc.n}; village ${JSON.stringify(cc.per.village)}`);
    check(!passes(cc) && cc.per.village && cc.per.village.right < LIMIT.kind, `CONTROL ${gpu}: villages dressed as jungle are no longer told apart`);
    const lift = await capture(gpu, SHOTS[1], 'SUNPEAKTRAIL_TEST_LIFT=1');
    check(lift.st['sunpeaktrail.floating'] > 0, `CONTROL ${gpu}: lifted scenery floats (${lift.st['sunpeaktrail.floating']} of ${lift.st['sunpeaktrail.props']})`);
  }
}
writeFileSync(join(OUT, `${TAG}look.json`), JSON.stringify(results, null, 1));
process.exit(failed ? 1 : 0);
