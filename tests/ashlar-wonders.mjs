// Ashlar's wonders read stage by stage, through romdev on GL and WebGPU, from native-scale 4K frames at the table camera:
//
//   stages    four seats, the match held still early (ASHLAR_PAUSE_AT=1:2), every seat's wonder drawn as a chosen city-state
//             (ASHLAR_SHOW_CIVS: 0123, then 4560: all seven) with 0, 1, 2 and 3 stages raised (ASHLAR_SHOW_STAGES), and once
//             with k raised and no plan at all (ASHLAR_TEST_NO_PLAN=1). For each wonder and stage k, inside the stage's own
//             box on the canvas (the game reports it: ashlar.stage_box):
//               shows  the pixels where stage k raised differs from no stage at all (k+1 raised against k raised with
//                      no plan, CIE76 delta E above 10): the raised stage on screen
//               apart  the share of those pixels where the raised stage also differs from its plan (k+1 raised against
//                      k raised with only stage k's plan, ASHLAR_TEST_PLAN_ONLY=k; delta E above 10)
//               plan   the plan against nothing (only stage k's plan against no plan): its 95th percentile delta E
//             Each stage needs its raised pixels to be >= BUILT_FRAC of its box, >= APART of them told from the plan (the
//             plan a faint guide, a raised stage reads as raised), and a plan that still shows (p95 >= PLAN_P95).
//             CONTROL that must fail: ASHLAR_TEST_PLAN_SOLID=1 (the stages to come drawn as if raised).
//   grounding every raised stage's lowest point against the top of what it stands on (the plinth, or the stage under it):
//             ashlar.stages_floating must be 0 with stages checked. CONTROL that must fail: ASHLAR_TEST_LIFT=0.05.
//
// Frames and crops: out/gate/ashlar-wonders/<gpu>-*.png (each wonder at native scale at each stage, and a late table).
//
//   node tests/ashlar-wonders.mjs [--gpu gl|webgpu|gl,webgpu]
//   BG_CART_DIR=build/before-carts node tests/ashlar-wonders.mjs --shots   (another build: the table frames only)
import { spawnSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ashlar-wonders', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const SHOTS_ONLY = process.argv.includes('--shots');
const TAG = process.env.BG_CART_DIR ? 'before-' : '';
const OUT = join(ROOT, 'out', 'gate', 'ashlar-wonders');
mkdirSync(OUT, { recursive: true });
const BUILT_FRAC = 0.03, APART = 0.6, PLAN_P95 = 4;
const W = 3840, H = 2160;
const CIVS = ['the Bronze Sentinel', 'the Harbour Beacon', 'the Moon Temple', 'the Hanging Terraces', 'the Grove of Oaths', 'the Tomb of Kings', 'the Great Stair'];
const SETS = ['0123', '4560'];

const lin = (c) => { c /= 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; };
const LIN = Array.from({ length: 256 }, (_, i) => lin(i));
function lab(r, g, b) {
  const R = LIN[r], G = LIN[g], B = LIN[b];
  const X = (0.4124 * R + 0.3576 * G + 0.1805 * B) / 0.95047, Y = 0.2126 * R + 0.7152 * G + 0.0722 * B, Z = (0.0193 * R + 0.1192 * G + 0.9505 * B) / 1.08883;
  const f = (t) => (t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116);
  const fx = f(X), fy = f(Y), fz = f(Z);
  return [116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)];
}
function crop(im, out, x0, y0, w, h) {
  x0 = Math.max(0, Math.min(im.w - w, Math.round(x0))), y0 = Math.max(0, Math.min(im.h - h, Math.round(y0)));
  w = Math.min(w, im.w), h = Math.min(h, im.h);
  const b = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) b.set(im.rgba.subarray(((y0 + y) * im.w + x0) * 4, ((y0 + y) * im.w + x0 + w) * 4), y * w * 4);
  writePng(out, w, h, b);
}
// the delta E between two frames inside a box: mean, 95th percentile, share above 15
function dE(a, b, i) {
  const p = lab(a.rgba[i], a.rgba[i + 1], a.rgba[i + 2]), q = lab(b.rgba[i], b.rgba[i + 1], b.rgba[i + 2]);
  return Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
}
// raised (A), its plan (P), nothing (N) inside a box: where A shows, how much of it differs from P
function apart(A, P, N, [x0, y0, x1, y1]) {
  let box = 0, shows = 0, told = 0;
  for (let y = Math.max(0, y0); y <= Math.min(A.h - 1, y1); y++)
    for (let x = Math.max(0, x0); x <= Math.min(A.w - 1, x1); x++) {
      const i = (y * A.w + x) * 4;
      box++;
      if (dE(A, N, i) <= 10) continue;
      shows++;
      if (dE(A, P, i) > 10) told++;
    }
  return { frac: shows / Math.max(1, box), apart: told / Math.max(1, shows) };
}
function diff(a, b, [x0, y0, x1, y1]) {
  const d = [];
  for (let y = Math.max(0, y0); y <= Math.min(a.h - 1, y1); y++)
    for (let x = Math.max(0, x0); x <= Math.min(a.w - 1, x1); x++) {
      const i = (y * a.w + x) * 4;
      const p = lab(a.rgba[i], a.rgba[i + 1], a.rgba[i + 2]), q = lab(b.rgba[i], b.rgba[i + 1], b.rgba[i + 2]);
      d.push(Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]));
    }
  d.sort((u, v) => u - v);
  const moved = d.filter((v) => v > 3);
  return { med: moved.length ? moved[moved.length >> 1] : 0, mean: d.reduce((s, v) => s + v, 0) / Math.max(1, d.length), p95: d[Math.floor(d.length * 0.95)] || 0, frac: d.filter((v) => v > 15).length / Math.max(1, d.length) };
}

let failed = 0;
const MISSING = new Set(); /* program states a frame asked for that the table lacks (those draws are skipped) */
async function noteMissing(h) { /* the engine's pipeline report */
  const rep = await h.command('pipeline');
  if (!rep || typeof rep.missing_states !== 'string') throw new Error(`the pipeline reply has no missing_states (${JSON.stringify(rep).slice(0, 200)})`);
  for (const s of rep.missing_states.split('\n')) if (s.trim()) MISSING.add(s.trim());
}
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

async function frames(gpu, set, extra = '', names = [0, 1, 2, 3, 'none0', 'none1', 'none2', 'plan0', 'plan1', 'plan2']) {
  const h = await openCart('ashlar', { gpu, seed: null, tag: `wonders-${gpu}-${set}${extra ? '-c' : ''}`, load: { preferredSize: { width: W, height: H } } });
  const out = {};
  try {
    // every switch set before the game first reads it (romdev refuses a switch the run already read as unset)
    await h.command(`env ASHLAR_SEATS=c1,c1,c1,c1 ASHLAR_HELP=0 ASHLAR_PAUSE_AT=1:2 ASHLAR_SEED=4 BK_NO_HUD=1 ASHLAR_SHOW_CIVS=${set} ASHLAR_SHOW_STAGES=0 ASHLAR_TEST_NO_PLAN=0 ASHLAR_TEST_PLAN_SOLID=0 ASHLAR_TEST_LIFT=0 ASHLAR_TEST_PLAN_ONLY=`);
    await h.step(700 - h.frame);
    for (const n of names) {
      const s = String(n);
      const env = s.startsWith('none') ? `ASHLAR_SHOW_STAGES=${s.slice(4)} ASHLAR_TEST_NO_PLAN=1 ASHLAR_TEST_PLAN_ONLY=`
        : s.startsWith('plan') ? `ASHLAR_SHOW_STAGES=${s.slice(4)} ASHLAR_TEST_NO_PLAN=0 ASHLAR_TEST_PLAN_ONLY=${s.slice(4)}`
        : `ASHLAR_SHOW_STAGES=${n} ASHLAR_TEST_NO_PLAN=0 ASHLAR_TEST_PLAN_ONLY=`;
      await h.command(`env ASHLAR_SHOW_CIVS=${set} ${env} ${extra}`);
      await h.step(6);
      const file = join(OUT, `${gpu}-${set}-${n}${extra ? '-control' : ''}.png`);
      await h.shot(file);
      out[n] = { file, im: readImage(file), st: await h.state() };
      await noteMissing(h);
    }
  } finally { await h.close(); }
  return out;
}

const box = (st, seat, k) => {
  if (!(st['ashlar.canvas'][0] > 0 && st['ashlar.canvas'][1] > 0)) throw new Error(`the game reported no canvas (${st['ashlar.canvas']}): no stage boxes`);
  const b = st['ashlar.stage_box'], sx = W / st['ashlar.canvas'][0], sy = H / st['ashlar.canvas'][1], i = (seat * 3 + k) * 4;
  return [Math.floor(b[i] * sx), Math.floor(b[i + 1] * sy), Math.ceil(b[i + 2] * sx), Math.ceil(b[i + 3] * sy)];
};

function judge(gpu, f, set, label) {
  const res = [];
  for (let seat = 0; seat < 4; seat++) {
    const civ = +set[seat];
    for (let k = 0; k < 3; k++) {
      const bx = box(f[3].st, seat, k);
      const plan = diff(f[`plan${k}`].im, f[`none${k}`].im, bx), a = apart(f[k + 1].im, f[`plan${k}`].im, f[`none${k}`].im, bx);
      res.push({ civ, k, a, plan, ok: a.frac >= BUILT_FRAC && a.apart >= APART && plan.p95 >= PLAN_P95 });
    }
  }
  for (const r of res)
    console.log(`${gpu} ${label} ${CIVS[r.civ]} stage ${r.k + 1}: raised shows on ${(r.a.frac * 100).toFixed(0)}% of its box, ${(r.a.apart * 100).toFixed(0)}% of it told from the plan; the plan alone p95 ${r.plan.p95.toFixed(1)}`);
  return res;
}

async function table(gpu) { /* a late table, four seats, the self-playing cart */
  const h = await openCart('ashlar_auto', { gpu, seed: null, tag: `wonders-table-${gpu}`, load: { preferredSize: { width: W, height: H } } });
  try {
    await h.command('env ASHLAR_SEED=5 ASHLAR_PAUSE_AT=3:5 ASHLAR_SHOW_CIVS= ASHLAR_SHOW_STAGES= ASHLAR_TEST_NO_PLAN=0 ASHLAR_TEST_PLAN_SOLID=0 ASHLAR_TEST_LIFT=0 ASHLAR_TEST_PLAN_ONLY=');
    await h.step(5400 - h.frame);
    await h.shot(join(OUT, `${TAG}${gpu}-table.png`));
    const st = await h.state();
    if (!TAG) await noteMissing(h);
    return st;
  } finally { await h.close(); }
}

for (const gpu of gpusArg(process.argv)) {
  const st = await table(gpu);
  if (SHOTS_ONLY) continue;
  check(st['ashlar.stages_checked'] >= 0 && st['ashlar.stages_floating'] === 0, `${gpu} late table: ${st['ashlar.stages_checked']} raised stages checked, ${st['ashlar.stages_floating']} floating`);
  const all = [];
  for (const set of SETS) {
    const f = await frames(gpu, set);
    all.push(...judge(gpu, f, set, 'new'));
    const g = f[3].st;
    check(g['ashlar.stages_checked'] === 12 && g['ashlar.stages_floating'] === 0, `${gpu} ${set}: all ${g['ashlar.stages_checked']} raised stages stand on what is under them (worst gap ${g['ashlar.stage_gap_um']} millionths)`);
    for (let seat = 0; seat < 4; seat++) { /* native-scale crops of each wonder at each stage */
      const b = box(f[3].st, seat, 2), b0 = box(f[3].st, seat, 0);
      const x0 = Math.min(b[0], b0[0]) - 40, y0 = b[1] - 40, x1 = Math.max(b[2], b0[2]) + 40, y1 = b0[3] + 40;
      for (const n of [0, 1, 2, 3]) crop(f[n].im, join(OUT, `${gpu}-wonder${set[seat]}-stage${n}.png`), x0, y0, x1 - x0, y1 - y0);
    }
  }
  const civsSeen = new Set(all.map((r) => r.civ));
  check(civsSeen.size === 7 && all.every((r) => r.ok), `${gpu}: every stage of all ${civsSeen.size} wonders reads raised against planned (raised on >= ${BUILT_FRAC * 100}% of its box, >= ${APART * 100}% of that told from the plan, the plan still shows)`);
  const c = await frames(gpu, SETS[0], 'ASHLAR_TEST_PLAN_SOLID=1');
  const cr = judge(gpu, c, SETS[0], 'control');
  check(!cr.every((r) => r.ok), `CONTROL ${gpu}: stages drawn as raised before they are no longer read apart (${cr.filter((r) => !r.ok).length} of ${cr.length} fail)`);
  const l = await frames(gpu, SETS[0], 'ASHLAR_TEST_LIFT=0.05', [3]);
  check(l[3].st['ashlar.stages_floating'] > 0, `CONTROL ${gpu}: lifted stages float (${l[3].st['ashlar.stages_floating']} of ${l[3].st['ashlar.stages_checked']})`);
  writeFileSync(join(OUT, `${gpu}-wonders.json`), JSON.stringify(all.map((r) => ({ civ: r.civ, stage: r.k + 1, raised: r.a, plan: r.plan, ok: r.ok })), null, 1));
}
if (!SHOTS_ONLY) check(!MISSING.size, `every program the frames asked for is in the table${MISSING.size ? ' (missing: ' + [...MISSING].join(', ') + ')' : ''}`);
process.exit(failed ? 1 : 0);
