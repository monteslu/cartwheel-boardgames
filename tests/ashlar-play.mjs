// Ashlar played through romdev on GL and on WebGPU: the title's pages, a person's picks and plays on the pad and the
// pointer, putting a pick back, the computers' picks, and a replay of the match from its own recording, with pictures.
//
//   node tests/ashlar-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/ashlar]
//
// One run per GPU (seats: a person on pad 1 as Crimson and two Normal computers, seed 3):
//   - the title, on a load of its own: "How to play" and "Credits" open their pages and back returns to the title;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad: hop the cursor along the lifted hand, confirm (the card is picked: the plaques come up), back (the
//     card goes back: an undo), confirm again, then confirm a plaque (a decision: as.decisions up by one);
//   - the computers pick in turn through the pad's actions; the person's next pick comes back with the hand passed;
//   - the pointer: tap a card (the cursor goes there), tap it again (picked), tap a lit plaque twice (played);
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the computers' presses left out of the recording) and with CW_TEST_POINTER_UNRECORDED=1
// (the pointer left out), and with no seats switch the title stays put.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ashlar-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/ashlar');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
const PICK = 3, ACT = 4; // rules.h AS_PH_*

async function titlePages(gpu) {
  const h = await openCart('ashlar', { gpu, seed: 1, tag: `${gpu}-title` });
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
  const h = await openCart('ashlar', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('as.')) o[k.slice(3)] = v; return o; };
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
  const press = async (button, after = 20) => { const at = await h.now(); await h.timeline([tap(at + 3, button)], at + 3 + after); return st(); };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env ASHLAR_SEED=3' : `env ASHLAR_SEATS=p,c1,c1 ASHLAR_SEED=3${sw}`);
    await h.step(90);
    if (control === 'nostart') {
      const t = (await h.state())['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await st();
    if (!control) {
      check(s.help === 1 && s.turn === 0, `${gpu}: the match opens on the how-to-play card, the person to pick (help ${s.help}, turn ${s.turn})`);
      await shot('1-help');
    }
    s = await press('south');
    check(s.help === 0, `${gpu}: confirm closes the card (help ${s.help})`);
    const TB = s.t_build; /* the first plaque's target: the hand's slots come before it */
    const c0 = s.target;
    check(c0 >= 0 && c0 < TB && s.tkind[c0] > 0, `${gpu}: the cursor starts on a card of the lifted hand (target ${c0})`);
    s = await press(c0 < 6 ? 'right' : 'left');
    check(s.target !== c0 && s.target < TB, `${gpu}: the pad hops the cursor along the hand (${c0} to ${s.target})`);
    await shot('2-cursor');
    s = await press('south', 30);
    check(s.phase === ACT && s.target >= TB, `${gpu}: confirm picks the card, the plaques come up (phase ${s.phase}, target ${s.target})`);
    await shot('3-picked');
    s = await press('east', 30);
    check(s.phase === PICK && s.undos === 1, `${gpu}: back puts the card back (phase ${s.phase}, undos ${s.undos})`);
    s = await press('south', 30);
    const h0 = s.hand[0];
    s = await press('south', 40);
    check(s.hand[0] === h0 - 1 && s.pad_moves === 3, `${gpu}: confirm on a plaque plays the card by the pad (hand ${h0} to ${s.hand[0]}, pad moves ${s.pad_moves})`);
    await shot('4-played');
    s = await untilMine();
    check(s.turn === 0 && s.cpu_moves >= 4 && s.pick === 1, `${gpu}: the computers pick in turn through the pad's actions (cpu moves ${s.cpu_moves}, pick ${s.pick + 1})`);
    await h.step(60);
    await shot('5-passed');
    /* the pointer: a tap on another card moves the cursor, a second tap picks it, two taps on a lit plaque play it */
    s = await st();
    const tc = s.tkind.findIndex((x, i) => i < TB && x > 0 && i !== s.target);
    await pt(tc);
    s = await st();
    check(s.target === tc && s.phase === PICK, `${gpu}: a tap on a card moves the cursor there (cursor ${s.target})`);
    await pt(tc, 30);
    s = await st();
    if (!control || control === 'pointer') check(s.phase === ACT, `${gpu}: a second tap picks it (phase ${s.phase})`);
    const tpq = s.tkind.findIndex((x, i) => i >= TB && x > 0);
    const d1 = s.decisions, p1 = s.pointer_picks, hp = s.hand[0];
    if (tpq >= 0) {
      if (s.target !== tpq) await pt(tpq);
      await pt(tpq, 40);
    }
    s = await st();
    if (!control || control === 'pointer') check(s.decisions >= d1 + 1 && s.pointer_picks === p1 + 1 && s.hand[0] === hp - 1, `${gpu}: taps on a plaque play the card (decisions ${d1} to ${s.decisions}: the computer next may have picked too; pointer picks ${p1} to ${s.pointer_picks}, hand ${hp} to ${s.hand[0]})`);
    await shot('6-pointer');
    s = await untilMine();
    await h.step(30);
    s = await st();
    const want = s.hash;
    const r = await h.command('replay', 8);
    check(r && r.state === s.hash >>> 0, `${gpu}${control ? ` (${control})` : ''}: replay starts from the recording (${r && r.bytes} bytes)`);
    let rs = await st();
    for (let n = 0; n < 60 && !rs.replay_done; n++) { await h.step(30); rs = await st(); }
    if (!control) check(rs.replay_done && rs.replay_match === 1 && rs.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (${rs.replay_match}, ${rs.replay_hash_match})`);
    else check(rs.replay_done && rs.replay_match === 0, `CONTROL ${gpu}: with ${control === 'set' ? "the computers' presses" : 'the pointer'} left out of the recording the replay differs (match ${rs.replay_match}): caught`);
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
for (const c of ['set', 'pointer', 'nostart']) await play(gpus[0], { control: c });
console.log(failed ? `${failed} failed` : 'ashlar play: all passed');
process.exit(failed ? 1 : 0);
