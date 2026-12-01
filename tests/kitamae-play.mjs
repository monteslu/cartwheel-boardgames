// Kitamae played through romdev on GL and on WebGPU: the title's pages, a person's choices on the pad and the pointer,
// the computer's turns, and a replay of the match from its own recording, with pictures to look at.
//
//   node tests/kitamae-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/kitamae]
//
// One run per GPU (seats: a person on pad 1 as Vermilion and a Normal computer as Indigo, seed 3):
//   - the title, on a load of its own: "How to play" and "Credits" open their pages and back returns to the title;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad: hop the cursor (it moves to another card of the hand), walk to the Steward and confirm (it leaves the
//     hand), confirm the province the table suggests (the turn passes);
//   - the pointer, on the next turn: tap the Merchant (the cursor goes there), tap it again (it is played), tap a lit
//     trade plaque twice (a trade: coins change);
//   - the computer plays its turn through the pad's actions; the person's next turn comes back;
//   - the town names: none runs into another (ki.label_overlaps 0);
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the computer's presses left out of the recording) and with CW_TEST_POINTER_UNRECORDED=1
// (the pointer left out), and with no seats switch the title stays put.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'kitamae-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/kitamae');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
const PLAY = 1, SELL = 10, BUY = 9, DONE = 6, STEWARD = 1, MERCHANT = 2, PH_STEWARD = 5, PH_TRADE = 6;

async function titlePages(gpu) {
  const h = await openCart('kitamae', { gpu, seed: 1, tag: `${gpu}-title` });
  const sh = async () => { const s = await h.state(); return { screen: s['shell.screen'], page: s['shell.page'] }; };
  try {
    await h.step(40);
    let t = await sh();
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    const a0 = await h.now();
    await h.timeline([tap(a0 + 5, 'down'), tap(a0 + 20, 'south')], a0 + 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    const a1 = await h.now();
    await h.timeline([tap(a1 + 5, 'east'), tap(a1 + 25, 'down'), tap(a1 + 40, 'south')], a1 + 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    const a2 = await h.now();
    await h.timeline([tap(a2 + 5, 'east')], a2 + 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('kitamae', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('ki.')) o[k.slice(3)] = v; return o; };
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const untilMine = async (limit = 6000) => {
    let s = await st();
    for (let n = 0; s.turn !== 0 && s.winner < 0 && n < limit; n += 30) { await h.step(30); s = await st(); }
    return s;
  };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const pt = async (i, frames = 12) => {
    const px = (await st()).tpx;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env KITAMAE_SEED=3' : `env KITAMAE_SEATS=p,c1 KITAMAE_SEED=3${sw}`);
    await h.step(90);
    if (control === 'nostart') {
      const t = (await h.state())['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await st();
    if (!control) {
      check(s.help === 1 && s.turn === 0, `${gpu}: the match opens on the how-to-play card, the person to move (help ${s.help}, turn ${s.turn})`);
      await shot('1-help');
    }
    let at = await h.now();
    await h.timeline([tap(at + 5, 'south')], at + 25);
    s = await st();
    check(s.help === 0, `${gpu}: confirm closes the card (help ${s.help})`);
    if (!control) check(s.label_overlaps === 0, `${gpu}: no town name runs into another (${s.label_overlaps})`);
    const c0 = s.cursor, h0 = s.hand[0];
    check(s.tkind[c0] === PLAY, `${gpu}: the cursor starts on a card of the hand (target ${c0}, kind ${s.tkind[c0]})`);
    at = await h.now();
    await h.timeline([tap(at + 5, 'right')], at + 20);
    s = await st();
    check(s.cursor !== c0 && s.tkind[s.cursor] === PLAY, `${gpu}: the pad hops the cursor to another card (${c0} to ${s.cursor})`);
    await shot('2-cursor');
    /* the Steward by the pad (the pointer only moves the cursor here; the pad confirms) */
    const stw = s.ttype.findIndex((x, i) => x === STEWARD && s.tkind[i] === PLAY);
    if (s.cursor !== stw) await pt(stw, 4);
    at = await h.now();
    await h.timeline([tap(at + 5, 'south')], at + 30);
    s = await st();
    check(s.hand[0] === h0 - 1 && s.pad_moves === 1 && s.phase === PH_STEWARD, `${gpu}: confirm plays the Steward by the pad (hand ${h0} to ${s.hand[0]}, phase ${s.phase})`);
    await shot('3-pad-steward');
    at = await h.now();
    await h.timeline([tap(at + 5, 'south')], at + 30);
    s = await st();
    check(s.turn !== 0 && s.pad_moves === 2, `${gpu}: a second confirm takes the suggested province and the turn passes (turn ${s.turn})`);
    s = await untilMine();
    /* the pointer: the Merchant, then a trade */
    const mer = s.ttype.findIndex((x, i) => x === MERCHANT && s.tkind[i] === PLAY);
    await pt(mer);
    s = await st();
    check(s.cursor === mer && s.hand[0] === h0 - 1, `${gpu}: a tap on the Merchant moves the cursor there (cursor ${s.cursor})`);
    await pt(mer, 30);
    s = await st();
    if (!control || control === 'pointer') check(s.phase === PH_TRADE && s.pointer_picks === 1, `${gpu}: a second tap plays it (phase ${s.phase}, pointer picks ${s.pointer_picks})`);
    const m0 = s.money[0], tr = s.tkind.findIndex((x) => x === SELL || x === BUY);
    await pt(tr, 4);
    await pt(tr, 30);
    s = await st();
    if (!control || control === 'pointer') check(s.money[0] !== m0 && s.pointer_picks === 2, `${gpu}: two taps on a trade plaque trade (coins ${m0} to ${s.money[0]})`);
    await shot('4-pointer-trade');
    const done = s.tkind.findIndex((x) => x === DONE);
    if (done >= 0) { await pt(done, 4); await pt(done, 30); }
    /* the computer's turn, then ours again */
    s = await untilMine();
    check(s.turn === 0 && s.cpu_moves >= 3, `${gpu}: the computer plays its turns through the pad's actions (cpu moves ${s.cpu_moves})`);
    await shot('5-after-cpu');
    if (!control) {
      /* the pointer resting on a card of the hand (no press): its tooltip shows at once */
      const b = await h.state();
      const hc = s.tkind.findIndex((x, i) => x === PLAY && i !== s.cursor);
      await call('input', { op: 'pointer', x: Math.round(s.tpx[2 * hc] * k), y: Math.round(s.tpx[2 * hc + 1] * k) }, h.session);
      await h.step(10);
      const a = await h.state();
      check(a['bk.tip_shown'] > b['bk.tip_shown'] && a['bk.tip_pointer'] === 1 && a['bk.tip_focus'] >= 0,
        `${gpu}: the pointer resting on a card shows its tooltip (shown ${b['bk.tip_shown']} to ${a['bk.tip_shown']}, pointer ${a['bk.tip_pointer']}, focus ${a['bk.tip_focus']})`);
      await shot('6-hover');
      s = await st();
    }
    /* the replay */
    const want = s.hash;
    const r = await h.command('replay', 8);
    check(r && r.state === s.hash >>> 0, `${gpu}${control ? ` (${control})` : ''}: replay starts from the recording (${r && r.bytes} bytes)`);
    let rs = await st();
    for (let n = 0; n < 40 && !rs.replay_done; n++) { await h.step(30); rs = await st(); }
    if (!control) check(rs.replay_done && rs.replay_match === 1 && rs.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (${rs.replay_match}, ${rs.replay_hash_match})`);
    else check(rs.replay_done && rs.replay_match === 0, `CONTROL ${gpu}: with ${control === 'set' ? "the computer's presses" : 'the pointer'} left out of the recording the replay differs (match ${rs.replay_match}): caught`);
    return { hash: want >>> 0, frame: h.frame };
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
console.log(failed ? `${failed} failed` : 'kitamae play: all passed');
process.exit(failed ? 1 : 0);
