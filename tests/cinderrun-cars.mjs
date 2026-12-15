// Cinder Run's three car kinds tell apart at the table camera: by size and by shape, measured on the real cart's frames
// through romdev (GL and WebGPU), at native scale (1920x1080).
//
//   node tests/cinderrun-cars.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The test switch CINDERRUN_TEST_LINEUP parks three cars side by side across the middle row (no glow, no shadow) and
// hides every other car; a frame with the lineup and one without it, two frames apart, differ only where the cars are.
// Each kind is parked in all three lanes (ddd, hhh, sss: the far lanes look smaller, so kinds are compared lane by lane),
// live and wrecked (DDD, HHH, SSS). Per lane (a wreck by shape only: its charred shell on the dark road is only partly
// told from the road by a frame difference, so its pixel count understates it):
//   size: the Hammer covers at least 1.3 times the Sting's pixels and the Sting at least 1.3 times the Dart's;
//   shape: each kind's outline, scaled to the same box, differs from the others' by at least 0.12 (1 - overlap / union).
// The control that must fail: the same measure with the Dart's frames standing in for all three kinds (all three the
// same model). Native-scale crops of every car go to out/gate/cinderrun-cars for looking at.
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-cars', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = resolve(ROOT, 'out/gate/cinderrun-cars');
mkdirSync(OUT, { recursive: true });
const SIZE_RATIO = 1.3, SHAPE_DIFF = 0.12, LEVEL = 20, GRID_W = 64, GRID_H = 40;
const KINDS = ['Dart', 'Hammer', 'Sting'];

// the pixels that changed between two frames, as connected blobs (8-neighbour), biggest first
function blobs(a, b) {
  const { w, h } = a, on = new Uint8Array(w * h);
  for (let i = 0; i < w * h; i++) {
    const d = Math.max(Math.abs(a.rgba[4 * i] - b.rgba[4 * i]), Math.abs(a.rgba[4 * i + 1] - b.rgba[4 * i + 1]), Math.abs(a.rgba[4 * i + 2] - b.rgba[4 * i + 2]));
    on[i] = d > LEVEL ? 1 : 0;
  }
  const seen = new Uint8Array(w * h), out = [];
  for (let s = 0; s < w * h; s++) {
    if (!on[s] || seen[s]) continue;
    const px = [], stack = [s];
    seen[s] = 1;
    while (stack.length) {
      const p = stack.pop(), x = p % w, y = (p / w) | 0;
      px.push(p);
      for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
        const nx = x + dx, ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
        const q = ny * w + nx;
        if (on[q] && !seen[q]) { seen[q] = 1; stack.push(q); }
      }
    }
    let x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (const p of px) { const x = p % w, y = (p / w) | 0; x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
    out.push({ px, x0, y0, x1, y1, area: px.length, cy: (y0 + y1) / 2 });
  }
  return out.sort((p, q) => q.area - p.area);
}

// the three cars of a lineup frame, by lane (top of the picture first): the lineup stands in the middle of the picture
// (the middle row), so only changes in the middle 40% of its width count (the race goes on round it: dust, a die)
function lineup(withCars, without, tag) {
  const w = withCars.w;
  const bs = blobs(withCars, without).filter((b) => b.area > 150 && (b.x0 + b.x1) / 2 > w * 0.3 && (b.x0 + b.x1) / 2 < w * 0.7);
  if (bs.length < 3) throw new Error(`${tag}: ${bs.length} car blobs (want 3)`);
  const cars = bs.slice(0, 3).sort((p, q) => p.cy - q.cy);
  const small = bs.slice(3).reduce((n, b) => n + b.area, 0);
  if (small > cars.reduce((n, b) => n + b.area, 0) * 0.1) throw new Error(`${tag}: ${small} changed pixels outside the three cars: the frames differ elsewhere`);
  return cars;
}

// a blob's outline scaled into a GRID_W x GRID_H box (its bounding box stretched), as a bit grid
function shapeOf(b, w) {
  const g = new Uint8Array(GRID_W * GRID_H), bw = b.x1 - b.x0 + 1, bh = b.y1 - b.y0 + 1;
  for (const p of b.px) {
    const x = p % w, y = (p / w) | 0;
    g[Math.min(GRID_H - 1, ((y - b.y0) * GRID_H / bh) | 0) * GRID_W + Math.min(GRID_W - 1, ((x - b.x0) * GRID_W / bw) | 0)] = 1;
  }
  return g;
}
const shapeDiff = (a, b) => { let i = 0, u = 0; for (let k = 0; k < a.length; k++) { i += a[k] & b[k]; u += a[k] | b[k]; } return 1 - i / u; };

function crop(img, b, file) {
  const m = 12, x0 = Math.max(0, b.x0 - m), y0 = Math.max(0, b.y0 - m), x1 = Math.min(img.w - 1, b.x1 + m), y1 = Math.min(img.h - 1, b.y1 + m);
  const cw = x1 - x0 + 1, ch = y1 - y0 + 1, px = new Uint8Array(cw * ch * 4);
  for (let y = 0; y < ch; y++) px.set(img.rgba.subarray(((y0 + y) * img.w + x0) * 4, ((y0 + y) * img.w + x1 + 1) * 4), y * cw * 4);
  writePng(file, cw, ch, px);
}

// the verdict on one set of cars (by kind, each an array of three lanes); returns the failures
function judge(by, label, { size = true } = {}) {
  const fails = [], rows = [];
  for (let lane = 0; lane < 3; lane++) {
    const [d, hm, st] = [by.Dart[lane], by.Hammer[lane], by.Sting[lane]];
    const hs = hm.area / st.area, sd = st.area / d.area;
    const sh = { 'Dart-Sting': shapeDiff(d.shape, st.shape), 'Sting-Hammer': shapeDiff(st.shape, hm.shape), 'Dart-Hammer': shapeDiff(d.shape, hm.shape) };
    rows.push(`  lane ${lane + 1}: px Dart ${d.area} Sting ${st.area} Hammer ${hm.area}  Hammer/Sting ${hs.toFixed(2)} Sting/Dart ${sd.toFixed(2)}  shape diff ${Object.entries(sh).map(([k, v]) => `${k} ${v.toFixed(2)}`).join(' ')}`);
    if (size && !(hs >= SIZE_RATIO)) fails.push(`${label} lane ${lane + 1}: Hammer/Sting ${hs.toFixed(2)} < ${SIZE_RATIO}`);
    if (size && !(sd >= SIZE_RATIO)) fails.push(`${label} lane ${lane + 1}: Sting/Dart ${sd.toFixed(2)} < ${SIZE_RATIO}`);
    for (const [k, v] of Object.entries(sh)) if (!(v >= SHAPE_DIFF)) fails.push(`${label} lane ${lane + 1}: ${k} shape diff ${v.toFixed(2)} < ${SHAPE_DIFF}`);
  }
  console.log(`${label}\n${rows.join('\n')}`);
  return fails;
}

let failed = 0;
const report = {};
for (const gpu of gpusArg(process.argv)) {
  const h = await openCart('cinderrun', { gpu, seed: null, tag: `cars-${gpu}`, load: { preferredSize: { width: 1920, height: 1080 } } });
  try {
    await h.command('env CINDERRUN_SEATS=p,h CINDERRUN_IDLE=0 CINDERRUN_SEED=5 CINDERRUN_TEST_LINEUP=none BK_NO_HUD=1');
    await h.step(240);
    const got = {};
    for (const spec of ['ddd', 'hhh', 'sss', 'DDD', 'HHH', 'SSS']) {
      await h.command('env CINDERRUN_TEST_LINEUP=none');
      await h.step(2);
      const fNone = join(OUT, `${gpu}-${spec}-none.png`);
      await h.shot(fNone);
      await h.command(`env CINDERRUN_TEST_LINEUP=${spec}`);
      await h.step(2);
      const fCars = join(OUT, `${gpu}-${spec}.png`);
      await h.shot(fCars);
      const a = readImage(fCars), b = readImage(fNone);
      if (a.w !== 1920 || a.h !== 1080) throw new Error(`${fCars}: ${a.w}x${a.h}, want 1920x1080 (native scale)`);
      const cars = lineup(a, b, `${gpu} ${spec}`);
      cars.forEach((c, lane) => { c.shape = shapeOf(c, a.w); crop(a, c, join(OUT, `${gpu}-${spec}-lane${lane + 1}.png`)); });
      got[spec] = cars;
    }
    const live = { Dart: got.ddd, Hammer: got.hhh, Sting: got.sss }, wreck = { Dart: got.DDD, Hammer: got.HHH, Sting: got.SSS };
    const fails = [...judge(live, `${gpu} live`), ...judge(wreck, `${gpu} wrecks (shape only: a charred shell on the dark road shows only part of its size)`, { size: false })];
    const control = judge({ Dart: got.ddd, Hammer: got.ddd, Sting: got.ddd }, `${gpu} control (the Dart's model for all three)`);
    report[gpu] = Object.fromEntries(Object.entries(got).map(([k, v]) => [k, v.map((c) => ({ area: c.area, box: [c.x1 - c.x0 + 1, c.y1 - c.y0 + 1] }))]));
    if (fails.length) { failed++; console.log(`FAIL cinderrun cars ${gpu}:\n  ${fails.join('\n  ')}`); }
    else console.log(`ok   cinderrun cars ${gpu}: each kind clearly bigger than the last and a shape of its own; each wreck a shape of its own`);
    if (!control.length) { failed++; console.log(`FAIL cinderrun cars ${gpu}: the control (one model for all three) passed: the check cannot fail`); }
    else console.log(`ok   cinderrun cars ${gpu}: the control failed as it must (${control.length} failures)`);
  } finally {
    await h.close();
  }
}
writeFileSync(join(OUT, 'footprints.json'), JSON.stringify(report, null, 1));
process.exit(failed ? 1 : 0);
