// Cinder Run against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds), through the engine's
// flash-check on romdev, GL and WebGPU: a stretch of a four-crew CPU race where cars are wrecked (blasts, fire, shots),
// every frame of it checked. flash-check runs its own control on the same frames with an 8 Hz full-screen strobe added,
// which must fail; it exits 0 only when the race passes and the control fails.
//
//   node tests/cinderrun-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  /* seed 3, four crews: three seconds round the first wreck going up (frame 1640 or so; cr.explosions counts them), when
   * the table moves most: a stretch of turns with nothing happening would prove nothing */
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--app', 'cinderrun_auto', '--frames', '1780', '--from', '1600',
    '--gpu', gpu, '--host', 'romdev', '--env', JSON.stringify({ CINDERRUN_SEATS: 'c1,c2,c0,c1', CINDERRUN_SEED: '3' }), '--label', `cinderrun ${gpu}`],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT } });
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  console.log(out.trim());
  if (r.status !== 0) { failed++; console.log(`FAIL cinderrun flash ${gpu} (exit ${r.status})`); }
  else console.log(`ok   cinderrun flash ${gpu}: no strobe, and the strobe control failed as it must`);
}
process.exit(failed ? 1 : 0);
