// Smokestack's models through romdev on GL and on WebGPU: the cities' size and the locomotive's detail, measured, with
// pictures to look at.
//
//   node tests/smokestack-models.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/smokestack-models] [--measure]
//
// One run per GPU (the self-playing cart, four CPU seats, seed 5):
//   - the table at frame 650 (the whole valley mid-game): the game's numbers for its models (rl.town_*, rl.loco_tris);
//   - a city close-up (SMOKESTACK_CAM=city) and a train close-up (SMOKESTACK_CAM=train, after the first haul).
// Checks against the models before 2026-11-30 (OLD, measured on that cart with --measure): a city's buildings take a
// screen box at the table camera and a footprint at most 80% of the old ones and are no taller; the locomotive has at least three times
// the old triangles and stays inside its budget. CONTROL that must fail: the same checks on the old cart
// (BG_CART_DIR=<the old carts> node tests/smokestack-models.mjs) fail, so the checks can tell the models apart.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'smokestack-models', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/smokestack-models');
const MEASURE = argv.includes('--measure');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// the old models' numbers (measured with --measure on the cart before the new models)
const OLD = { town_px: 7081, town_cm2: 3117, town_mm: 410, loco_tris: 536 };
const LOCO_TRIS_MAX = 8000, TOWN_TRIS_MAX = 6000;
const ENV = 'SMOKESTACK_SEATS=c1,c2,c0,c1 SMOKESTACK_SEED=5';

async function run(gpu) {
  const shoot = async (name, frames, extra) => {
    const h = await openCart('smokestack_auto', { gpu, seed: 5, tag: `${gpu}-${name}` });
    try {
      await h.command(`env ${ENV}${extra ? ' ' + extra : ''}`);
      await h.step(frames - h.frame);
      await h.shot(join(OUT, `${gpu}-${name}.png`));
      const st = await h.state();
      check(!st['cw.three.missing'], `${gpu} ${name}: no program state missing from the table (${st['cw.three.missing_states'] || 'none'})`);
      return st;
    } finally { await h.close(); }
  };
  const st = await shoot('table', 650, '');
  const m = { town_tris: st['rl.town_tris'], town_cm2: st['rl.town_cm2'], town_mm: st['rl.town_mm'], town_px: st['rl.town_px'], loco_tris: st['rl.loco_tris'] };
  console.log(`${gpu}: ${JSON.stringify(m)}`);
  // the cities' colour rings on the table: each ring against the edge lines either side of it at least 3:1 (WCAG non-text
  // contrast), read from the frame at the points the game projects (rl.ring_px). CONTROL that must fail: the same colours
  // against the bare plaza (the old boundary) fall under 3:1 for the dark ring, so the measurement can tell.
  const img = readImage(join(OUT, `${gpu}-table.png`)), sx = img.w / 1920, sy = img.h / 1080;
  const px = (x, y) => { const i = 4 * (Math.round(y * sy) * img.w + Math.round(x * sx)); return [img.rgba[i], img.rgba[i + 1], img.rgba[i + 2]]; };
  const lum = (c) => { const l = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }; return 0.2126 * l(c[0]) + 0.7152 * l(c[1]) + 0.0722 * l(c[2]); };
  const ratio = (a, b) => { const x = lum(a) + 0.05, y = lum(b) + 0.05; return Math.max(x, y) / Math.min(x, y); };
  const rp = st['rl.ring_px'] || [];
  let cities = 0, minEdge = Infinity, minPlaza = Infinity;
  for (let k = 0; k < 16; k++) {
    if (!(rp[k * 8] >= 0)) continue;
    const pt = (i) => [rp[k * 8 + 2 * i], rp[k * 8 + 2 * i + 1]];
    const [plaza, , ring] = [0, 1, 2, 3].map((i) => px(...pt(i)));
    // each edge line is a few pixels wide: the pixel along the way from the ring's middle out to the plaza point (and to
    // the outer point) that stands out most from the ring is the line's own colour
    const across = (a, b) => { let best = null, br = 0; const n = Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1])); for (let t = 1; t <= n; t++) { const c = px(a[0] + (b[0] - a[0]) * t / n, a[1] + (b[1] - a[1]) * t / n), r = ratio(ring, c); if (r > br) br = r, best = c; } return [best, br]; };
    const [inner, ri] = across(pt(2), pt(0)), [outer, ro] = across(pt(2), pt(3));
    const e = Math.min(ri, ro), p = ratio(ring, plaza);
    console.log(`  city ${k}: ring ${ring} inner ${inner} outer ${outer} plaza ${plaza}: edges ${e.toFixed(2)}:1, plaza ${p.toFixed(2)}:1`);
    cities++, minEdge = Math.min(minEdge, e), minPlaza = Math.min(minPlaza, p);
  }
  if (!MEASURE) {
    check(cities >= 4 && minEdge >= 3, `${gpu}: every city ring (${cities}) stands out from its edge lines at least 3:1 (lowest ${minEdge.toFixed(2)}:1)`);
    check(minPlaza < 3, `${gpu}: CONTROL: a ring straight on the plaza falls under 3:1 (lowest ${minPlaza.toFixed(2)}:1), so the check can fail`);
  }
  await shoot('city', 650, 'SMOKESTACK_CAM=city SMOKESTACK_CLEAN=1');
  const tr = await shoot('train', 1150, 'SMOKESTACK_CAM=train SMOKESTACK_CLEAN=1');
  check(tr['rl.trains_run'] > 0, `${gpu}: a train has run by the train close-up (${tr['rl.trains_run']})`);
  if (MEASURE) return;
  check(m.town_px > 0 && m.town_px <= 0.8 * OLD.town_px, `${gpu}: a city's screen box at the table camera ${m.town_px} px2 <= 80% of the old ${OLD.town_px} (${(100 * m.town_px / OLD.town_px).toFixed(0)}%)`);
  check(m.town_cm2 > 0 && m.town_cm2 <= 0.8 * OLD.town_cm2, `${gpu}: a city's footprint ${m.town_cm2} cm2 <= 80% of the old ${OLD.town_cm2} (${(100 * m.town_cm2 / OLD.town_cm2).toFixed(0)}%)`);
  check(m.town_mm > 0 && m.town_mm <= OLD.town_mm, `${gpu}: a city's buildings ${m.town_mm} mm tall, no taller than the old ${OLD.town_mm}`);
  check(m.loco_tris >= 3 * OLD.loco_tris && m.loco_tris <= LOCO_TRIS_MAX, `${gpu}: the locomotive ${m.loco_tris} triangles, >= 3x the old ${OLD.loco_tris} and <= ${LOCO_TRIS_MAX}`);
  check(m.town_tris <= TOWN_TRIS_MAX, `${gpu}: a city ${m.town_tris} triangles <= ${TOWN_TRIS_MAX}`);
}

for (const gpu of gpusArg(process.argv)) {
  try { await run(gpu); } catch (e) { check(false, `${gpu}: ${e.message}`); }
}
console.log(failed ? `smokestack-models: ${failed} FAILED` : 'smokestack-models: all ok');
process.exit(failed ? 1 : 0);
