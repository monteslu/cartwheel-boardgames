// The rules card's open and close against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds),
// through the engine's flash-check on romdev: a person's match where the how-to-play card opens and closes on its own
// every half second (BK_RULES_CYCLE=30, drawn only: the card growing out of its corner of the screen and back, its dim
// swelling and fading), every frame checked, held to 2 flashes a second (under the rules' 3). flash-check runs its own
// control on the same frames with an 8 Hz full-screen strobe added, which must fail; it exits 0 only when the run
// passes and the control fails.
//
//   node tests/rules-flash.mjs [game ...] [--gpu gl|webgpu|gl,webgpu]     (default: sunpeaktrail feverline ashlar)
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'rules-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const games = argv.filter((a, i) => !a.startsWith('--') && argv[i - 1] !== '--gpu');
const SEATS = { crokinole: 'CRK_SEATS', northlightfair: 'NF_SEATS' };
const OUT = join(ROOT, 'out', 'gate', 'rules-flash');
mkdirSync(OUT, { recursive: true });
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  for (const game of games.length ? games : ['sunpeaktrail', 'feverline', 'ashlar']) {
    const json = join(OUT, `${game}-${gpu}.json`);
    rmSync(json, { force: true });
    const env = { [SEATS[game] || `${game.toUpperCase()}_SEATS`]: 'p,c1', BK_RULES_CYCLE: '30' };
    const r = spawnSync(process.execPath, [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--host', 'romdev', '--app', game, '--gpu', gpu,
      '--frames', '900', '--from', '300', '--max-flashes', '2', '--env', JSON.stringify(env), '--json', json, '--label', `${game} rules card (${gpu})`],
    { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT }, timeout: 900000 });
    console.log(`${r.stdout || ''}${r.stderr || ''}`.trim());
    if (!existsSync(json)) { console.log(`FAIL ${game} rules flash ${gpu}: flash-check wrote no result (exit ${r.status})`); process.exit(r.status === 3 ? 3 : 1); }
    const res = JSON.parse(readFileSync(json, 'utf8'));
    if (r.status !== 0 || res.ok !== true) { failed++; console.log(`FAIL ${game} rules flash ${gpu}: ${(res.problems || []).join('; ') || `exit ${r.status}`}`); }
    else console.log(`ok   ${game} rules flash ${gpu}: ten seconds of the card opening and closing every half second pass at 2 flashes a second, and the strobe control failed as it must`);
  }
}
process.exit(failed ? 1 : 0);
