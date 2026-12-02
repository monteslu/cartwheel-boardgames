// Lantern Harbor played through romdev on GL and on WebGPU: a person's turn on the pad, the computer's turn, a job
// taken with the pointer, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/lanternharbor-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/lanternharbor]
//
// One run per GPU (seats: a person on pad 1 and a Normal computer, seed 5, short waits):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6)
//     and back returns to the title; then the test switch starts the match from the shell's menu tick;
//   - the pad: hop right twice to the mason, take it (south), then choose whatever the cursor offers until the job is done;
//   - the computer plays its turn through the pad's actions;
//   - the pointer: tap a job (the cursor goes there), tap it again (taken): two recorded pointer picks and a move;
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (set actions, the computer's presses, left out of the recording) must not match; with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer channel left out) neither; and with no seats switch the title stays.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';
import { PAD_SRC, runBot } from './lib/bot.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lanternharbor-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/lanternharbor');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH_PICK = 0;
/* the stretches that decide by what they see, as bots inside romdev (tests/lib/bot.mjs: input({op:'policy'}), one request
 * each): A.bot 'pick' runs to seat 1's next job pick (confirming what the cursor offers mid-job, a look every 30 frames
 * as before); 'job' chooses what the cursor offers until the job is over (one picture of the cursor on a choice) */
const BOT = `${PAD_SRC}
function* main(A, f, R) {
  let F = f;
  const st = () => { const o = {}; for (const k in F) if (k.startsWith('game.') || k.startsWith('cw.three')) o[k.slice(k.indexOf('.') + 1)] = F[k]; return o; };
  const myPick = (s) => s.players === 2 && s.ntargets > 0 && s.turn === 0 && !s.busy && !s.over && s.phase === ${PH_PICK} && s.mode === 0;
  let s = st();
  if (A.bot === 'pick') {
    for (let n = 0; !myPick(s) && n < A.limit; n += 30) {
      if (s.turn === 0 && !s.busy && s.ntargets > 0 && s.phase !== ${PH_PICK}) F = yield { steps: [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 8 }] };
      else F = yield { steps: [{ frames: 30 }] };
      s = st();
    }
    return;
  }
  for (let i = 0; i < 40 && !(s.turn !== 0 || (s.phase === ${PH_PICK} && !s.busy)); i++) {
    if (s.turn === 0 && !s.busy && s.ntargets > 0) {
      if (!R.shotChoosing) { if (A.shots) yield { shot: A.gpu + '-3-choosing' }; R.shotChoosing = true; } /* the cursor on a choice, its focus panel up */
      F = yield { steps: [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 10 }] };
    } else F = yield { steps: [{ frames: 10 }] };
    s = st();
  }
}`;
// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('lanternharbor', { gpu, seed: 1, tag: `${gpu}-title` });
  const d = await looker(h, ['shell.'], { strip: 'shell.' });
  const sh = () => d.s;
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    let t = await d.step(40);
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    await d.plan([[5, 'down'], [20, 'south']], 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    await d.plan([[5, 'east'], [25, 'down'], [40, 'south']], 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    await d.plan([[5, 'east']], 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('lanternharbor', { gpu, seed: 1, tag: `${gpu}${control ? '-control' : ''}` });
  let d;
  const st = () => d.s;
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const myPick = (s) => s.players === 2 && s.ntargets > 0 && s.turn === 0 && !s.busy && !s.over && s.phase === PH_PICK && s.mode === 0;
  const untilMinePick = async (limit = 6000) => {
    await runBot(h, { src: BOT, args: { bot: 'pick', limit }, fields: d.names, maxFrames: limit + 30 });
    return d.look();
  };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env LANTERNHARBOR_SEED=5' : `env LANTERNHARBOR_SEATS=p,c1 LANTERNHARBOR_SEED=5 LANTERNHARBOR_FAST=1${sw}`);
    d = await looker(h, ['game.', 'cw.three', 'shell.', 'bk.'], { strip: ['game.', 'cw.three'] });
    if (control === 'nostart') {
      await d.step(60);
      const t = d.F['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await untilMinePick();
    check(myPick(s), `${gpu}: the match starts with seat 1 to take a job (turn ${s.turn}, phase ${s.phase}, ${s.ntargets} jobs)`);
    await shot('1-start');
    /* the pad: hop right, take that job */
    s = await d.plan([[5, 'right'], [15, 'right'], [30, 'south']], 48); /* the third job: the mason */
    check(s.moves_by[0] === 1, `${gpu}: took a job with the pad (seat 1 decisions ${s.moves_by[0]}, phase ${s.phase})`);
    await shot('2-job');
    /* the rest of that job: choose what the cursor offers until the job is over */
    await runBot(h, { src: BOT, args: { bot: 'job', gpu, shots: !control }, fields: d.names, maxFrames: 40 * 16, shotDir: control ? null : OUT });
    s = await d.look();
    check(s.moves_by[0] >= 1, `${gpu}: played on through the job (seat 1 decisions ${s.moves_by[0]})`);
    /* the computer's turns, then seat 1 to take a job again */
    s = await untilMinePick();
    check(s.cpu_moves >= 1 && myPick(s), `${gpu}: the computer played through the pad's actions (computer moves ${s.cpu_moves})`);
    await shot('4-after-cpu');
    /* the pointer: a job twice */
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const pt = (x, y, frames = 16) => d.tap(Math.round(x * k), Math.round(y * k), frames);
    const before = s.moves_by[0], picks = s.pointer_picks;
    const g = s.ntargets > 1 ? 1 : 0;
    const gx = s.target_px[2 * g], gy = s.target_px[2 * g + 1];

    /* a hover first: the pointer resting on it shows its tooltip (bk_tip.h); on an empty corner, none (the control) */
    const hover = async (x, y) => {
      await d.hover(Math.round(x * k), Math.round(y * k), 6);
      return { focus: d.F['bk.tip_focus'], ptr: d.F['bk.tip_pointer'] };
    };
    let hv = await hover(1278, 718);
    check(hv.focus === -1 && hv.ptr === 0, `${gpu} CONTROL: the pointer on an empty corner shows no tooltip (focus ${hv.focus}): caught`);
    hv = await hover(gx, gy);
    check(hv.focus >= 0 && hv.ptr === 1, `${gpu}: the pointer resting on a job shows its tooltip (focus ${hv.focus}, pointer ${hv.ptr})`);
    s = await pt(gx, gy);
    check(s.moves_by[0] === before && s.pointer_picks === picks + 1, `${gpu}: a first tap on a job points at it (seat 1 decisions ${s.moves_by[0]}, picks ${s.pointer_picks})`);
    await shot('5-pointer');
    s = await pt(gx, gy, 40);
    check(s.moves_by[0] === before + 1 && s.pointer_picks === picks + 2, `${gpu}: a second tap takes it (seat 1 decisions ${s.moves_by[0]}, pointer picks ${s.pointer_picks})`);
    await shot('6-pointer-taken');
    check((s['three.missing_states'] || s['three.missing'] || 0) === 0, `${gpu}: every draw state has its program (${s['three.missing']} missing${s['three.missing_states'] ? `: ${s['three.missing_states']}` : ''})`);
    const hash = s.state_hash, frame = d.F['cw.frame'];
    await h.command('replay');
    /* a look now and every 300 frames, 12 at most (one request) */
    s = await d.until('(s) => !!s.replay_done', { every: 300, limit: 3600 });
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `${gpu} CONTROL: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
    else check(s.replay_done === 1 && s.replay_match === 1 && s.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${s.replay_done}, state ${s.replay_match}, input ${s.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['set', 'pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'lanternharbor play: all passed');
process.exit(failed ? 1 : 0);
