// Hoardwake's models on the table, through romdev on GL and on WebGPU (the dual cart, the self-playing burglars, seed
// 4):
//   - grounding: every prop (crystal caves, shops, pedestals and their treasures, chests, padlocks, the gate, the
//     dragon's hoard) and every idle burglar has its lowest point on the floor or table under it: within 20 mm above
//     or 40 mm into it (hoardwake.ground_*: the models' boxes through their nodes' transforms). CONTROL that must fail:
//     HOARDWAKE_TEST_LIFT=0.3 lifts them all 0.3 off their ground;
//   - photosensitivity: twenty seconds of three Normal CPUs at the game's own pace (the hoardwake cart, seats
//     c1,c1,c1: the crystal caves' slow glow, the dragon's breathing, eyes and rearing head, the burglars walking, the
//     HUD) checked frame by frame with the engine's flash-check (WCAG 2.3.1 and the Harding thresholds), held to 2
//     flashes a second; its 8 Hz strobe control must fail. (The self-playing cart's short beats change the HUD's
//     banners and the deep row about three times a second: that pace is the fast cart's, not a player's.)
//   - pictures to look at: the table camera mid-game, and the same frame cropped at native scale round the dragon,
//     a crystal cave and the burglars (out/gate/hoardwake-look/).
//
//   node tests/hoardwake-look.mjs [--gpu gl|webgpu|gl,webgpu] [--no-flash]
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'hoardwake-look', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out', 'gate', 'hoardwake-look');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const say = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

async function ground(gpu, lift) {
  const h = await openCart('hoardwake_auto', { gpu, seed: 1, tag: `look-${gpu}-${lift ? 'lift' : 'ground'}` });
  try {
    await h.command(`env HOARDWAKE_SEED=4${lift ? ` HOARDWAKE_TEST_LIFT=${lift}` : ''}`);
    await h.step(1300 - h.frame);
    const st = await h.state();
    if (!lift) await h.shot(join(OUT, `${gpu}-table.png`));
    return { checked: st['hoardwake.ground_checked'], off: st['hoardwake.ground_off'], worst: st['hoardwake.ground_worst_mm'] };
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) {
  const g = await ground(gpu, 0), c = await ground(gpu, 0.3);
  say(g.checked >= 30 && g.off === 0, `${gpu}: ${g.checked} props and burglars stand on their ground (worst ${g.worst} mm, ${g.off} off)`);
  say(c.off >= c.checked - 4 && c.off > 0, `CONTROL ${gpu}: lifted 0.3 (HOARDWAKE_TEST_LIFT), ${c.off} of ${c.checked} are caught off their ground (worst ${c.worst} mm)`);
  if (!argv.includes('--no-flash')) {
    const json = join(OUT, `${gpu}-flash.json`);
    rmSync(json, { force: true });
    const r = spawnSync(process.execPath, [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--host', 'romdev', '--app', 'hoardwake', '--gpu', gpu,
      '--frames', '1260', '--from', '60', '--max-flashes', '2', '--json', json, '--label', `hoardwake (${gpu})`, '--env', JSON.stringify({ HOARDWAKE_SEATS: 'c1,c1,c1', HOARDWAKE_SEED: '4' })],
    { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT }, timeout: 900000 });
    console.log(`${r.stdout || ''}${r.stderr || ''}`.trim());
    if (!existsSync(json)) { console.log(`FAIL ${gpu} flash: flash-check wrote no result (exit ${r.status})`); process.exit(r.status === 3 ? 3 : 1); }
    const res = JSON.parse(readFileSync(json, 'utf8'));
    say(r.status === 0 && res.ok === true, `${gpu}: twenty seconds of play pass the photosensitive flash rules at 2 flashes a second, and the strobe control failed as it must${res.ok ? '' : ` (${(res.problems || []).join('; ')})`}`);
  }
}
process.exit(failed ? 1 : 0);
