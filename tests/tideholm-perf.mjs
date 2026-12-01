// What a Tideholm frame costs the GPU with the sea on (the engine's water with its reflection, refraction, floor and
// foam, the shore, the island and four players' pieces), through romdev's frame({op:'timing'}) on the shipping cart
// (the engine's tools/lib/romdev-timing.mjs), on GL and WebGPU, 1080p: the self-playing cart, four CPUs, mid-game.
// The budget: 8 ms of GPU time a frame on the reference GPU (half a 60 Hz frame; a lane's timing scale maps another
// GPU to it; unscaled, the raw time must keep the budget). Control: the same check on a frame 10 ms dearer must fail.
//   node tests/tideholm-perf.mjs [--gpu gl,webgpu] [--map wild|outer|cross|saltwaste|scattered]   (a timing job: CW_GPU_KIND=timing on the GPU pool)
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { romdevTiming } from '../deps/cartwheel-engine/tools/lib/romdev-timing.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const CART = join(ROOT, 'build/cart-wgpu/carts/tideholm_auto.wasc');
const i = process.argv.indexOf('--gpu');
const GPUS = i > 0 ? process.argv[i + 1].split(',') : ['gl', 'webgpu'];
const BUDGET = 8;
const m = process.argv.indexOf('--map'), MAP = m > 0 ? process.argv[m + 1] : 'wild'; /* a sea map: ships and the pirate on the water too */
let fail = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) fail++; };
for (const gpu of GPUS) {
  let best = null;
  for (let k = 0; k < 3; k++) { /* a run another process shared the GPU with goes again; the quietest counts */
    const t = await romdevTiming({ cart: CART, gpu, commands: [`env TIDEHOLM_SEATS=c1,c2,c0,c1 TIDEHOLM_SEED=5 TIDEHOLM_MAP=${MAP}`], warmup: 900, frames: 120, window: 120 });
    if (!best || t.gpuMs.mean < best.gpuMs.mean) best = t;
    if (!t.contention?.noisy) break;
  }
  const raw = best.gpuMs.mean, ref = best.scaledMs ? best.scaledMs.mean : raw; /* scaledMs: the reference GPU's stats through the lane's fit */
  check(ref <= BUDGET, `${gpu} ${MAP}: ${raw.toFixed(2)} ms of GPU a frame (reference ${ref.toFixed(2)} ms${best.scaledMs == null ? ', unscaled' : ''}), budget ${BUDGET} ms`);
  check(ref + 10 > BUDGET, `${gpu} CONTROL: the same frame 10 ms dearer (${(ref + 10).toFixed(2)} ms) breaks the budget: caught`);
}
process.exit(fail ? 1 : 0);
