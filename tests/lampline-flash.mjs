// Lampline's opening ticket choice against the photosensitive flash rules (WCAG 2.3.1 and the Harding thresholds),
// through the engine's flash-check on romdev, GL and WebGPU: the tutorial's main capture (a person against one Normal
// CPU on Europe, seed 11, the short beats), the person keeping their opening tickets from the pad (the tutorial's
// presses) and the CPU keeping its own, frames 1560..1980, every frame checked, held to 2 flashes a second (under the
// rules' 3). The ticket cards on offer in the wing stay up through the table's beats and swell in and fade out
// (view.c hud_plates_held). Two controls, each must fail: flash-check's own (the same frames with an 8 Hz full-screen
// strobe added), and the same run with LAMPLINE_TEST_PLATES_OLD=1, the old plates that went off for every beat and
// back on (the cards blinking about three times a second while the CPU kept its tickets).
//
//   node tests/lampline-flash.mjs [--gpu gl|webgpu|gl,webgpu] [--shots fixed,old]
//        --shots: also save frames of the window (every 3rd, 1742..1901: the person's last keeps, the CPU's keeps, the
//        first turn) and the game's state at each, of the fixed run, the old (control) run or both, under
//        out/gate/lampline-flash/shots-<gpu>-<fixed|old>/ to look at
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { call, gpusArg, openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lampline-flash', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const ENV = { LAMPLINE_SEATS: 'p', LAMPLINE_RIVALS: '1', LAMPLINE_MAP: '0', LAMPLINE_SEED: '11', LAMPLINE_FAST: '1' };
const OLD = { ...ENV, LAMPLINE_TEST_PLATES_OLD: '1' };
const INPUT = join(ROOT, 'tests', 'lampline-flash.json');
const FROM = 1560, TO = 1980;
const OUT = join(ROOT, 'out', 'gate', 'lampline-flash');
mkdirSync(OUT, { recursive: true });

function check(gpu, env, tag) {
  const json = join(OUT, `${gpu}-${tag}.json`);
  rmSync(json, { force: true });
  const r = spawnSync(process.execPath, [join(ROOT, 'deps/cartwheel-engine/tools/flash-check.mjs'), '--host', 'romdev', '--app', 'lampline', '--gpu', gpu,
    '--frames', String(TO), '--from', String(FROM), '--max-flashes', '2', '--input', INPUT, '--env', JSON.stringify(env), '--json', json,
    '--label', `lampline opening tickets, ${tag} (${gpu})`], { encoding: 'utf8', env: { ...process.env, CW_PROJECT_ROOT: ROOT }, timeout: 900000 });
  console.log(`${r.stdout || ''}${r.stderr || ''}`.trim());
  if (!existsSync(json)) { console.log(`FAIL lampline flash ${gpu} ${tag}: flash-check wrote no result (exit ${r.status})`); process.exit(r.status === 3 ? 3 : 1); }
  const res = JSON.parse(readFileSync(json, 'utf8'));
  const w = res.result && res.result.worstSecond;
  return { res, status: r.status, worst: w ? `${w.regions} flashes (red ${w.regionsRed}) in frames ${FROM + w.from}-${FROM + w.to}` : 'no flash' };
}

/* the window's frames and the state at each, in ONE request: input({op:'policy'}) plays the tutorial's presses on the host's
 * frame count (as the timeline op did) and takes a shot and a log every 3rd frame of 1742..1901 */
async function shots(gpu, env, tag) {
  const dir = join(OUT, `shots-${gpu}-${tag}`);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const tl = JSON.parse(readFileSync(INPUT, 'utf8')).filter((e) => e.buttons.length).map((e) => ({ frame: e.frame, buttons: e.buttons, until: e.frame + 3 }));
  const h = await openCart('lampline', { gpu, seed: 1, tag: `ll-flash-${tag}` });
  const log = [];
  const F = ['lampline.seat', 'lampline.phase', 'lampline.decisions', 'lampline.busy', 'lampline.tickets'];
  try {
    await h.command('env ' + Object.entries(env).map(([k, v]) => `${k}=${v}`).join(' '));
    const script = `(() => { const TL = ${JSON.stringify(tl)};
      return (f, hist, t) => {
        const fr = t.frameCount, pad = {};
        for (const e of TL) if (fr >= e.frame && fr < e.until) for (const b of e.buttons) pad[b] = true;
        if (fr > 1901) return { stop: true };
        const at = fr >= 1742 && (fr - 1742) % 3 === 0;
        return { ports: [pad], hold: 1, ...(at ? { shot: true, log: { frame: fr, seat: f['lampline.seat'], phase: f['lampline.phase'], decisions: f['lampline.decisions'], busy: f['lampline.busy'], tickets: f['lampline.tickets'] } } : {}) };
      }; })()`;
    const r = await call('input', { op: 'policy', script, fields: F, every: 1, maxFrames: 2000, shots: { dir, prefix: 'look' } }, h.session, { timeoutMs: 900000 });
    const logs = r.logs || [];
    for (const sh of r.shots || []) {
      const m = /-look(\d+)\.png$/.exec(sh.path), l = m && logs.find((x) => x.look === +m[1] - 1);
      if (l) { renameSync(sh.path, join(dir, `f${String(l.log.frame).padStart(5, '0')}.png`)); log.push(l.log); }
    }
  } finally { await h.close(); }
  writeFileSync(join(dir, 'state.json'), JSON.stringify(log, null, 1));
  console.log(`shots ${gpu} ${tag}: ${log.length} frames in ${dir}`);
}
let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const a = check(gpu, ENV, 'fixed'), b = check(gpu, OLD, 'old');
  const oldFails = b.res.ok !== true && b.res.problems && b.res.problems.length > 0;
  if (a.status !== 0 || a.res.ok !== true) { failed++; console.log(`FAIL lampline flash ${gpu}: ${(a.res.problems || []).join('; ') || `exit ${a.status}`} (worst second ${a.worst})`); }
  else console.log(`ok   lampline flash ${gpu}: the opening ticket choice passes at 2 flashes a second (worst second ${a.worst}), and the strobe control failed as it must`);
  if (!oldFails) { failed++; console.log(`FAIL lampline flash ${gpu}: the control (LAMPLINE_TEST_PLATES_OLD=1, the blinking plates) passed (worst second ${b.worst})`); }
  else console.log(`ok   lampline flash ${gpu}: control fails as it must (the old blinking plates: ${b.res.problems[0]}; worst second ${b.worst})`);
  const want = process.argv.includes('--shots') ? process.argv[process.argv.indexOf('--shots') + 1].split(',') : [];
  for (const tag of want) await shots(gpu, tag === 'old' ? OLD : ENV, tag);
}
process.exit(failed ? 1 : 0);
