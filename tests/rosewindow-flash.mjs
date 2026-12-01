// Rose Window against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds), through the engine's
// flash-check on romdev, GL and WebGPU: the opening of the four-seat CPU match: the windows rise, dice are rolled into the
// pool, set in the windows (their glass glowing brighter there) and panes light up behind them, every frame of it checked.
// flash-check runs its own control on the same frames with an 8 Hz full-screen strobe added, which must fail; it exits 0
// only when the match passes and the control fails.
//
//   node tests/rosewindow-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'rosewindow-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  /* seed 3: the match opening (the windows rise, the first roll tumbles into the pool, the first dice are set and their
   * panes light), the stretch that moves most: later stretches of a board game move too little to prove anything (mean
   * change under the check's floor), though none of them showed a flash either (frames 300 to 1320, 2026-11-30) */
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--app', 'rosewindow_auto', '--frames', '360', '--from', '60',
    '--gpu', gpu, '--host', 'romdev', '--env', JSON.stringify({ ROSEWINDOW_SEED: '3' }), '--label', `rosewindow ${gpu}`],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT } });
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  console.log(out.trim());
  if (r.status !== 0) { failed++; console.log(`FAIL rosewindow flash ${gpu} (exit ${r.status})`); }
  else console.log(`ok   rosewindow flash ${gpu}: no strobe, and the strobe control failed as it must`);
}
process.exit(failed ? 1 : 0);
