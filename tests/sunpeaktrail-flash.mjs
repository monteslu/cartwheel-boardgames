// Sunpeak Trail against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds), through the engine's
// flash-check on romdev, GL and WebGPU: twenty seconds of the self-playing cart (four CPUs whose cursors hop across
// the hand, the market and the end-of-turn plates several times a second, the beats coming and going), every frame
// checked, held to 2 flashes a second (under the rules' 3). flash-check runs its own control on the same frames with
// an 8 Hz full-screen strobe added, which must fail; it exits 0 only when the run passes and the control fails.
//
//   node tests/sunpeaktrail-flash.mjs [--gpu gl|webgpu|gl,webgpu] [--cart <path>]   (--cart: another build to check)
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sunpeaktrail-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const cart = argv.includes('--cart') ? resolve(argv[argv.indexOf('--cart') + 1]) : null;
const OUT = join(ROOT, 'out', 'gate', 'sunpeaktrail-flash');
mkdirSync(OUT, { recursive: true });
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const json = join(OUT, `${gpu}${cart ? '-other' : ''}.json`);
  rmSync(json, { force: true });
  // frames 1800..3000: the CPUs well into the race, hands, market and plates busy
  const r = spawnSync(process.execPath, [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--host', 'romdev', '--app', 'sunpeaktrail_auto', '--gpu', gpu,
    '--frames', '3000', '--from', '1800', '--max-flashes', '2', '--json', json, '--label', `sunpeaktrail (${gpu})`, ...(cart ? ['--cart', cart] : [])],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT }, timeout: 900000 });
  console.log(`${r.stdout || ''}${r.stderr || ''}`.trim());
  if (!existsSync(json)) { console.log(`FAIL sunpeaktrail flash ${gpu}: flash-check wrote no result (exit ${r.status})`); process.exit(r.status === 3 ? 3 : 1); }
  const res = JSON.parse(readFileSync(json, 'utf8'));
  if (r.status !== 0 || res.ok !== true) { failed++; console.log(`FAIL sunpeaktrail flash ${gpu}: ${(res.problems || []).join('; ') || `exit ${r.status}`}`); }
  else console.log(`ok   sunpeaktrail flash ${gpu}: twenty seconds of play pass at 2 flashes a second, and the strobe control failed as it must`);
}
process.exit(failed ? 1 : 0);
