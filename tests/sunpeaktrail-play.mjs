// Sunpeak Trail played through romdev on GL and WebGPU: the title's pages, a newcomer's whole game on a pad alone,
// every kind of move through the pad AND the pointer, and a replay of the match from its own recording.
//
//   node tests/sunpeaktrail-play.mjs [--gpu gl|webgpu|gl,webgpu] [--part title,newcomer,moves] [--out out/sunpeaktrail]
//
// title:    "How to play" and "Credits" open their pages from the title and back returns (no test switch: the title
//           stays); CONTROL: with no seats switch no match starts.
// newcomer: one person on a pad against one Easy CPU on Highland Pass (every deck also holds a guide, a botanist and a
//           field diary: SUNPEAKTRAIL_TEST_KIT, so actions come up early). The bot reads only what the table offers
//           (sunpeaktrail.target_*: the lit cards, market cards, map hexes and plates, and where they sit) and the cursor
//           the game placed; it walks the cursor with the d-pad the way it hops and confirms. It plays each kind of move
//           it has not played yet when the table offers it (a card first shows its reach, then a hex or a barrier), and
//           otherwise takes what the cursor starts on (the table's suggestion). Pass: the match ends with a legal
//           winner, the person played every kind of move (move, rubble or camp, barrier, buy, action, guide, pay,
//           remove, done removing, end the turn, keep the hand: sunpeaktrail.kinds, the rules' record of what the person
//           played), and each play changed the rules state as it should (a move or guide moves the explorer, a buy adds
//           a card, a barrier is kept, a removal takes a card away). CONTROL: SUNPEAKTRAIL_TEST_HIDE_KEEP (the rules
//           allow keeping the hand, the table never offers it): keeping the hand is never played.
// moves:    two hot seats on Highland Pass with the test kit; each kind of move is played at least once through the pad
//           and once through the pointer (tap a target: the cursor goes there; tap it again: it plays), each with the
//           same state checks; then `replay` must reach the same state and input hash; CONTROLS: the replay with the
//           pointer left out of the recording (CW_TEST_POINTER_UNRECORDED=1) must differ. Before the first move the
//           pointer rests on a market card (no click): its tooltip shows at once, picked by the pointer (bk.tip_focus,
//           bk.tip_pointer, bk.tip_shown rising); CONTROL: resting on the market's heading, on no thing, shows none.
// GL and WebGPU must agree: the newcomer game ends in the same state hash on both.
// Pictures: <out>/<gpu>-<name>.png. Each run takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sunpeaktrail-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/sunpeaktrail'));
const PARTS = opt('--part', 'title,newcomer,moves').split(',');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });

/* move kinds (rules.h M_*) and the table's targets (game.h TG_*, PL_*) */
const M = { MOVE: 1, ENTER: 2, CLEAR: 3, BUY: 4, ACTION: 5, GUIDE: 6, PAY: 7, TRASH: 8, TRASH_DONE: 9, END: 10, KEEP: 30 };
const NAME = Object.fromEntries(Object.entries(M).map(([k, v]) => [v, k.toLowerCase()]));
const TG = { CARD: 0, MARKET: 1, RESERVE: 2, HEX: 3, BARRIER: 4, PLATE: 5 };
const PL_KEEP = 1, C_GUIDE = 18;
const UI = { HAND: 1, DEST: 2, PAY: 3, TRASH: 4 };
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = [M.KEEP, M.GUIDE, M.ENTER, M.CLEAR, M.TRASH_DONE, M.TRASH, M.ACTION, M.PAY, M.BUY, M.MOVE, M.END];
const ALL = Object.values(M);

async function titlePages(gpu) {
  const h = await openCart('sunpeaktrail', { gpu, seed: 1, tag: `${gpu}-title` });
  const sh = async () => { const s = await h.state(); return { screen: s['shell.screen'], page: s['shell.page'], matches: s['sunpeaktrail.matches'] }; };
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
    await h.step(200);
    t = await sh();
    check(t.screen === 1 && !t.matches, `CONTROL ${gpu}: with no seats switch the title stays and no match starts (screen ${t.screen}, matches ${t.matches}): caught`);
  } finally {
    await h.close();
  }
}

/* one table driven by a bot; inputs: the inputs it may use ('pad', 'pointer') */
async function drive(gpu, { tag, env, inputs, maxDecisions = 900, shots = true, control = '', keep = false, checks = true }) {
  const h = await openCart('sunpeaktrail', { gpu, seed: 1, tag: `${gpu}-${tag}${control ? '-control' : ''}` });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('sunpeaktrail.')) o[k.slice(13)] = v; return o; };
  const shot = async (name) => { if (shots && !control) await h.shot(join(OUT, `${gpu}-${tag}-${name}.png`)); };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const settle = async (limit = 6000) => {
    let s = await st();
    for (let n = 0; n < limit && !s.ready && !s.over; n += 30) { await h.step(30); s = await st(); }
    return s;
  };
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons: Array.isArray(button) ? button : [button], until: at + 5 }], at + frames); };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).target_px;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  const walk = async (i) => {
    for (let n = 0; n < 24; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      const px = s.target_px, c = s.cursor;
      if (c < 0) { await press('right'); continue; }
      const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
      /* the way that points most nearly at it, then the diagonal (the d-pad held two ways), then the other way: the
       * first press that lands nearer is taken */
      const h1 = dx > 0 ? 'right' : 'left', v1 = dy > 0 ? 'down' : 'up';
      const order = Math.abs(dx) >= Math.abs(dy) ? [h1, [h1, v1], v1] : [v1, [v1, h1], h1];
      const dist = (q) => Math.hypot(q.target_px[2 * i] - q.target_px[2 * q.cursor], q.target_px[2 * i + 1] - q.target_px[2 * q.cursor + 1]);
      const d0 = dist(s);
      for (const way of order) {
        await press(way);
        const q = await st();
        if (process.env.SP_PLAY_DEBUG) console.log(`  press ${JSON.stringify(way)}: cursor ${c} to ${q.cursor} (want ${i})`);
        if (q.cursor === i || (q.cursor >= 0 && dist(q) < d0)) break;
      }
    }
    return (await st()).cursor === i;
  };
  /* pick target i with an input: the pad walks there and confirms, the pointer taps it twice */
  let stuck = 0;
  const pick = async (i, input) => {
    if (input === 'pointer') { await tapAt(i); if ((await st()).cursor === i) await tapAt(i); return true; }
    if (!(await walk(i))) {
      stuck++;
      if (process.env.SP_PLAY_DEBUG) { const d = await st(); console.log(`  walk to ${i} failed: cursor ${d.cursor}, mode ${d.mode}, targets ${JSON.stringify(Array.from({ length: d.targets }, (_, j) => [d.target_kind[j], d.target_value[j], d.target_move[j], d.target_on[j], d.target_px[2 * j], d.target_px[2 * j + 1]]))}`); await h.shot(join(OUT, `stuck-${stuck}.png`)); }
      return false;
    }
    await press('south');
    return true;
  };
  const used = Object.fromEntries(inputs.map((x) => [x, new Set()]));
  const wanted = (kind) => inputs.filter((x) => !used[x].has(kind));
  const targets = (s) => Array.from({ length: s.targets }, (_, i) => ({ i, kind: s.target_kind[i], value: s.target_value[i], move: s.target_move[i], on: !!s.target_on[i] }));
  const kindOf = (t) => (t.kind === TG.PLATE && t.value === PL_KEEP ? M.KEEP : t.move);
  let wrong = 0, rounds = 0, hash = 0;
  const verify = (kind, before, after) => {
    const p = before.turn;
    let ok = after.decisions === before.decisions + 1 && (after.kinds & (1 << (kind === M.KEEP ? 30 : kind))) !== 0;
    if (kind === M.MOVE || kind === M.GUIDE) ok &&= after.pos[p] !== before.pos[p];
    if (kind === M.BUY) ok &&= before.bought === 0 && after.bought === 1;
    if (kind === M.CLEAR && after.phase !== 2) ok &&= after.blocks[p] === before.blocks[p] + 1;
    if (kind === M.TRASH) ok &&= after.owned[p] === before.owned[p] - 1;
    if (!ok) { wrong++; console.log(`  ${NAME[kind]} did not change the state as it should (decisions ${before.decisions} to ${after.decisions}, pos ${before.pos[p]} to ${after.pos[p]}, owned ${before.owned[p]} to ${after.owned[p]}, barriers ${before.blocks[p]} to ${after.blocks[p]})`); }
  };
  let turn = 0;
  try {
    await h.command(`env ${env}${control ? ` ${control}` : ''}`);
    await h.step(120);
    let s = await settle();
    if (s.help) { await press('south', 20); s = await settle(); }
    check(s.help === 0 && s.mode === UI.HAND, `${gpu} ${tag}: the match is open, the card closed (mode ${s.mode})`);
    await shot('1-hand');
    if (tag === 'moves' && !control) { /* the tooltip under a resting pointer (bk_tip.h), and its control */
      const tip = async () => { const q = await h.state(); return { shown: q['bk.tip_shown'], focus: q['bk.tip_focus'], ptr: q['bk.tip_pointer'] }; };
      const mk = targets(s).find((t) => t.kind === TG.MARKET);
      const a = await tip();
      await call('input', { op: 'pointer', x: Math.round(s.target_px[2 * mk.i] * k), y: Math.round(s.target_px[2 * mk.i + 1] * k) }, h.session);
      await h.step(4);
      const b = await tip();
      check(b.focus >= 0 && b.ptr === 1 && b.shown > a.shown, `${gpu} ${tag}: the pointer resting on a market card shows its tooltip at once (focus ${b.focus}, by the pointer ${b.ptr}, frames shown ${a.shown} to ${b.shown})`);
      await shot('1-hover');
      await call('input', { op: 'pointer', x: Math.round(1032 * k), y: Math.round(66 * k) }, h.session);
      await h.step(4);
      const c = await tip();
      check(c.focus === -1 && c.ptr === 0, `CONTROL ${gpu} ${tag}: resting on the market's heading, on no thing, shows no tooltip (focus ${c.focus}): caught`);
      s = await st();
    }
    let shotDest = false;
    for (let d = 0; d < maxDecisions && !s.over; d++) {
      s = await settle();
      if (s.over) break;
      const input = inputs[turn++ % inputs.length];
      const ts = targets(s);
      const on = ts.filter((t) => t.on);
      let choice = null, kind = 0;
      /* a kind not yet played with this input, offered directly */
      for (const want of PREFER) {
        if (!wanted(want).includes(input)) continue;
        const t = on.find((x) => kindOf(x) === want && (want !== M.END || true));
        if (t) { choice = t; kind = want; break; }
        if (s.mode === UI.HAND && (want === M.GUIDE || want === M.MOVE || want === M.CLEAR)) {
          const card = on.find((x) => x.kind === TG.CARD && x.move === 0 && (want === M.GUIDE ? x.value === C_GUIDE : x.value !== C_GUIDE));
          if (card) { choice = card; kind = 0; break; }
        }
      }
      if (!choice) { /* the table's suggestion: where the cursor stands */
        choice = ts[s.cursor] && ts[s.cursor].on ? ts[s.cursor] : on[0];
        kind = choice ? kindOf(choice) : 0;
      }
      if (!choice) { check(false, `${gpu} ${tag}: nothing to choose (mode ${s.mode})`); break; }
      const before = s;
      await pick(choice.i, input);
      s = await st();
      if (kind === 0 && s.mode === UI.DEST) { /* a card picked: now its reach */
        if (!shotDest) { await shot('2-reach'); shotDest = true; }
        const dts = targets(s).filter((t) => t.on);
        let t2 = null;
        for (const want of [M.GUIDE, M.CLEAR, M.MOVE]) {
          if (!wanted(want).includes(input)) continue;
          t2 = dts.find((x) => x.move === want);
          if (t2) break;
        }
        if (!t2) t2 = targets(s)[s.cursor] && targets(s)[s.cursor].on ? targets(s)[s.cursor] : dts[0];
        kind = t2.move;
        await pick(t2.i, input);
        s = await st();
      }
      if (kind && s.decisions === before.decisions + 1) {
        verify(kind, before, s);
        used[input].add(kind);
      } else if (kind) {
        stuck++;
        if (stuck > 20) { check(false, `${gpu} ${tag}: presses keep failing to play (${NAME[kind]})`); break; }
      }
      rounds = s.round;
    }
    s = checks ? await settle(30000) : await st();
    hash = s.hash;
    await shot('3-end');
    const missing = (x) => ALL.filter((kk) => !used[x].has(kk)).map((kk) => NAME[kk]);
    if (!checks) { /* a short run for a replay control */ } else if (control) {
      check(!used[inputs[0]].has(M.KEEP), `CONTROL ${gpu} ${tag}: with the keep plate hidden, keeping the hand is never played (played: ${[...used[inputs[0]]].map((x) => NAME[x]).join(' ')}): caught`);
    } else {
      check(s.over === 1 && s.winner >= 0 && s.reason === 0, `${gpu} ${tag}: the match ends with a legal winner at the terrace, not the round guard (over ${s.over}, winner ${s.winner}, reason ${s.reason}, round ${s.round + 1})`);
      for (const x of inputs) check(missing(x).length === 0, `${gpu} ${tag}: every kind of move played through the ${x} (missing: ${missing(x).join(' ') || 'none'})`);
      check(wrong === 0, `${gpu} ${tag}: every play changed the rules state as it should (${wrong} wrong)`);
    }
    return { hash, h };
  } finally {
    if (!keep) await h.close();
  }
}

async function replay(gpu, h, { pointerOff = false } = {}) {
  const st = async () => { const s = await h.state(); return { done: s['sunpeaktrail.replay_done'], state: s['sunpeaktrail.replay_match'], input: s['sunpeaktrail.replay_hash_match'] }; };
  await h.command('replay');
  let r = await st();
  for (let i = 0; i < 60 && !r.done; i++) { await h.step(600); r = await st(); }
  if (pointerOff) check(r.done === 1 && !(r.state && r.input), `CONTROL ${gpu}: with the pointer left out of the recording the replay differs (state ${r.state}, input ${r.input}): caught`);
  else check(r.done === 1 && r.state === 1 && r.input === 1, `${gpu}: the match replayed from its recording reaches the same state and input hash (done ${r.done}, state ${r.state}, input ${r.input})`);
}

const gpus = gpusArg(process.argv);
const KIT = 'SUNPEAKTRAIL_TEST_KIT=1 SUNPEAKTRAIL_FAST=1 SUNPEAKTRAIL_ROUTE=1';
const ends = {};
for (const gpu of gpus) {
  if (PARTS.includes('title')) await titlePages(gpu);
  if (PARTS.includes('newcomer')) {
    const r = await drive(gpu, { tag: 'newcomer', env: `SUNPEAKTRAIL_SEATS=p SUNPEAKTRAIL_RIVALS=1 SUNPEAKTRAIL_LEVEL=0 SUNPEAKTRAIL_SEED=11 ${KIT}`, inputs: ['pad'] });
    ends[gpu] = r.hash;
  }
  if (PARTS.includes('moves')) {
    const r = await drive(gpu, { tag: 'moves', env: `SUNPEAKTRAIL_SEATS=h:h SUNPEAKTRAIL_SEED=5 ${KIT}`, inputs: ['pad', 'pointer'], maxDecisions: 500, keep: true });
    try { await replay(gpu, r.h); } finally { await r.h.close(); }
  }
}
if (PARTS.includes('newcomer')) {
  await drive(gpus[0], { tag: 'newcomer', env: `SUNPEAKTRAIL_SEATS=p SUNPEAKTRAIL_RIVALS=1 SUNPEAKTRAIL_LEVEL=0 SUNPEAKTRAIL_SEED=11 ${KIT}`, inputs: ['pad'], control: 'SUNPEAKTRAIL_TEST_HIDE_KEEP=1', maxDecisions: 120 });
  if (ends.gl !== undefined && ends.webgpu !== undefined) check(ends.gl === ends.webgpu, `GL and WebGPU end the newcomer game in the same state (${ends.gl}, ${ends.webgpu})`);
}
if (PARTS.includes('moves')) {
  const r = await drive(gpus[0], { tag: 'moves-pointer-off', env: `SUNPEAKTRAIL_SEATS=h:h SUNPEAKTRAIL_SEED=5 ${KIT} CW_TEST_POINTER_UNRECORDED=1`, inputs: ['pointer'], maxDecisions: 12, shots: false, keep: true, checks: false });
  try { await replay(gpus[0], r.h, { pointerOff: true }); } finally { await r.h.close(); }
}
console.log(failed ? `${failed} failed` : 'sunpeaktrail play: all passed');
process.exit(failed ? 1 : 0);
