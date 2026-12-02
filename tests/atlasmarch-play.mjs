// Atlas March played through romdev on GL and on WebGPU: the title's pages, a person's choices on the pad and the pointer,
// the computer's turns, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/atlasmarch-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/atlasmarch]
//
// One run per GPU (seats: a person on pad 1 as Crimson and a Normal computer as Cobalt, seed 3: two players and the
// neutral army, the starting troops being set down):
//   - the title, on a load of its own: "How to play" and "Credits" open their pages and back returns to the title;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad: hop the cursor (it moves to another lit region), confirm (a starting troop lands: one troop more);
//   - the pointer: tap a lit region (the cursor goes there), tap it again (a troop lands there);
//   - the computer plays its turn through the pad's actions; the person's next turn comes back;
//   - the region names: none runs into another (am.label_overlaps 0);
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the computer's presses left out of the recording) and with CW_TEST_POINTER_UNRECORDED=1
// (the pointer left out), and with no seats switch the title stays put.
// Driven in ranges: each fixed stretch of input is one input sequence with its look in the same call; a wait for the
// person's turn or for the replay is one step that stops on the field.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames } from './lib/bot.mjs';
import { seq, stepTo, tapPlan, strip } from './lib/ranges.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'atlasmarch-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/atlasmarch');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const tapSteps = (x, y, frames) => [{ pointer: { x, y, left: true }, frames: 2 }, { pointer: { x, y, left: false }, frames }];
const SETUP = 2;
const sum = (a) => a.reduce((p, q) => p + q, 0);

async function titlePages(gpu) {
  const h = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}-title` });
  const fields = ['shell.screen', 'shell.page'];
  const sh = (r) => ({ screen: r.fields['shell.screen'], page: r.fields['shell.page'] });
  try {
    let t = sh(await seq(h, [{ frames: 40 }], { fields }));
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = sh(await seq(h, tapPlan([[5, 'down'], [20, 'south']], 50), { fields }));
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    t = sh(await seq(h, tapPlan([[5, 'east'], [25, 'down'], [40, 'south']], 70), { fields }));
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    t = sh(await seq(h, tapPlan([[5, 'east']], 30), { fields }));
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  let fields = null, frame = 0;
  /* every look comes back with the input that led to it: one sequence (or one step) a look */
  const look = (r) => { frame = r.frameCount; return strip(r.fields, 'am.'); };
  const run = async (steps) => look(await seq(h, steps, { fields }));
  const untilMine = async (s, limit = 6000) => (s.turn === 0 || s.winner >= 0 ? s : look(await stepTo(h, limit, { fields, stopWhen: { field: 'am.turn', equals: 0 } })));
  /* the pointer: press on target i for 2 frames, release, then `frames` more */
  const pt = (s, i, frames = 12) => run(tapSteps(Math.round(s.tpx[2 * i] * k), Math.round(s.tpx[2 * i + 1] * k), frames));
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env ATLASMARCH_SEED=3' : `env ATLASMARCH_SEATS=p,c1 ATLASMARCH_SEED=3${sw}`);
    if (control === 'nostart') {
      const t = (await seq(h, [{ frames: 90 }], { fields: ['shell.screen'] })).fields['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    fields = await fieldNames(h, 'am.');
    let s = await run([{ frames: 90 }]);
    if (!control) {
      check(s.help === 1 && s.turn === 0, `${gpu}: the match opens on the how-to-play card, the person to move (help ${s.help}, turn ${s.turn})`);
      await shot('1-help');
    }
    s = await run(tapPlan([[5, 'south']], 25));
    check(s.help === 0, `${gpu}: confirm closes the card (help ${s.help})`);
    s = await untilMine(s);
    if (!control) check(s.label_overlaps === 0, `${gpu}: no region name runs into another (${s.label_overlaps}; first pair ${s.overlap_pair})`);
    const c0 = s.cursor, b0 = sum(s.tr);
    check(s.tkind[c0] > 0, `${gpu}: the cursor starts on a lit choice (target ${c0}, kind ${s.tkind[c0]})`);
    s = await run(tapPlan([[5, 'right']], 20));
    check(s.cursor !== c0 && s.tkind[s.cursor] > 0, `${gpu}: the pad hops the cursor to another lit choice (${c0} to ${s.cursor})`);
    await shot('2-cursor');
    /* set a troop by the pad: walk to a lit region if the cursor is not on one */
    if (s.tkind[s.cursor] !== SETUP) {
      const t = s.tkind.findIndex((x) => x === SETUP);
      s = await pt(s, t, 4); /* (the pointer only moves the cursor; the pad confirms) */
    }
    s = await run(tapPlan([[5, 'south']], 30));
    check(sum(s.tr) === b0 + 1 && s.pad_moves === 1, `${gpu}: confirm sets a starting troop down by the pad (troops ${b0} to ${sum(s.tr)}, pad moves ${s.pad_moves})`);
    await shot('3-pad-place');
    /* the pointer: a tap on another lit region moves the cursor, a second tap sets a troop there */
    const tp = s.tkind.findIndex((x, i) => x === SETUP && i !== s.cursor);
    s = await pt(s, tp);
    check(s.cursor === tp && sum(s.tr) === b0 + 1, `${gpu}: a tap on a lit region moves the cursor there (cursor ${s.cursor})`);
    s = await pt(s, tp, 30);
    if (!control || control === 'pointer') check(sum(s.tr) === b0 + 2 && s.pointer_picks === 1, `${gpu}: a second tap sets a troop there (troops ${sum(s.tr)}, pointer picks ${s.pointer_picks})`);
    await shot('4-pointer-place');
    /* the neutral troop (two players), then the computer's turn, then ours again */
    s = await run(tapPlan([[5, 'south']], 30));
    s = await untilMine(s);
    check(s.turn === 0 && s.cpu_moves >= 2, `${gpu}: the computer plays its turn through the pad's actions (cpu moves ${s.cpu_moves})`);
    await shot('5-after-cpu');
    /* the replay: one step that stops when it is done */
    const want = s.hash, at = frame;
    const r = await h.command('replay', 8);
    check(r && r.state === s.hash >>> 0, `${gpu}${control ? ` (${control})` : ''}: replay starts from the recording (${r && r.bytes} bytes)`);
    const rs = look(await stepTo(h, 1200, { fields, stopWhen: { field: 'am.replay_done', equals: 1 } }));
    if (!control) check(rs.replay_done && rs.replay_match === 1 && rs.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (${rs.replay_match}, ${rs.replay_hash_match})`);
    else check(rs.replay_done && rs.replay_match === 0, `CONTROL ${gpu}: with ${control === 'set' ? "the computer's presses" : 'the pointer'} left out of the recording the replay differs (match ${rs.replay_match}): caught`);
    return { hash: want >>> 0, frame: at };
  } finally {
    await h.close();
  }
}

const gpus = gpusArg(process.argv);
const ends = {};
for (const gpu of gpus) {
  await titlePages(gpu);
  ends[gpu] = await play(gpu);
}
if (gpus.length === 2) check(ends.gl && ends.webgpu && ends.gl.hash === ends.webgpu.hash && ends.gl.frame === ends.webgpu.frame,
  `GL and WebGPU reach the same state hash at the same frame (${ends.gl && ends.gl.hash} at ${ends.gl && ends.gl.frame}, ${ends.webgpu && ends.webgpu.hash} at ${ends.webgpu && ends.webgpu.frame})`);
await play(gpus[0], { control: 'set' });
await play(gpus[0], { control: 'pointer' });
await play(gpus[0], { control: 'nostart' });
console.log(failed ? `${failed} failed` : 'atlasmarch play: all passed');
process.exit(failed ? 1 : 0);
