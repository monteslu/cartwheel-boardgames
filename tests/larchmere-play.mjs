// Larchmere played through romdev on GL and on WebGPU: a person's turn on the pad, the computer's turn, a move made
// with the pointer, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/larchmere-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/larchmere]
//
// One run per GPU (seats: a person on pad 1 and a Normal computer, seed 5, short waits):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6)
//     and back returns to the title; then the test switch starts the match from the shell's menu tick;
//   - the pad: choose the first die (south), then what the cursor offers until a move lands, then the rest of the turn;
//   - the computer plays its turn through the pad's actions;
//   - the pointer: tap a die (the cursor goes there), tap it again (chosen), then the same for what it does;
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (set actions, the computer's presses, left out of the recording) must not match; with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer channel left out) neither; and with no seats switch the title stays.
// Every action is one romdev request (tests/lib/play.mjs: an input sequence with its fields read in the same call; a
// wait, and the confirms through a turn, are one policy call; the replay one sequence with stopWhen).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'larchmere-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/larchmere');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

async function titlePages(gpu) {
  const h = await openCart('larchmere', { gpu, seed: 1, tag: `${gpu}-title` });
  const TT = await player(h, { prefixes: ['shell.'] });
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    let t = await TT.idle(40);
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    await shot('0-title');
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
  const h = await openCart('larchmere', { gpu, seed: 1, tag: `${gpu}${control ? '-control' : ''}` });
  const P = await player(h, { prefixes: ['game.', 'cw.three'], alias: { screen: 'shell.screen', tip_shown: 'bk.tip_shown', tip_focus: 'bk.tip_focus', tip_pointer: 'bk.tip_pointer' } });
  const TT = P;
  const st = () => P.st();
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const myDie = (s) => s.players === 2 && s.ntargets > 0 && s.turn === 0 && !s.busy && !s.over && s.mode === 0 && s.phase === 3 && s.target_code.slice(0, s.ntargets).some((c) => c >= 90000 && c < 91000);
  /* until seat 1 may choose a die, confirming what the cursor offers on its turn: one policy call (WAIT_SRC) */
  const untilMine = async (limit = 9000) => {
    const s = await st();
    return myDie(s) ? s : (await P.bot(WAIT_SRC, { limit }, limit + 400)).s;
  };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env LARCHMERE_SEED=5' : `env LARCHMERE_SEATS=p,c1 LARCHMERE_SEED=5 LARCHMERE_FAST=1${sw}`);
    await P.look();
    if (control === 'nostart') {
      const t = (await P.idle(60)).screen;
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await untilMine();
    check(myDie(s), `${gpu}: the match starts with seat 1 to choose a die (turn ${s.turn}, ${s.ntargets} choices)`);
    await shot('1-start');
    /* the pad: the first die, then what the cursor offers, until the move lands */
    await TT.taps([[5, 'south']], 20);
    s = await st();
    check(s.mode === 1 && s.die >= 0, `${gpu}: the pad chose a die (mode ${s.mode}, die ${s.die})`);
    await shot('2-die');
    const before = s.moves_by[0];
    for (let i = 0; i < 6 && s.moves_by[0] === before; i++) {
      if (s.mode === 2 && i === 1) await shot('3-space');
      await TT.taps([[3, 'south']], 18);
      s = await st();
    }
    check(s.moves_by[0] === before + 1, `${gpu}: a move made with the pad (seat 1 decisions ${s.moves_by[0]})`);
    /* the rest of the turn: choose what the cursor offers until the computer has the dice */
    if (s.turn === 0 && !s.over) s = (await P.bot(REST_SRC, {}, 40 * 16)).s; /* one policy call */
    /* the computer's turn, then seat 1 again */
    s = await untilMine();
    check(s.cpu_moves >= 1 && myDie(s), `${gpu}: the computer played through the pad's actions (computer moves ${s.cpu_moves})`);
    await shot('4-after-cpu');
    /* the pointer: a die twice, then the first thing it does twice (and the space, for a build) */
    const pt = (x, y, frames = 16) => P.click(x, y, frames);
    const moves0 = s.moves_by[0], picks = s.pointer_picks;
    /* a die the cursor is not on (a tap on the one it is on would choose it at once) */
    const di = s.target_code.slice(0, s.ntargets).findIndex((c, i) => c >= 90000 && c < 91000 && i !== s.cursor);
    const dx = s.target_px[2 * di], dy = s.target_px[2 * di + 1];

    /* a hover first: the pointer resting on it shows its tooltip (bk_tip.h); on an empty corner, none (the control) */
    const hover = async (x, y) => { const r = await P.hover(x, y, 6); return { focus: r.tip_focus, ptr: r.tip_pointer }; };
    let hv = await hover(1278, 718);
    check(hv.focus === -1 && hv.ptr === 0, `${gpu} CONTROL: the pointer on an empty corner shows no tooltip (focus ${hv.focus}): caught`);
    hv = await hover(dx, dy);
    check(hv.focus >= 0 && hv.ptr === 1, `${gpu}: the pointer resting on a die shows its tooltip (focus ${hv.focus}, pointer ${hv.ptr})`);
    await pt(dx, dy);
    s = await st();
    check(s.mode === 0 && s.pointer_picks === picks + 1 && s.cursor === di, `${gpu}: a first tap on a die points at it (mode ${s.mode}, picks ${s.pointer_picks}, cursor ${s.cursor})`);
    await shot('5-pointer-die');
    await pt(dx, dy, 20);
    s = await st();
    check(s.mode === 1 && s.pointer_picks === picks + 2, `${gpu}: a second tap chooses it (mode ${s.mode}, picks ${s.pointer_picks})`);
    for (let i = 0; i < 3 && s.moves_by[0] === moves0; i++) {
      const x = s.target_px[0], y = s.target_px[1];
      await pt(x, y);
      await pt(x, y, 40);
      s = await st();
    }
    check(s.moves_by[0] === moves0 + 1, `${gpu}: a move made with the pointer (seat 1 decisions ${s.moves_by[0]}, pointer picks ${s.pointer_picks})`);
    await shot('6-pointer-move');
    check(s['three.missing'] === 0 && !s['three.missing_states'], `${gpu}: every draw state has its program (missing ${s['three.missing']}${s['three.missing_states'] ? `: ${s['three.missing_states']}` : ''})`); /* (the states list reads as text in a sequence's fields: empty when none) */
    const hash = s.state_hash, frame = s.frame;
    await h.command('replay');
    s = await P.look();
    if (!s.replay_done) s = await P.until('game.replay_done', 1, 16 * 300);
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `${gpu} CONTROL: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
    else check(s.replay_done === 1 && s.replay_match === 1 && s.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${s.replay_done}, state ${s.replay_match}, input ${s.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

/* the waits (tests/lib/play.mjs P.bot): seat 1's die (confirming what the cursor offers on its turn, 3 frames in and
 * 14 in all, else a look every 30 frames), and the rest of a turn (confirms 16 frames each, else a look every 10) */
const WAIT_SRC = `
const myDie = (s) => s.players === 2 && s.ntargets > 0 && s.turn === 0 && !s.busy && !s.over && s.mode === 0 && s.phase === 3 && s.target_code.slice(0, s.ntargets).some((c) => c >= 90000 && c < 91000);
function* main(A0, f, R) {
  let s = MAP(f);
  for (let n = 0; !myDie(s) && n < A.limit; n += 30) {
    if (s.turn === 0 && !s.busy && s.ntargets > 0 && !s.over) s = MAP(yield { steps: [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 8 }] });
    else s = MAP(yield { steps: [{ frames: 30 }] });
  }
}`;
const REST_SRC = `
function* main(A0, f, R) {
  let s = MAP(f);
  for (let i = 0; i < 40 && s.turn === 0 && !s.over; i++) {
    if (!s.busy && s.ntargets > 0) s = MAP(yield { steps: [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 10 }] });
    else s = MAP(yield { steps: [{ frames: 10 }] });
  }
}`;

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['set', 'pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'larchmere play: all passed');
process.exit(failed ? 1 : 0);
