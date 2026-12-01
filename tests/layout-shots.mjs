// Layout pictures: many games' shots in ONE run (one pool job), each at 1920x1080 (or its size) on its own host, frames stepped in
// ranges, never a call a frame. Pictures to look at, not a gate.
//
//   node tests/layout-shots.mjs <spec.json> [--out out/layout-shots]
// spec.json: [{ "file": "vw-4p", "game": "vinewright", "gpu": "gl", "env": "VINEWRIGHT_SEATS=c0:c0:c0:c0 VINEWRIGHT_SEED=7",
//               "at": 1800, "shots": [[1800, "a"], [2400, "b"]], "input": [["south", 4], [null, 30]], "cartDir": "build/before",
//               "fields": ["vw.turn"], "size": [3840, 2160] }]   (fields: debug fields printed with each shot; size: the window, 1920x1080 when left out)
// Each entry loads the cart (cartDir: another build's carts), sets env, steps to each shot's frame and writes
// <out>/<file>[-<suffix>].png; "input" (button, frames) pairs run after env and before the first step.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'layout-shots', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const spec = JSON.parse(readFileSync(resolve(ROOT, argv[0]), 'utf8'));
const OUT = resolve(ROOT, opt('--out', 'out/layout-shots'));
mkdirSync(OUT, { recursive: true });
const base = process.env.BG_CART_DIR;
let bad = 0;
for (const s of spec) {
  let h;
  try {
    if (s.cartDir) process.env.BG_CART_DIR = s.cartDir; else if (base) process.env.BG_CART_DIR = base; else delete process.env.BG_CART_DIR;
    h = await openCart(s.game, { gpu: s.gpu || 'gl', seed: null, tag: `ls-${s.file}`, load: { preferredSize: { width: (s.size || [1920])[0], height: (s.size || [0, 1080])[1] } } });
    if (s.env) await h.command(`env ${s.env}`);
    if (s.input) {
      await call('input', { op: 'sequence', steps: s.input.map(([b, n]) => ({ input: { ports: [b ? { [b]: true } : {}] }, frames: n })) }, h.session);
      await h.now();
    }
    const shots = s.shots || [[s.at || 1800, '']];
    for (const [at, suffix] of shots) {
      if (at > h.frame) await h.step(at - h.frame);
      const file = join(OUT, `${s.file}${suffix ? '-' + suffix : ''}.png`);
      await h.shot(file);
      let extra = "";
      if (s.fields) { const st = await h.state(); extra = " " + JSON.stringify(Object.fromEntries(s.fields.map((k) => [k, st[k]]))); }
      console.log(`${file} frame ${h.frame}${extra}`);
    }
  } catch (e) {
    bad++;
    console.error(`${s.file}: ${e.message}`);
  } finally {
    if (h) await h.close();
  }
}
process.exit(bad ? 1 : 0);
