// Vinewright played through romdev on GL and on WebGPU: a person's year on the pad, the computer's turns, a dawn
// row taken with the pointer, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/vinewright-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/vinewright]
//
// One run per GPU (seats: a person on pad 1 and a Normal computer, seed 5, short waits):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6)
//     and back returns to the title; then the test switch starts the match from the shell's menu tick;
//   - the pad: hop right twice along the dawn track, take that row (south), then choose whatever the cursor offers through the year;
//   - the computer plays its turn through the pad's actions;
//   - the pointer: tap a dawn row (the cursor goes there), tap it again (taken): two recorded pointer picks and a move;
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (set actions, the computer's presses, left out of the recording) must not match; with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer channel left out) neither; and with no seats switch the title stays.
// Every action is one romdev request (tests/lib/play.mjs: an input sequence with its fields read in the same call; a
// wait, and the confirms through the year, are one policy call; the replay one sequence with stopWhen).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'vinewright-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/vinewright');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH_WAKE = 1;

// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('vinewright', { gpu, seed: 1, tag: `${gpu}-title` });
  const TT = await player(h, { prefixes: ['shell.'] });
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    let t = await TT.idle(40);
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = await TT.taps([[5, 'down'], [20, 'south']], 50);
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    t = await TT.taps([[5, 'east'], [25, 'down'], [40, 'south']], 70);
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    t = await TT.taps([[5, 'east']], 30);
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('vinewright', { gpu, seed: 1, tag: `${gpu}${control ? '-control' : ''}` });
  const P = await player(h, { prefixes: ['game.', 'cw.three'], alias: { screen: 'shell.screen' } });
  const TT = P;
  const st = () => P.st();
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const myPick = (s) => s.players === 2 && s.ntargets > 0 && s.turn === 0 && !s.busy && !s.over && s.phase === PH_WAKE && s.mode === 0;
  /* until seat 1 picks a dawn row, confirming what the cursor offers on its other turns: one policy call (WAIT_SRC) */
  const untilMinePick = async (limit = 30000) => {
    const s = await st();
    return myPick(s) ? s : (await P.bot(WAIT_SRC, { limit, PH_WAKE }, limit + 400)).s;
  };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env VINEWRIGHT_SEED=5' : `env VINEWRIGHT_SEATS=p,c1 VINEWRIGHT_SEED=5 VINEWRIGHT_FAST=1${sw}`);
    await P.look();
    if (control === 'nostart') {
      const t = (await P.idle(60)).screen;
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await untilMinePick();
    check(myPick(s), `${gpu}: the match starts with seat 1 to pick a dawn row (turn ${s.turn}, phase ${s.phase}, ${s.ntargets} rows)`);
    await shot('1-start');
    /* the pad: hop right twice, take that row */
    await TT.taps([[5, 'right'], [15, 'right'], [30, 'south']], 48); /* the third row: a wine order */
    s = await st();
    check(s.moves_by[0] === 1, `${gpu}: took a dawn row with the pad (seat 1 decisions ${s.moves_by[0]}, phase ${s.phase})`);
    await shot('2-dawn');
    /* the rest of the year: choose what the cursor offers until spring comes round */
    s = (await P.bot(YEAR_SRC, { PH_WAKE, shot: control ? null : `${gpu}-3-choosing` }, 400 * 16, { shotDir: control ? null : OUT })).s; /* one policy call */
    check(s.moves_by[0] >= 1, `${gpu}: played on through the year (seat 1 decisions ${s.moves_by[0]})`);
    /* the computer's turns, then seat 1 to pick a dawn row again */
    s = await untilMinePick();
    check(s.cpu_moves >= 1 && myPick(s), `${gpu}: the computer played through the pad's actions (computer moves ${s.cpu_moves})`);
    await shot('4-after-cpu');
    /* the pointer: a dawn row twice */
    const pt = (x, y, frames = 16) => P.click(x, y, frames);
    const before = s.moves_by[0], picks = s.pointer_picks;
    const g = s.ntargets > 1 ? 1 : 0;
    const gx = s.target_px[2 * g], gy = s.target_px[2 * g + 1];
    await pt(gx, gy);
    s = await st();
    check(s.moves_by[0] === before && s.pointer_picks === picks + 1, `${gpu}: a first tap on a row points at it (seat 1 decisions ${s.moves_by[0]}, picks ${s.pointer_picks})`);
    await shot('5-pointer');
    await pt(gx, gy, 40);
    s = await st();
    check(s.moves_by[0] === before + 1 && s.pointer_picks === picks + 2, `${gpu}: a second tap takes it (seat 1 decisions ${s.moves_by[0]}, pointer picks ${s.pointer_picks})`);
    await shot('6-pointer-taken');
    check(s['three.missing'] === 0 && !s['three.missing_states'], `${gpu}: every draw state has its program (missing ${s['three.missing']}${s['three.missing_states'] ? `: ${s['three.missing_states']}` : ''})`); /* (the states list reads as text in a sequence's fields: empty when none) */
    const hash = s.state_hash, frame = s.frame;
    await h.command('replay');
    s = await P.look();
    if (!s.replay_done) s = await P.until('game.replay_done', 1, 12 * 300);
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `${gpu} CONTROL: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
    else check(s.replay_done === 1 && s.replay_match === 1 && s.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${s.replay_done}, state ${s.replay_match}, input ${s.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

/* the waits (tests/lib/play.mjs P.bot): seat 1's dawn pick (confirming what the cursor offers on its other turns, 3
 * frames in and 14 in all, else a look every 30 frames), and the rest of the year (confirms 16 frames each, else a
 * look every 10; the first choice pictured) */
const WAIT_SRC = `
const myPick = (s) => s.players === 2 && s.ntargets > 0 && s.turn === 0 && !s.busy && !s.over && s.phase === A.PH_WAKE && s.mode === 0;
function* main(A0, f, R) {
  let s = MAP(f);
  for (let n = 0; !myPick(s) && n < A.limit; n += 30) {
    if (s.turn === 0 && !s.busy && s.ntargets > 0 && s.phase !== A.PH_WAKE) s = MAP(yield { steps: [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 8 }] });
    else s = MAP(yield { steps: [{ frames: 30 }] });
  }
}`;
const YEAR_SRC = `
function* main(A0, f, R) {
  let s = MAP(f), shotChoosing = false;
  for (let i = 0; i < 400 && !(s.over || (s.phase === A.PH_WAKE && s.year >= 2 && !s.busy)); i++) {
    if (s.turn === 0 && !s.busy && s.ntargets > 0) {
      if (!shotChoosing && A.shot) yield { shot: A.shot }; /* the cursor on a choice, its focus panel up */
      shotChoosing = true;
      s = MAP(yield { steps: [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 10 }] });
    } else s = MAP(yield { steps: [{ frames: 10 }] });
  }
}`;

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['set', 'pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'vinewright play: all passed');
process.exit(failed ? 1 : 0);
