// Smalti played through romdev on GL and on WebGPU: a person's turn on the pad, the computer's turn, a turn by the
// pointer, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/smalti-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/smalti]
//
// The title first, on a load of its own: "How to play" and "Credits" open their pages (the shell's screen 6) and
// back returns to the title.
// Then one run per GPU (seats: a person on pad 1 and a Normal computer, bag seed 5, the switch read in the shell's
// menu tick):
//   - the pad: hop right, take the group (south), put it back (east), take it again, place it where the ghost shows;
//   - the computer plays its turn through the pad's actions;
//   - the pointer: tap a group (the cursor goes there), tap it again (taken), tap a row (the ghost moves there), tap it
//     again (placed): four recorded pointer picks and a move;
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (set actions, the computer's presses, left out of the recording); with
// CW_TEST_POINTER_UNRECORDED=1 (the engine's pointer channel, so the taps, left out); and with no seats switch the
// title stays put (the menu tick is what starts a test match).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'smalti-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/smalti');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('smalti', { gpu, seed: 1, tag: `${gpu}-title` });
  const d = await looker(h, ['shell.'], { strip: 'shell.' });
  const sh = () => d.s;
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    /* down to How to play, open, back; down to Credits, open, back */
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
  const h = await openCart('smalti', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  let d;
  const st = () => d.s;
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  /* step in ranges until seat 0 may move (its turn, nothing animating) */
  const untilMine = (limit = 3000) => d.until('(s) => !(s.players !== 2 || s.ntargets === 0 || s.turn !== 0 || s.busy || s.over || s.mode !== 0)', { every: 30, limit });
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env SMALTI_SEED=5' : `env SMALTI_SEATS=p,c1 SMALTI_SEED=5${sw}`);
    d = await looker(h, ['game.', 'cw.three', 'shell.', 'bk.'], { strip: ['game.', 'cw.three'] });
    if (control === 'nostart') {
      await d.step(60);
      const sc = d.F['shell.screen'];
      check(sc === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${sc}): caught`);
      return null;
    }
    let s = await untilMine();
    check(s.turn === 0 && s.mode === 0 && s.ntargets > 0, `${gpu}: the match starts with seat 1 to pick (turn ${s.turn}, mode ${s.mode}, ${s.ntargets} groups)`);
    await shot('1-start');
    /* the pad: right, take, put back, take, place */
       s = await d.plan([[5, 'right'], [25, 'south'], [50, 'east'], [75, 'south']], 95);
    check(s.mode === 1 && s.moves === 0, `${gpu}: took a group, put it back, took it again (mode ${s.mode})`);
    await shot('2-holding');
    s = await d.plan([[5, 'south']], 20);
    check(s.moves === 1 && s.mode === 0, `${gpu}: placed it on the row the ghost showed (moves ${s.moves})`);
    await shot('3-placed');
    /* the computer's turn */
    s = await untilMine();
    check(s.cpu_moves >= 1 && s.turn === 0, `${gpu}: the computer played its turn through the pad's actions (computer moves ${s.cpu_moves})`);
    await shot('4-after-cpu');
    /* the pointer: a group twice, then a row twice */
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const pt = (x, y, frames = 16) => d.tap(Math.round(x * k), Math.round(y * k), frames);
    const g = s.ntargets > 1 ? 1 : 0; /* the second group: the cursor starts on the first */
    const gx = s.target_px[2 * g], gy = s.target_px[2 * g + 1];

    /* a hover first: the pointer resting on it shows its tooltip (bk_tip.h); on an empty corner, none (the control) */
    const hover = async (x, y) => {
      await d.hover(Math.round(x * k), Math.round(y * k), 6);
      return { focus: d.F['bk.tip_focus'], ptr: d.F['bk.tip_pointer'] };
    };
    let hv = await hover(1278, 718);
    check(hv.focus === -1 && hv.ptr === 0, `${gpu} CONTROL: the pointer on an empty corner shows no tooltip (focus ${hv.focus}): caught`);
    hv = await hover(gx, gy);
    check(hv.focus >= 0 && hv.ptr === 1, `${gpu}: the pointer resting on a group shows its tooltip (focus ${hv.focus}, pointer ${hv.ptr})`);
    s = await pt(gx, gy);
    check(s.mode === 0 && s.pointer_picks === 1, `${gpu}: a first tap on a group points at it (mode ${s.mode}, picks ${s.pointer_picks})`);
    s = await pt(gx, gy);
    check(s.mode === 1, `${gpu}: a second tap takes it (mode ${s.mode})`);
    /* a row other than the one the cursor is on: the first listed row target that is not where the cursor is */
    const rows = []; for (let i = 0; i < s.ntargets; i++) if (s.target_code[i] >= 1000 && s.target_code[i] !== 998) rows.push(i);
    const r = rows[rows.length - 1];
    s = await pt(s.target_px[2 * r], s.target_px[2 * r + 1]);
    await shot('5-pointer-ghost');
    check(s.mode === 1 && s.moves === 2, `${gpu}: a tap on a row shows the ghost there (still holding, moves ${s.moves})`);
    s = await pt(s.target_px[2 * r], s.target_px[2 * r + 1], 40);
    check(s.moves === 3 && s.pointer_picks === 4, `${gpu}: a second tap places them (moves ${s.moves}, pointer picks ${s.pointer_picks})`);
    await shot('6-pointer-placed');
    check((s['three.missing_states'] || s['three.missing'] || 0) === 0, `${gpu}: every draw state has its program (${s['three.missing']} missing${s['three.missing_states'] ? `: ${s['three.missing_states']}` : ''})`);
    const hash = s.state_hash, frame = d.F['cw.frame'];
    await h.command('replay');
    /* a look now and every 300 frames, 8 at most (one request) */
    s = await d.until('(s) => !!s.replay_done', { every: 300, limit: 2400 });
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
console.log(failed ? `${failed} failed` : 'smalti play: all passed');
process.exit(failed ? 1 : 0);
