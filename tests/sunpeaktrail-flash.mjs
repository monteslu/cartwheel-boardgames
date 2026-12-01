// Sunpeak Trail against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds), through the engine's
// flash-check on romdev, GL and WebGPU: a stretch of a four-explorer CPU game on the river route, the camera following
// each move past the camp fires, the cave crystals and the water. flash-check runs its own control on the same frames with an
// 8 Hz full-screen strobe added, which must fail; it exits 0 only when the game passes and the control fails.
//
//   node tests/sunpeaktrail-flash.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <another build's sunpeaktrail_auto.wasc>]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sunpeaktrail-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  /* the river route mid-game: explorers walking, the camera moving with them, the market changing */
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--app', 'sunpeaktrail_auto', '--frames', '2400', '--from', '2000',
    '--gpu', gpu, '--host', 'romdev', '--env', JSON.stringify({ SUNPEAKTRAIL_ROUTE: '0', SUNPEAKTRAIL_SEED: '4' }), '--label', `sunpeaktrail ${gpu}`,
    ...(process.argv.includes('--cart') ? ['--cart', process.argv[process.argv.indexOf('--cart') + 1]] : [])],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT } });
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  console.log(out.trim());
  if (r.status !== 0) { failed++; console.log(`FAIL sunpeaktrail flash ${gpu} (exit ${r.status})`); }
  else console.log(`ok   sunpeaktrail flash ${gpu}: no strobe, and the strobe control failed as it must`);
}
process.exit(failed ? 1 : 0);
