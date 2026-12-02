// Saltmark played through romdev on GL and on WebGPU: the title's pages, a person's choices on the pad and the pointer,
// the computer's turns, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/saltmark-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/saltmark]
//
// One run per GPU (seats: a person on pad 1 as Crimson and a Normal computer as Cobalt, seed 3):
//   - the title, on a load of its own: "How to play" and "Credits" open their pages and back returns to the title;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad: hop the cursor (it moves to another lit post), confirm (a trader lands: sm.board up by one);
//   - the pointer: tap a lit post (the cursor goes there), tap it again (a trader lands there);
//   - the computer plays its turn through the pad's actions; the person's next turn comes back;
//   - the town names: none runs into another (sm.label_overlaps 0);
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the computer's presses left out of the recording) and with CW_TEST_POINTER_UNRECORDED=1
// (the pointer left out), and with no seats switch the title stays put.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames } from './lib/bot.mjs';
import { looker, planSteps, tapSteps } from './lib/seqlook.mjs';
/* every input below is one input sequence with its look (tests/lib/seqlook.mjs): a press and the state after it, one call */

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'saltmark-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/saltmark');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PLACE = 3;

async function titlePages(gpu) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `${gpu}-title` });
  const L = looker(h, ['shell.screen', 'shell.page']);
  const sh = (f) => ({ screen: f['shell.screen'], page: f['shell.page'] });
  try {
    let t = sh(await L.run([{ frames: 40 }]));
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = sh(await L.run(planSteps([[5, 'down'], [20, 'south']], 50)));
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    t = sh(await L.run(planSteps([[5, 'east'], [25, 'down'], [40, 'south']], 70)));
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    t = sh(await L.run(planSteps([[5, 'east']], 30)));
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  let L, s;
  /* the person's turn again: one range that stops when it comes (looked at every 30 frames, as the old loop did) */
  const untilMine = async () => (s.turn !== 0 && s.winner < 0 ? L.run([{ frames: 6000 }], { field: 'sm.turn', equals: 0, every: 30 }) : s);
  const pt = (i, frames = 12) => L.run(tapSteps(Math.round(s.tpx[2 * i] * k), Math.round(s.tpx[2 * i + 1] * k), frames));
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env SALTMARK_SEED=3' : `env SALTMARK_SEATS=p,c1 SALTMARK_SEED=3${sw}`);
    if (control === 'nostart') {
      const t = (await looker(h, ['shell.screen']).run([{ frames: 90 }]))['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    L = looker(h, await fieldNames(h, 'sm.'), 'sm.');
    s = await L.run([{ frames: 90 }]);
    if (!control) {
      check(s.help === 1 && s.turn === 0, `${gpu}: the match opens on the how-to-play card, the person to move (help ${s.help}, turn ${s.turn})`);
      await shot('1-help');
    }
    s = await L.run(planSteps([[5, 'south']], 25));
    check(s.help === 0, `${gpu}: confirm closes the card (help ${s.help})`);
    if (!control) check(s.label_overlaps === 0, `${gpu}: no town name runs into another (${s.label_overlaps})`);
    const c0 = s.cursor, b0 = s.board[0];
    check(s.tkind[c0] > 0, `${gpu}: the cursor starts on a lit choice (target ${c0}, kind ${s.tkind[c0]})`);
    s = await L.run(planSteps([[5, 'right']], 20));
    check(s.cursor !== c0 && s.tkind[s.cursor] > 0, `${gpu}: the pad hops the cursor to another lit choice (${c0} to ${s.cursor})`);
    await shot('2-cursor');
    /* place by the pad: walk to a lit post if the cursor is not on one */
    if (s.tkind[s.cursor] !== PLACE) {
      const t = s.tkind.findIndex((x) => x === PLACE);
      s = await pt(t, 4); /* (the pointer only moves the cursor; the pad confirms) */
    }
    s = await L.run(planSteps([[5, 'south']], 30));
    check(s.board[0] === b0 + 1 && s.pad_moves === 1, `${gpu}: confirm places a trader by the pad (on the board ${b0} to ${s.board[0]}, pad moves ${s.pad_moves})`);
    await shot('3-pad-place');
    /* the pointer: a tap on another lit post moves the cursor, a second tap places */
    const tp = s.tkind.findIndex((x, i) => x === PLACE && i !== s.cursor);
    s = await pt(tp);
    check(s.cursor === tp && s.board[0] === b0 + 1, `${gpu}: a tap on a lit post moves the cursor there (cursor ${s.cursor})`);
    s = await pt(tp, 30);
    if (!control || control === 'pointer') check(s.board[0] === b0 + 2 && s.pointer_picks === 1, `${gpu}: a second tap places there (on the board ${s.board[0]}, pointer picks ${s.pointer_picks})`);
    await shot('4-pointer-place');
    /* the computer's turn, then ours again */
    s = await untilMine();
    check(s.turn === 0 && s.cpu_moves >= 2, `${gpu}: the computer plays its turn through the pad's actions (cpu moves ${s.cpu_moves})`);
    await shot('5-after-cpu');
    /* the replay */
    const want = s.hash, frame = L.frameCount;
    const r = await h.command('replay', 8);
    check(r && r.state === s.hash >>> 0, `${gpu}${control ? ` (${control})` : ''}: replay starts from the recording (${r && r.bytes} bytes)`);
    /* one range that stops when the replay is done (looked at every 30 frames, 40 at most, as before) */
    let rs = await L.look();
    if (!rs.replay_done) rs = await L.run([{ frames: 1200 }], { field: 'sm.replay_done', atLeast: 1, every: 30 });
    if (!control) check(rs.replay_done && rs.replay_match === 1 && rs.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (${rs.replay_match}, ${rs.replay_hash_match})`);
    else check(rs.replay_done && rs.replay_match === 0, `CONTROL ${gpu}: with ${control === 'set' ? "the computer's presses" : 'the pointer'} left out of the recording the replay differs (match ${rs.replay_match}): caught`);
    return { hash: want >>> 0, frame };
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
console.log(failed ? `${failed} failed` : 'saltmark play: all passed');
process.exit(failed ? 1 : 0);
