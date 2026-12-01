// Smokestack's models through romdev on GL and on WebGPU: the cities' size and the locomotive's detail, measured, with
// pictures to look at.
//
//   node tests/smokestack-models.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/smokestack-models] [--measure]
//
// One run per GPU (the self-playing cart, four CPU seats, seed 5):
//   - the table at frame 650 (the whole valley mid-game): the game's numbers for its models (rl.town_*, rl.loco_tris);
//   - a city close-up (SMOKESTACK_CAM=city) and a train close-up (SMOKESTACK_CAM=train, after the first haul).
// Checks against the models before 2026-11-30 (OLD, measured on that cart with --measure): a city's buildings take a
// screen box at the table camera of 75% to 80% of the old one (the first compact towns of 2026-11-30, COMPACT, took 59%
// and read too small), a footprint at most 90% of the old one, and are no taller; the locomotive has at least three
// times the old triangles and stays inside its budget. CONTROL that must fail: the same checks on an older cart
// (BG_CART_DIR=<the old carts> node tests/smokestack-models.mjs) fail, so the checks can tell the sizes apart.
// Clearances (rl.town_clear_mm, every city and town on the map, each building a footprint rectangle): at least
// CLEAR_MIN mm from the plaza's edge (the colour ring's inner edge line: the buildings stay on their own hex), from the
// goods row, from the lanes (the lines from the edges' middles to the station, the station itself aside) and from each
// other, and the lowest point on the plaza (rl.town_base_mm 0: nothing floats or sinks). CONTROL that must fail: the same
// measurement with the buildings 10% bigger (SMOKESTACK_TOWN_GROW=1.1) falls under the minimums.
// The colour rings (rl.ring_px, each city's far corners; per city the first seen clear of its buildings): each ring at
// least 3:1 against its edge lines. CONTROLS that must fail: the ring straight on the plaza under 3:1, and the far left
// corner alone (where the rings were read before the bigger buildings) with plaza points on buildings.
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
const COMPACT = { town_px: 4208, town_cm2: 2180, town_mm: 240 }; // 2026-11-30 (215dac2), measured the same way
const PX_MIN = 0.75, PX_MAX = 0.8;
const CLEAR_MIN = { edge: 10, goods: 10, lanes: 3, each_other: 3 };
const clearFails = (c) => Object.values(CLEAR_MIN).map((min, i) => !(c && c[i] >= min));
const LOCO_TRIS_MAX = 8000, TOWN_TRIS_MAX = 6000;
const ENV = 'SMOKESTACK_SEATS=c1,c2,c0,c1 SMOKESTACK_SEED=5';

async function run(gpu) {
  const shoot = async (name, frames, extra, after) => {
    const h = await openCart('smokestack_auto', { gpu, seed: 5, tag: `${gpu}-${name}` });
    try {
      await h.command(`env ${ENV}${extra ? ' ' + extra : ''}`);
      await h.step(frames - h.frame);
      await h.shot(join(OUT, `${gpu}-${name}.png`));
      const st = await h.state();
      check(!st['cw.three.missing'], `${gpu} ${name}: no program state missing from the table (${st['cw.three.missing_states'] || 'none'})`);
      if (after) await after(h, st);
      return st;
    } finally { await h.close(); }
  };
  let grown = null;
  const st = await shoot('table', 650, '', async (h) => { // the control: the same host, the buildings measured 10% bigger
    await h.command('env SMOKESTACK_TOWN_GROW=1.1');
    await h.step(2);
    grown = (await h.state())['rl.town_clear_mm'];
  });
  const m = { town_tris: st['rl.town_tris'], town_cm2: st['rl.town_cm2'], town_mm: st['rl.town_mm'], town_px: st['rl.town_px'], loco_tris: st['rl.loco_tris'],
    town_clear_mm: st['rl.town_clear_mm'], town_base_mm: st['rl.town_base_mm'], grown_clear_mm: grown };
  console.log(`${gpu}: ${JSON.stringify(m)}`);
  // the cities' colour rings on the table: each ring against the edge lines either side of it at least 3:1 (WCAG non-text
  // contrast), read from the frame at the points the game projects (rl.ring_px: per city, out from the centre through
  // each of the ring's far left, far and far right corners, the plaza, the inner edge line, the ring and the outer edge
  // line). A building can stand in front of a corner, so per city the first corner seen clear is measured: its plaza
  // point is bare plaza (within TOL per channel of the median plaza: one material under one light), its ring point the
  // city's ring colour (within TOL of the median of its three corners) and its two edge lines one shade (they are). Every
  // city must have such a corner. CONTROLS that must fail: the ring straight on the plaza falls under 3:1 for the dark
  // ring, so the contrast measurement can tell; the far left corner alone (where the rings were read before the bigger
  // buildings) puts plaza points on buildings, so the clear-corner test can tell.
  const img = readImage(join(OUT, `${gpu}-table.png`)), sx = img.w / 1920, sy = img.h / 1080;
  const px = (x, y) => { const i = 4 * (Math.round(y * sy) * img.w + Math.round(x * sx)); return [img.rgba[i], img.rgba[i + 1], img.rgba[i + 2]]; };
  const lum = (c) => { const l = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }; return 0.2126 * l(c[0]) + 0.7152 * l(c[1]) + 0.0722 * l(c[2]); };
  const ratio = (a, b) => { const x = lum(a) + 0.05, y = lum(b) + 0.05; return Math.max(x, y) / Math.min(x, y); };
  const TOL = 24, near = (a, b) => a.every((v, c) => Math.abs(v - b[c]) <= TOL);
  const median = (cs) => [0, 1, 2].map((c) => cs.map((x) => x[c]).sort((p, q) => p - q)[cs.length >> 1]);
  const rp = st['rl.ring_px'] || [];
  const CORNER = ['far left', 'far', 'far right'];
  const at = [];
  for (let k = 0; k < 16; k++)
    for (let ci = 0; ci < 3; ci++) {
      const o = (k * 3 + ci) * 8;
      if (!(rp[o] >= 0)) continue;
      const pt = (i) => [rp[o + 2 * i], rp[o + 2 * i + 1]];
      const [plaza, , ring] = [0, 1, 2, 3].map((i) => px(...pt(i)));
      // each edge line is a few pixels wide: the pixel along the way from the ring's middle out to the plaza point (and to
      // the outer point) that stands out most from the ring is the line's own colour
      const across = (a, b) => { let best = null, br = 0; const n = Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1])); for (let t = 1; t <= n; t++) { const c = px(a[0] + (b[0] - a[0]) * t / n, a[1] + (b[1] - a[1]) * t / n), r = ratio(ring, c); if (r > br) br = r, best = c; } return [best, br]; };
      const [inner, ri] = across(pt(2), pt(0)), [outer, ro] = across(pt(2), pt(3));
      at.push({ k, ci, xy: pt(2), plaza, ring, inner, outer, edge: Math.min(ri, ro), onPlaza: ratio(ring, plaza) });
    }
  const plazaMed = median(at.map((x) => x.plaza));
  const ks = [...new Set(at.map((x) => x.k))];
  let minEdge = Infinity, minPlaza = Infinity;
  const unseen = [];
  for (const k of ks) {
    const mine = at.filter((x) => x.k === k), ringMed = median(mine.map((x) => x.ring));
    const pick = mine.find((x) => near(x.plaza, plazaMed) && near(x.ring, ringMed) && near(x.inner, x.outer));
    for (const x of mine) console.log(`  city ${k} ${CORNER[x.ci]} at ${x.xy}: ring ${x.ring} inner ${x.inner} outer ${x.outer} plaza ${x.plaza}: edges ${x.edge.toFixed(2)}:1, plaza ${x.onPlaza.toFixed(2)}:1${x === pick ? '  <- measured' : ''}`);
    if (!pick) { unseen.push(k); continue; }
    minEdge = Math.min(minEdge, pick.edge), minPlaza = Math.min(minPlaza, pick.onPlaza);
  }
  const farLeftOff = at.filter((x) => x.ci === 0 && !near(x.plaza, plazaMed)).map((x) => `city ${x.k} ${x.plaza}`);
  if (!MEASURE) {
    check(ks.length >= 4 && !unseen.length, `${gpu}: every city (${ks.length}) has a ring corner seen clear (bare plaza, its ring colour, both edge lines one shade)${unseen.length ? ': none for city ' + unseen.join(', ') : ''}`);
    check(ks.length - unseen.length >= 4 && minEdge >= 3, `${gpu}: every city ring stands out from its edge lines at least 3:1 (lowest ${minEdge.toFixed(2)}:1)`);
    check(minPlaza < 3, `${gpu}: CONTROL: a ring straight on the plaza falls under 3:1 (lowest ${minPlaza.toFixed(2)}:1), so the check can fail`);
    check(farLeftOff.length > 0, `${gpu}: CONTROL: at the far left corner alone plaza points land on buildings (${farLeftOff.join('; ') || 'none'}), so the clear-corner test can fail`);
  }
  await shoot('city', 650, 'SMOKESTACK_CAM=city SMOKESTACK_CLEAN=1');
  const tr = await shoot('train', 1150, 'SMOKESTACK_CAM=train SMOKESTACK_CLEAN=1');
  check(tr['rl.trains_run'] > 0, `${gpu}: a train has run by the train close-up (${tr['rl.trains_run']})`);
  if (MEASURE) return;
  const pct = (v, o) => `${(100 * v / o).toFixed(1)}%`;
  check(m.town_px >= PX_MIN * OLD.town_px && m.town_px <= PX_MAX * OLD.town_px, `${gpu}: a city's screen box at the table camera ${m.town_px} px2 is ${pct(m.town_px, OLD.town_px)} of the old ${OLD.town_px} (${100 * PX_MIN}% to ${100 * PX_MAX}%; the compact towns of 2026-11-30 took ${pct(COMPACT.town_px, OLD.town_px)})`);
  check(m.town_cm2 > 0 && m.town_cm2 <= 0.9 * OLD.town_cm2, `${gpu}: a city's footprint ${m.town_cm2} cm2 <= 90% of the old ${OLD.town_cm2} (${pct(m.town_cm2, OLD.town_cm2)})`);
  const names = Object.keys(CLEAR_MIN), c = m.town_clear_mm || [];
  check(clearFails(c).every((f) => !f), `${gpu}: every building clear of the plaza edge, goods row, lanes and each other: ${names.map((n, i) => `${n} ${c[i]} mm (>= ${CLEAR_MIN[n]})`).join(', ')}`);
  check(m.town_base_mm === 0, `${gpu}: the buildings stand on the plaza (lowest point ${m.town_base_mm} mm)`);
  check(clearFails(grown).some((f) => f), `${gpu}: CONTROL: buildings 10% bigger fall under a minimum (${names.map((n, i) => `${n} ${grown && grown[i]}`).join(', ')} mm), so the check can fail`);
  check(m.town_mm > 0 && m.town_mm <= OLD.town_mm, `${gpu}: a city's buildings ${m.town_mm} mm tall, no taller than the old ${OLD.town_mm}`);
  check(m.loco_tris >= 3 * OLD.loco_tris && m.loco_tris <= LOCO_TRIS_MAX, `${gpu}: the locomotive ${m.loco_tris} triangles, >= 3x the old ${OLD.loco_tris} and <= ${LOCO_TRIS_MAX}`);
  check(m.town_tris <= TOWN_TRIS_MAX, `${gpu}: a city ${m.town_tris} triangles <= ${TOWN_TRIS_MAX}`);
}

for (const gpu of gpusArg(process.argv)) {
  try { await run(gpu); } catch (e) { check(false, `${gpu}: ${e.message}`); }
}
console.log(failed ? `smokestack-models: ${failed} FAILED` : 'smokestack-models: all ok');
process.exit(failed ? 1 : 0);
