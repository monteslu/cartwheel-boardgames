// Cinder Run's GPU frame time with every car on the table: four CPU crews (twelve modelled cars) at the start line and
// again mid-race, through romdev (GL and WebGPU), on the High preset, against the 60 fps budget (16.7 ms). With a timing
// scale for the GPU it runs on (CW_GPU_TIMING_SCALE_*), the reference GPU's equivalent is the number judged.
//
//   node tests/cinderrun-frametime.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <a .wasc>] [--budget 16.7]
// The control that must fail: the same numbers against a budget of a tenth of the frame (no real frame fits it).
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { cartPath, gpusArg, ROOT } from './lib/romdev.mjs';
import { romdevTiming, timingScale, fmtMs } from '../deps/cartwheel-engine/tools/lib/romdev-timing.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-frametime', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const cart = opt('--cart', cartPath('cinderrun_auto')), budget = +opt('--budget', '16.7');
const commands = ['env CINDERRUN_SEATS=c1,c2,c0,c1 CINDERRUN_SEED=3', 'quality high', 'pipeline'];
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const scale = timingScale(gpu);
  for (const [label, at] of [['start line, twelve cars', 420], ['mid-race', 1800]]) {
    const t = await romdevTiming({ cart, gpu, commands, warmup: at - 60, frames: 60, window: 60 });
    if (!(t.gpuMs && t.gpuMs.mean > 0)) { failed++; console.log(`FAIL cinderrun frame time ${gpu} ${label}: no GPU time`); continue; }
    const judged = t.scaledMs ? t.scaledMs.mean : t.gpuMs.mean; /* the reference GPU's equivalent when the lane has a scale */
    const ok = judged <= budget, ctl = judged <= budget / 10;
    console.log(`${ok ? 'ok  ' : 'FAIL'} cinderrun frame time ${gpu} ${label}: ${fmtMs(t.gpuMs.mean, scale)} mean, p95 ${t.gpuMs.p95.toFixed(2)} ms raw (budget ${budget} ms)${t.contention && t.contention.noisy ? ' NOISY' : ''}`);
    if (!ok) failed++;
    if (ctl) { failed++; console.log(`FAIL control: ${judged.toFixed(2)} ms fits a tenth of the frame: the check cannot fail`); }
  }
}
process.exit(failed ? 1 : 0);
