// The Water3D games (Cupola, Lantern Harbor) against the photosensitive flash rules (WCAG 2.3.1 and the Harding
// thresholds), through the engine's flash-check on romdev, GL and WebGPU, at High (the planar reflection drawn): twenty
// seconds of the self-playing cart, the camera over the moving sea, every frame checked, held to 2 flashes a second
// (under the rules' 3). flash-check runs its own control on the same frames with an 8 Hz full-screen strobe added,
// which must fail; it exits 0 only when the run passes and the control fails. With --old-reflection the same run is made
// with the reflection as before engine v0.93 (CW_TEST_WATER_REFL_HORIZON=0) and its numbers printed, for comparison.
// Also: the sea behind the title is lit (the title's tree is paused, so its frames hold still and a flash check of
// them proves nothing; frame 400, a patch of open water at the picture's edge, mean blue over 20 of
// 255). Before v0.93 the title's paused tree had not built the ripple grid yet, whose size 0 drew the water black (NaN);
// CONTROL: that size as before (CW_TEST_WATER_RIPPLE_ZERO=1) must draw the patch black (mean blue under 15).
//
//   node tests/water-flash.mjs <cupola|lanternharbor> [--gpu gl|webgpu|gl,webgpu] [--old-reflection]
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'water-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const game = process.argv[2];
if (!['cupola', 'lanternharbor'].includes(game)) { console.error('usage: water-flash.mjs <cupola|lanternharbor> [--gpu gl,webgpu] [--old-reflection]'); process.exit(2); }
const OUT = join(ROOT, 'out', 'gate', `${game}-flash`);
mkdirSync(OUT, { recursive: true });
const FROM = 60, FRAMES = 1260;

function flash(gpu, tag, env = {}) {
  const json = join(OUT, `${gpu}-${tag}.json`);
  rmSync(json, { force: true });
  const r = spawnSync(process.execPath, [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--host', 'romdev', '--app', `${game}_auto`,
    '--gpu', gpu, '--frames', String(FRAMES), '--from', String(FROM), '--max-flashes', '2', '--start-cmds', 'quality high', '--json', json,
    '--label', `${game} ${tag} (${gpu})`, ...(Object.keys(env).length ? ['--env', JSON.stringify(env)] : [])],
  { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT }, timeout: 900000 });
  console.log(`${r.stdout || ''}${r.stderr || ''}`.trim());
  if (!existsSync(json)) { console.log(`FAIL ${game} flash ${gpu} ${tag}: flash-check wrote no result (exit ${r.status})`); process.exit(r.status === 3 ? 3 : 1); }
  return { status: r.status, res: JSON.parse(readFileSync(json, 'utf8')) };
}

// open water at the title's frame 400 (1920 x 1080), clear of the island, the boats and the menu
const SEA = { cupola: [0, 0, 400, 160], lanternharbor: [0, 100, 160, 60] }[game];
async function seaBlue(gpu, env) {
  const h = await openCart(game, { gpu, seed: 1, tag: `sea-${game}-${gpu}` });
  const file = join(OUT, `${gpu}-title-sea${env ? '-control' : ''}.png`);
  try {
    if (env) await h.command(`env ${env}`);
    await h.step(400 - h.frame);
    await h.shot(file);
  } finally { await h.close(); }
  const im = readImage(file), [x0, y0, w, hh] = SEA;
  if (im.w !== 1920 || im.h !== 1080) throw new Error(`${file}: ${im.w}x${im.h}, expected 1920x1080`);
  let sum = 0;
  for (let y = y0; y < y0 + hh; y++) for (let x = x0; x < x0 + w; x++) sum += im.rgba[(y * im.w + x) * 4 + 2];
  return sum / (w * hh);
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const { status, res } = flash(gpu, 'fixed');
  if (status !== 0 || res.ok !== true) { failed++; console.log(`FAIL ${game} flash ${gpu}: ${(res.problems || []).join('; ') || `exit ${status}`}`); }
  else console.log(`ok   ${game} flash ${gpu}: the sea passes at 2 flashes a second, and the strobe control failed as it must`);
  const lit = await seaBlue(gpu, ''), black = await seaBlue(gpu, 'CW_TEST_WATER_RIPPLE_ZERO=1');
  if (!(lit > 20)) { failed++; console.log(`FAIL ${game} title sea ${gpu}: the open water is dark (mean blue ${lit.toFixed(1)})`); }
  else console.log(`ok   ${game} title sea ${gpu}: the open water is lit (mean blue ${lit.toFixed(1)})`);
  if (!(black < 15)) { failed++; console.log(`FAIL CONTROL ${game} title sea ${gpu}: the ripple grid's size 0 as before (CW_TEST_WATER_RIPPLE_ZERO=1) did not draw the water black (mean blue ${black.toFixed(1)})`); }
  else console.log(`ok   CONTROL ${game} title sea ${gpu}: the ripple grid's size 0 as before draws the water black (mean blue ${black.toFixed(1)})`);
  if (process.argv.includes('--old-reflection')) {
    const old = flash(gpu, 'old-reflection', { CW_TEST_WATER_REFL_HORIZON: '0' });
    console.log(`info ${game} flash ${gpu}, the reflection as before v0.93: ${old.res.ok ? 'passes' : `fails (${(old.res.problems || []).join('; ')})`}`);
  }
}
process.exit(failed ? 1 : 0);
