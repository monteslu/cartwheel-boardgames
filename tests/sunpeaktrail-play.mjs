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
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the moves run stops for each pointer play, plays its taps here (one input
// sequence, its look in the same call; tests/lib/tapleg.mjs) and goes on; the pointer plays only a kind it still lacks (a card's reach included),
// every other choice goes by the pad.
// Pictures: <out>/<gpu>-<name>.png. Each run takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runBot } from './lib/bot.mjs';
import { runTapLegs } from './lib/tapleg.mjs';
import { seq, stepTo, tapPlan } from './lib/ranges.mjs';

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
  const fields = ['shell.screen', 'shell.page', 'sunpeaktrail.matches'];
  const sh = (r) => { const s = r.fields; return { screen: s['shell.screen'], page: s['shell.page'], matches: s['sunpeaktrail.matches'] }; };
  try {
    let t = sh(await seq(h, [{ frames: 40 }], { fields }));
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = sh(await seq(h, tapPlan([[5, 'down'], [20, 'south']], 50), { fields }));
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    t = sh(await seq(h, tapPlan([[5, 'east'], [25, 'down'], [40, 'south']], 70), { fields }));
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    t = sh(await seq(h, tapPlan([[5, 'east']], 230), { fields }));
    check(t.screen === 1 && !t.matches, `CONTROL ${gpu}: with no seats switch the title stays and no match starts (screen ${t.screen}, matches ${t.matches}): caught`);
  } finally {
    await h.close();
  }
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run inside romdev's sandbox (input({op:'policy'})) or
 * here for a pointer play. F is the latest look; every action yields its input steps and gets the look after them. Its
 * state lives in R (JSON), so a run stopped for a pointer play goes on from R in the next call. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('sunpeaktrail.')) o[key.slice(13)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* tapAt(i, frames = 8) {
  const px = st().target_px;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
function* settle(limit = 6000) {
  let s = st();
  for (let n = 0; n < limit && !s.ready && !s.over; n += 30) { yield* act([{ frames: 30 }]); s = st(); }
  return s;
}
/* a picture (one frame on, so a run that hands over right after it still takes it) */
function* shot(name) { if (A.shots && !A.control) F = yield { shot: `${A.gpu}-${A.tag}-${name}`, steps: [{ frames: 1 }] }; }
const targets = (s) => Array.from({ length: s.targets }, (_, i) => ({ i, kind: s.target_kind[i], value: s.target_value[i], move: s.target_move[i], on: !!s.target_on[i] }));
const kindOf = (t) => (t.kind === TG.PLATE && t.value === PL_KEEP ? M.KEEP : t.move);
function* walk(R, i) {
  for (let n = 0; n < 24; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.target_px, c = s.cursor;
    if (c < 0) { yield* press('right'); continue; }
    const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
    /* the way that points most nearly at it, then the diagonal (the d-pad held two ways), then the other way: the
     * first press that lands nearer is taken */
    const h1 = dx > 0 ? 'right' : 'left', v1 = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h1, [h1, v1], v1] : [v1, [v1, h1], h1];
    const dist = (q) => Math.hypot(q.target_px[2 * i] - q.target_px[2 * q.cursor], q.target_px[2 * i + 1] - q.target_px[2 * q.cursor + 1]);
    const d0 = dist(s);
    for (const way of order) {
      yield* press(way);
      const q = st();
      if (A.debug) R.notes.push(`  press ${JSON.stringify(way)}: cursor ${c} to ${q.cursor} (want ${i})`);
      if (q.cursor === i || (q.cursor >= 0 && dist(q) < d0)) break;
    }
  }
  return st().cursor === i;
}
/* pick target i with an input: the pad walks there and confirms, the pointer taps it twice */
function* pick(R, i, input) {
  if (input === 'pointer') { yield* tapAt(i); if (st().cursor === i) yield* tapAt(i); return true; }
  if (!(yield* walk(R, i))) {
    R.stuck++;
    if (A.debug) { const d = st(); R.notes.push(`  walk to ${i} failed: cursor ${d.cursor}, mode ${d.mode}, targets ${JSON.stringify(Array.from({ length: d.targets }, (_, j) => [d.target_kind[j], d.target_value[j], d.target_move[j], d.target_on[j], d.target_px[2 * j], d.target_px[2 * j + 1]]))}`); }
    return false;
  }
  yield* press('south');
  return true;
}
function verify(R, kind, before, after) {
  const p = before.turn;
  let ok = after.decisions === before.decisions + 1 && (after.kinds & (1 << (kind === M.KEEP ? 30 : kind))) !== 0;
  if (kind === M.MOVE || kind === M.GUIDE) ok &&= after.pos[p] !== before.pos[p];
  if (kind === M.BUY) ok &&= before.bought === 0 && after.bought === 1;
  if (kind === M.CLEAR && after.phase !== 2) ok &&= after.blocks[p] === before.blocks[p] + 1;
  if (kind === M.TRASH) ok &&= after.owned[p] === before.owned[p] - 1;
  if (!ok) { R.wrong++; R.notes.push(`  ${NAME[kind]} did not change the state as it should (decisions ${before.decisions} to ${after.decisions}, pos ${before.pos[p]} to ${after.pos[p]}, owned ${before.owned[p]} to ${after.owned[p]}, barriers ${before.blocks[p]} to ${after.blocks[p]})`); }
}
const wantedBy = (R, kind) => A.inputs.filter((x) => R.used[x].indexOf(kind) < 0);
/* what `input` would play now: a kind it has not played yet, offered directly, or a card whose reach leads to one
 * (full: else the table's suggestion) */
function choose(s, R, input, full) {
  const ts = targets(s), on = ts.filter((t) => t.on);
  let choice = null, kind = 0;
  for (const want of PREFER) {
    if (!wantedBy(R, want).includes(input)) continue;
    const t = on.find((x) => kindOf(x) === want);
    if (t) { choice = t; kind = want; break; }
    if (s.mode === UI.HAND && (want === M.GUIDE || want === M.MOVE || want === M.CLEAR)) {
      /* (the pointer does not pick a card on the chance that its reach holds a barrier: it clears one the table offers
       * directly, as most barriers come; each pointer play costs requests) */
      if (!full && want === M.CLEAR) continue;
      const card = on.find((x) => x.kind === TG.CARD && x.move === 0 && (want === M.GUIDE ? x.value === C_GUIDE : x.value !== C_GUIDE));
      if (card) { choice = card; kind = 0; break; }
    }
  }
  if (!choice && full) { /* the table's suggestion: where the cursor stands */
    choice = ts[s.cursor] && ts[s.cursor].on ? ts[s.cursor] : on[0];
    kind = choice ? kindOf(choice) : 0;
  }
  return { choice, kind };
}
/* the pointer plays a kind it still lacks; everything else goes by the pad */
function decide(s, R) {
  if (A.inputs.length > 1) {
    const c = choose(s, R, 'pointer', false);
    if (c.choice) return { choice: c.choice, kind: c.kind, input: 'pointer' };
    const d = choose(s, R, 'pad', true);
    return { choice: d.choice, kind: d.kind, input: 'pad' };
  }
  const d = choose(s, R, A.inputs[0], true);
  return { choice: d.choice, kind: d.kind, input: A.inputs[0] };
}
/* a pointer play: its taps, run here in one sequence (tests/lib/tapleg.mjs): when the cursor is elsewhere the first tap
 * brings it there and the second plays; when it is already there the first plays (and a second follows, on the next
 * look, only if the cursor is still there, as the old driver did). stage 1: a card or a direct play; stage 2: a card's
 * reach */
function tapPlay(R, i, kind, before, stage) {
  const s = st(), x = Math.round(s.target_px[2 * i] * A.k), y = Math.round(s.target_px[2 * i + 1] * A.k);
  const twice = s.cursor !== i;
  R.tap = { steps: twice ? [...tapSteps(x, y, 8), ...tapSteps(x, y, 8)] : tapSteps(x, y, 8) };
  R.wait = { i, kind, before, x, y, second: twice, stage };
}
/* after the first pick: a card shows its reach (the second pick); returns the kind played, or -1 while a pointer play
 * of the reach is still to come */
function* reach(R, kind, input, before) {
  let s = st();
  if (!(kind === 0 && s.mode === UI.DEST)) return kind;
  if (!R.shotDest) { yield* shot('2-reach'); R.shotDest = true; s = st(); }
  const dts = targets(s).filter((t) => t.on);
  let t2 = null;
  for (const want of [M.GUIDE, M.CLEAR, M.MOVE]) {
    if (!wantedBy(R, want).includes(input)) continue;
    t2 = dts.find((x) => x.move === want);
    if (t2) break;
  }
  if (!t2) t2 = targets(s)[s.cursor] && targets(s)[s.cursor].on ? targets(s)[s.cursor] : dts[0];
  if (input === 'pointer') { tapPlay(R, t2.i, t2.move, before, 2); return -1; }
  yield* pick(R, t2.i, input);
  return t2.move;
}
function after(R, kind, input, before) {
  const s = st();
  if (kind && s.decisions === before.decisions + 1) {
    verify(R, kind, before, s);
    if (R.used[input].indexOf(kind) < 0) R.used[input].push(kind);
  } else if (kind) {
    R.stuck++;
    if (R.stuck > 20) { R.checks.push([0, `${A.gpu} ${A.tag}: presses keep failing to play (${NAME[kind]})`]); R.stop = true; }
  }
}
function* main(A0, f, R) {
  F = f;
  if (A.part === 'start') { /* the card: confirm closes it */
    yield* act([{ frames: 120 }]);
    let s = yield* settle();
    if (s.help) { yield* press('south', 20); s = yield* settle(); }
    R.help = s.help; R.mode = s.mode;
    yield* shot('1-hand');
    R.done = true;
    return;
  }
  if (R.wait) { /* on from a pointer play */
    const w = R.wait;
    R.wait = null;
    if (!w.second && st().cursor === w.i) { R.tap = { steps: tapSteps(w.x, w.y, 8) }; R.wait = { ...w, second: true }; return; }
    const kind = w.stage === 1 ? yield* reach(R, w.kind, 'pointer', w.before) : w.kind;
    if (kind < 0) return;
    after(R, kind, 'pointer', w.before);
    R.d++;
  }
  for (; R.d < A.maxDecisions && !R.stop; R.d++) {
    const s = yield* settle();
    if (s.over) break;
    const c = decide(s, R);
    if (!c.choice) { R.checks.push([0, `${A.gpu} ${A.tag}: nothing to choose (mode ${s.mode})`]); break; }
    if (c.input === 'pointer') { const lb = c.kind ? NAME[c.kind] : `card-${c.choice.value}`; R.ptr[lb] = (R.ptr[lb] || 0) + 1; tapPlay(R, c.choice.i, c.kind, s, 1); return; }
    yield* pick(R, c.choice.i, c.input);
    const kind = yield* reach(R, c.kind, c.input, s);
    after(R, kind, c.input, s);
  }
  const s = A.checks ? yield* settle(30000) : st();
  R.hash = s.hash;
  R.end = { over: s.over, winner: s.winner, reason: s.reason, round: s.round };
  yield* shot('3-end');
  R.done = true;
}

const BOT_SRC = [
  `const M = ${JSON.stringify(M)}, NAME = ${JSON.stringify(NAME)}, TG = ${JSON.stringify(TG)}, UI = ${JSON.stringify(UI)};`,
  `const PL_KEEP = ${PL_KEEP}, C_GUIDE = ${C_GUIDE}, PREFER = ${JSON.stringify(PREFER)};`,
  PAD_SRC,
  `let F = null; const st = ${st}; ${act} ${press} ${tapAt} ${settle} ${shot} const targets = ${targets}; const kindOf = ${kindOf}; const wantedBy = ${wantedBy};`,
  walk, pick, verify, choose, decide, tapPlay, reach, after, main,
].join('\n');

/* one table driven by the bot; inputs: the inputs it may use ('pad', 'pointer') */
async function drive(gpu, { tag, env, inputs, maxDecisions = 900, shots = true, control = '', keep = false, checks = true }) {
  const h = await openCart('sunpeaktrail', { gpu, seed: 1, tag: `${gpu}-${tag}${control ? '-control' : ''}` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  try {
    await h.command(`env ${env}${control ? ` ${control}` : ''}`);
    const fields = await fieldNames(h, 'sunpeaktrail.');
    const args = { gpu, tag, inputs, maxDecisions, shots, control: !!control, checks, k, debug: !!process.env.SP_PLAY_DEBUG };
    const start = await runBot(h, { src: BOT_SRC, args: { ...args, part: 'start' }, fields, maxFrames: 20000, shotDir: OUT });
    check(start.result.help === 0 && start.result.mode === UI.HAND, `${gpu} ${tag}: the match is open, the card closed (mode ${start.result.mode})`);
    if (tag === 'moves' && !control) { /* the tooltip under a resting pointer (bk_tip.h), and its control */
      const s = start.fields;
      const tipF = ['bk.tip_shown', 'bk.tip_focus', 'bk.tip_pointer'];
      const tip = (q) => ({ shown: q['bk.tip_shown'], focus: q['bk.tip_focus'], ptr: q['bk.tip_pointer'] });
      const kinds = s['sunpeaktrail.target_kind'], px = s['sunpeaktrail.target_px'];
      const mi = kinds.slice(0, s['sunpeaktrail.targets']).findIndex((x) => x === TG.MARKET);
      const a = tip(await h.state());
      const b = tip((await seq(h, [{ pointer: { x: Math.round(px[2 * mi] * k), y: Math.round(px[2 * mi + 1] * k), left: false }, frames: 4 }], { fields: tipF })).fields);
      check(b.focus >= 0 && b.ptr === 1 && b.shown > a.shown, `${gpu} ${tag}: the pointer resting on a market card shows its tooltip at once (focus ${b.focus}, by the pointer ${b.ptr}, frames shown ${a.shown} to ${b.shown})`);
      await h.shot(join(OUT, `${gpu}-${tag}-1-hover.png`));
      const c = tip((await seq(h, [{ pointer: { x: Math.round(1032 * k), y: Math.round(66 * k), left: false }, frames: 4 }], { fields: tipF })).fields);
      check(c.focus === -1 && c.ptr === 0, `CONTROL ${gpu} ${tag}: resting on the market's heading, on no thing, shows no tooltip (focus ${c.focus}): caught`);
    }
    const R0 = { used: Object.fromEntries(inputs.map((x) => [x, []])), d: 0, wrong: 0, stuck: 0, shotDest: false, checks: [], notes: [], tap: null, wait: null, stop: false, ptr: {} };
    const { R } = await runTapLegs(h, { src: BOT_SRC, args, fields, R: R0, shotDir: OUT });
    for (const n of R.notes) console.log(n);
    if (inputs.includes('pointer')) console.log(`${gpu} ${tag}: pointer plays ${JSON.stringify(R.ptr)}`);
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = Object.fromEntries(inputs.map((x) => [x, new Set(R.used[x])]));
    const missing = (x) => ALL.filter((kk) => !used[x].has(kk)).map((kk) => NAME[kk]);
    if (!checks) { /* a short run for a replay control */ } else if (control) {
      check(!used[inputs[0]].has(M.KEEP), `CONTROL ${gpu} ${tag}: with the keep plate hidden, keeping the hand is never played (played: ${[...used[inputs[0]]].map((x) => NAME[x]).join(' ')}): caught`);
    } else {
      const e = R.end;
      check(e.over === 1 && e.winner >= 0 && e.reason === 0, `${gpu} ${tag}: the match ends with a legal winner at the terrace, not the round guard (over ${e.over}, winner ${e.winner}, reason ${e.reason}, round ${e.round + 1})`);
      for (const x of inputs) check(missing(x).length === 0, `${gpu} ${tag}: every kind of move played through the ${x} (missing: ${missing(x).join(' ') || 'none'})`);
      check(R.wrong === 0, `${gpu} ${tag}: every play changed the rules state as it should (${R.wrong} wrong)`);
    }
    return { hash: R.hash, h };
  } finally {
    if (!keep) await h.close();
  }
}

/* the replay: one step that stops when it is done, its fields read in the same call */
async function replay(gpu, h, { pointerOff = false } = {}) {
  await h.command('replay');
  const f = (await stepTo(h, 60 * 600, { fields: ['sunpeaktrail.replay_done', 'sunpeaktrail.replay_match', 'sunpeaktrail.replay_hash_match'], stopWhen: { field: 'sunpeaktrail.replay_done', equals: 1 } })).fields;
  const r = { done: f['sunpeaktrail.replay_done'], state: f['sunpeaktrail.replay_match'], input: f['sunpeaktrail.replay_hash_match'] };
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
