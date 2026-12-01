// What a Smokestack frame costs the GPU (the valley, its towns and cities, the track, a train on its run, four players'
// HUD), through romdev's frame({op:'timing'}) on the shipping cart (the engine's tools/lib/romdev-timing.mjs), on GL and
// WebGPU, 1080p: the self-playing cart, four CPUs, mid-game. The budget: 8 ms of GPU time a frame on the reference GPU
// (half a 60 Hz frame; a lane's timing scale maps another GPU to it; unscaled, the raw time must keep the budget).
// Control: the same check on a frame 10 ms dearer must fail. --cart <path> times another build (an older cart, to compare).
//   node tests/smokestack-perf.mjs [--gpu gl,webgpu] [--cart <cart.wasc>]   (a timing job: CW_GPU_KIND=timing on the GPU pool)
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { romdevTiming } from '../deps/cartwheel-engine/tools/lib/romdev-timing.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const arg = (name) => { const i = process.argv.indexOf(name); return i > 0 ? process.argv[i + 1] : null; };
const CART = resolve(ROOT, arg('--cart') || 'build/cart-wgpu/carts/smokestack_auto.wasc');
const GPUS = (arg('--gpu') || 'gl,webgpu').split(',');
const BUDGET = 8;
let fail = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) fail++; };
for (const gpu of GPUS) {
  let best = null;
  for (let k = 0; k < 3; k++) { /* a run another process shared the GPU with goes again; the quietest counts */
    const t = await romdevTiming({ cart: CART, gpu, commands: ['env SMOKESTACK_SEATS=c1,c2,c0,c1 SMOKESTACK_SEED=5'], warmup: 600, frames: 120, window: 120 });
    if (!best || t.gpuMs.mean < best.gpuMs.mean) best = t;
    if (!t.contention?.noisy) break;
  }
  const raw = best.gpuMs.mean, ref = best.scaledMs ? best.scaledMs.mean : raw; /* scaledMs: the reference GPU's stats through the lane's fit */
  check(ref <= BUDGET, `${gpu}: ${raw.toFixed(2)} ms of GPU a frame (reference ${ref.toFixed(2)} ms${best.scaledMs == null ? ', unscaled' : ''}), budget ${BUDGET} ms`);
  check(ref + 10 > BUDGET, `${gpu} CONTROL: the same frame 10 ms dearer (${(ref + 10).toFixed(2)} ms) breaks the budget: caught`);
}
process.exit(fail ? 1 : 0);
