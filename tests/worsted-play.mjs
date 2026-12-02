// Worsted played through romdev on GL and on WebGPU: the title's pages, a person's choices on the pad and the pointer,
// taking an action back, the computer's turns, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/worsted-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/worsted]
//
// One run per GPU (seats: a person on pad 1 as Scarlet and a Normal computer as Indigo, seed 9: Scarlet first):
//   - the title, on a load of its own: "How to play" and "Credits" open their pages and back returns to the title;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad: hop the cursor (it moves to another lit choice); a build chosen and confirmed (the card choice comes up),
//     then its card confirmed (a tile stands on the board, the turn passes: one action in the first round);
//   - the computer plays its turn through the pad's actions; the person's turn comes back;
//   - the pointer: tap a lit line (the cursor goes there), tap again (the canal is laid, the card choice comes up), tap
//     a lit card twice (it pays);
//   - back while choosing the card takes the action back (pass chosen, then back: the action is open again);
//   - no place name runs into another or under a seat panel (wo.label_overlaps 0);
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
const MAIN = process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/worsted-play.mjs');
if (MAIN && !process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'worsted-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/worsted');
if (MAIN) mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
export const K = { build: 1, link: 2, sell: 3, develop: 4, loan: 5, scout: 6, pass: 7, card: 8, stop: 9, freedev: 10, market: 11 };
export const PH = { setup: 0, act: 1, card: 2, dev2: 3, net2: 4, sell2: 5, bonus: 6, sellm: 7, draw: 8, over: 9 };

async function titlePages(gpu) {
  const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}-title` });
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

export async function fields(h) {
  const s = await h.state();
  const o = {};
  for (const [k, v] of Object.entries(s)) if (k.startsWith('wo.')) o[k.slice(3)] = v;
  return o;
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env WORSTED_SEED=9' : `env WORSTED_SEATS=p,c1 WORSTED_SEED=9${sw}`);
    if (control === 'nostart') {
      const t = (await looker(h, ['shell.screen']).run([{ frames: 90 }]))['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    const L = looker(h, [...await fieldNames(h, 'wo.'), 'bk.tip_shown'], 'wo.');
    const k = (h.loaded.fbWidth || 1280) / 1280;
    let s = await L.run([{ frames: 90 }]);
    /* the person's turn again: one range that stops when it comes (looked at every 30 frames, as the old loop did) */
    const untilMine = async () => (s.turn !== 0 && s.winner < 0 ? L.run([{ frames: 6000 }], { field: 'wo.turn', equals: 0, every: 30 }) : s);
    const pt = (i, frames = 12) => L.run(tapSteps(Math.round(s.tpx[2 * i] * k), Math.round(s.tpx[2 * i + 1] * k), frames));
    const press = (b, frames = 24) => L.run(planSteps([[4, b]], frames));
    if (!control) {
      check(s.help === 1 && s.turn === 0, `${gpu}: the match opens on the how-to-play card, the person to move (help ${s.help}, turn ${s.turn})`);
      await shot('1-help');
    }
    s = await press('south', 25);
    check(s.help === 0, `${gpu}: confirm closes the card (help ${s.help})`);
    if (!control) check(s.label_overlaps === 0, `${gpu}: no place name runs into another or under a seat panel (${s.label_overlaps})`);
    const c0 = s.cursor;
    check(s.tkind[c0] > 0, `${gpu}: the cursor starts on a lit choice (target ${c0}, kind ${s.tkind[c0]})`);
    s = await press('right', 20);
    check(s.cursor !== c0 && s.tkind[s.cursor] > 0, `${gpu}: the pad hops the cursor to another lit choice (${c0} to ${s.cursor})`);
    await shot('2-cursor');
    /* a build: the pointer only moves the cursor onto it (one tap); the pad confirms, then confirms the card */
    if (s.tkind[s.cursor] !== K.build) s = await pt(s.tkind.findIndex((x) => x === K.build), 4);
    const t0 = s.tiles[0];
    s = await press('south', 24);
    check(s.phase === PH.card && s.pad_moves === 1, `${gpu}: confirm chooses the build; the card to pay with comes up (phase ${s.phase})`);
    await shot('3-card');
    s = await press('south', 30);
    check(s.tiles[0] === t0 + 1 && s.pad_moves === 2, `${gpu}: confirm pays with the card and the tile stands (tiles ${t0} to ${s.tiles[0]}, pad moves ${s.pad_moves})`);
    if (!control) {
      check(s.turn !== 0, `${gpu}: the computer is to move after our opening action (turn ${s.turn})`);
      /* the tooltip on the pointer alone, while the computer is to move (no pad cursor of ours shows one): resting on an
       * empty corner of the screen shows nothing (the control), resting on a seat panel shows its words */
      const rest = async (x, y, more = 0) => (await L.run([{ pointer: { x: Math.round(x * k), y: Math.round(y * k), left: false }, frames: 8 + more }]))['bk.tip_shown'];
      const e0 = await rest(1276, 4, 24); /* a box from our own turn fades out first */
      const e1 = await rest(1270, 6);
      check(e1 === e0, `CONTROL ${gpu}: the pointer resting on an empty corner shows no tooltip (shown frames ${e0} to ${e1}): caught`);
      const e2 = await rest(120, 70); /* the first seat's panel, top left */
      check(e2 > e1, `${gpu}: the pointer resting on a seat panel shows its tooltip at once (shown frames ${e1} to ${e2})`);
      s = await L.look();
    }
    /* the computer's turn, then ours again */
    s = await untilMine();
    check(s.turn === 0 && s.cpu_moves >= 2, `${gpu}: the computer plays its turn through the pad's actions (cpu moves ${s.cpu_moves})`);
    await shot('4-after-cpu');
    /* the pointer: a tap on a lit line moves the cursor, a second tap lays the canal; then a lit card, tapped twice */
    const line = s.tkind.findIndex((x, i) => x === K.link && i !== s.cursor);
    const l0 = s.links[0];
    s = await pt(line);
    check(s.cursor === line && s.links[0] === l0, `${gpu}: a tap on a lit line moves the cursor there (cursor ${s.cursor})`);
    s = await pt(line, 20);
    if (!control || control === 'pointer') check(s.links[0] === l0 + 1 && s.phase === PH.card, `${gpu}: a second tap lays the canal (links ${s.links[0]}, phase ${s.phase})`);
    const card = s.tkind.findIndex((x) => x === K.card);
    s = await pt(card, 6);
    s = await pt(card, 24);
    if (!control || control === 'pointer') check(s.phase === PH.act && s.pointer_picks >= 2, `${gpu}: a lit card tapped twice pays (phase ${s.phase}, pointer picks ${s.pointer_picks})`);
    await shot('5-pointer');
    /* back takes the action back: pass, then back while choosing the card */
    if (s.turn === 0 && s.phase === PH.act) {
      const pass = s.tkind.findIndex((x) => x === K.pass);
      s = await pt(pass, 4);
      const a = await press('south', 20);
      const b2 = await press('east', 20);
      s = b2;
      check(a.phase === PH.card && b2.phase === PH.act && b2.undos === 1 && b2.decisions === a.decisions, `${gpu}: back while choosing the card takes the pass back (phase ${a.phase} to ${b2.phase}, undos ${b2.undos})`);
    }
    /* the replay */
    const frame = L.frameCount;
    const r = await h.command('replay', 8);
    check(r && r.state === s.hash >>> 0, `${gpu}${control ? ` (${control})` : ''}: replay starts from the recording (${r && r.bytes} bytes)`);
    /* one range that stops when the replay is done (looked at every 30 frames, 60 at most, as before) */
    let rs = await L.look();
    if (!rs.replay_done) rs = await L.run([{ frames: 1800 }], { field: 'wo.replay_done', atLeast: 1, every: 30 });
    if (!control) check(rs.replay_done && rs.replay_match === 1 && rs.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (${rs.replay_match}, ${rs.replay_hash_match})`);
    else check(rs.replay_done && rs.replay_match === 0, `CONTROL ${gpu}: with ${control === 'set' ? "the computer's presses" : 'the pointer'} left out of the recording the replay differs (match ${rs.replay_match}): caught`);
    return { hash: s.hash >>> 0, frame };
  } finally {
    await h.close();
  }
}

if (MAIN) {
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
  console.log(failed ? `${failed} failed` : 'worsted play: all passed');
  process.exit(failed ? 1 : 0);
}
