// Fever Line against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds), through the engine's
// flash-check on romdev, GL and WebGPU: twenty seconds of the self-playing team (cubes dropping in their glow, the
// danger halos breathing, outbreak ripples, the count badges), every frame checked, held to 2 flashes a second (under
// the rules' 3). flash-check runs its own control on the same frames with an 8 Hz full-screen strobe added, which
// must fail; it exits 0 only when the run passes and the control fails.
//
//   node tests/feverline-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'feverline-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out', 'gate', 'feverline-flash');
mkdirSync(OUT, { recursive: true });
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const json = join(OUT, `${gpu}.json`);
  rmSync(json, { force: true });
  // frames 3600..4860: later in the game, the map well filled with cubes and badges and outbreaks coming (earlier, with
  // the computers' turns one line under the map, the frames changed too little for the check to prove anything)
  const r = spawnSync(process.execPath, [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--host', 'romdev', '--app', 'feverline_auto', '--gpu', gpu,
    '--frames', '4860', '--from', '3600', '--max-flashes', '2', '--json', json, '--label', `feverline (${gpu})`],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT }, timeout: 900000 });
  console.log(`${r.stdout || ''}${r.stderr || ''}`.trim());
  if (!existsSync(json)) { console.log(`FAIL feverline flash ${gpu}: flash-check wrote no result (exit ${r.status})`); process.exit(r.status === 3 ? 3 : 1); }
  const res = JSON.parse(readFileSync(json, 'utf8'));
  if (r.status !== 0 || res.ok !== true) { failed++; console.log(`FAIL feverline flash ${gpu}: ${(res.problems || []).join('; ') || `exit ${r.status}`}`); }
  else console.log(`ok   feverline flash ${gpu}: twenty seconds of play pass at 2 flashes a second, and the strobe control failed as it must`);
}
process.exit(failed ? 1 : 0);
