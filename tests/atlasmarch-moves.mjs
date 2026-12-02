// Atlas March: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/atlasmarch-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/atlasmarch-moves]
//
// Three hot seats (people all: the free pad drives whoever is to move; seed 5, no pauses). A move of several parts is
// chosen a part at a time on the table (an attack: the region it comes from, the region it goes into, then a roll
// plaque; a count of troops: the region, then a count plaque; a trade: three cards, then the trade plaque), each part
// through the same input. At each choice the driver picks a kind of move that still lacks a pad or a pointer play
// (choose the goal, set a starting troop, name a capital, trade a set, keep the cards, set troops down, attack, roll
// till it falls, stop, move in, fortify, end the turn), walks or taps its parts and checks that the rules state shows it
// (a troop more on the board, a capital named, a set traded, the dice rolled, a region taken and filled, a move made, the
// turn passed). Every kind must be played through each input. The main game conquers the world (chosen by the pad); a
// second load chooses capitals by the pointer and names capitals by the pad and the pointer.
// CONTROL that must fail: ATLASMARCH_TEST_HIDE=blitz (the rules allow rolling till it falls but the table never offers
// it): it is never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays it here (one input sequence a tap,
// its look in the same call) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { runBot, fieldNames, PAD_SRC } from './lib/bot.mjs';
export const KIND = ['', 'mode', 'setup', 'capital', 'trade', 'keep', 'place', 'attack', 'blitz', 'stop', 'occupy', 'fortify', 'end'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const PH = { mode: 0, deal: 1, setup: 2, capital: 3, trade: 4, place: 5, attack: 6, battle: 7, occupy: 8, draw: 9, fortify: 10, over: 11 };
/* step targets (am.tkind 20 + the act type) */
export const STEP = { from: 22, to: 23, card: 24, bonus: 25, back: 26, minus: 27, plus: 28 };
/* plaque roles (am.targ of a plaque) */
export const BR = { world: 1, capitals: 2, trade: 3, keep: 4, stop: 5, end: 6, back: 7, minus: 8, count: 9, plus: 10, half: 11, all: 12, roll1: 13, roll2: 14, roll3: 15, blitz: 16 };
export const NT = 42, CARD0 = 42, BTN0 = 54;


/* target helpers over a state */
export const lit = (s, kind) => s.tkind.map((x, i) => (x === kind ? i : -1)).filter((i) => i >= 0);
export const plaque = (s, role) => { for (let i = BTN0; i < s.tkind.length; i++) if (s.tkind[i] && s.targ[i] === role) return i; return -1; };
/* the attack with the best odds: the from with the most troops over its weakest lit neighbour (read after the from step) */
export function bestFrom(s) {
  let best = -1;
  for (const t of lit(s, STEP.from)) if (best < 0 || s.tr[t] > s.tr[best]) best = t;
  return best;
}
export function weakestTo(s) {
  let best = -1;
  for (const t of lit(s, STEP.to)) if (best < 0 || s.tr[t] < s.tr[best]) best = t;
  return best;
}


/* did the rules do what the kind says? (b before, a after) */
export function effect(want, b, a) {
  const seat = b.turn, sum = (x) => x.reduce((p, q) => p + q, 0);
  switch (want) {
  case K.mode: return a.phase === PH.setup;
  case K.setup: return sum(a.tr) === sum(b.tr) + 1;
  case K.capital: return a.turn !== b.turn || a.phase !== b.phase;
  case K.trade: return a.sets === b.sets + 1 && a.cards[seat] === b.cards[seat] - 3;
  case K.keep: return a.phase === PH.place || a.phase === PH.attack;
  case K.place: return a.pending < b.pending || a.phase !== b.phase;
  case K.attack:
  case K.blitz: return sum(a.tr) < sum(b.tr);
  case K.stop: return a.phase === PH.fortify || a.phase === PH.draw;
  case K.occupy: return a.phase !== PH.occupy;
  case K.fortify:
  case K.end: return a.turn !== seat || a.phase !== PH.fortify;
  default: return false;
  }
}

/* the kinds the table can lead to now (directly or through parts) */
export function offered(s) {
  const o = new Set();
  for (let i = 0; i < s.tkind.length; i++) if (s.tkind[i] > 0 && s.tkind[i] < 20) o.add(s.tkind[i]);
  if (s.phase === PH.place) o.add(K.place);
  if (s.phase === PH.attack && (s.stage === 0 ? lit(s, STEP.from).length : true)) { o.add(K.attack); if (plaque(s, BR.blitz) >= 0 || s.stage < 2) o.add(K.blitz); }
  if (s.phase === PH.fortify && lit(s, STEP.from).length) o.add(K.fortify);
  if (s.phase === PH.trade && lit(s, STEP.card).length) o.add(K.trade);
  if (s.phase === PH.occupy) o.add(K.occupy);
  return o;
}


/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('am.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
/* a press: 2 frames released, 3 held, the rest released (the old timeline: frames at+2..at+4 of `frames`) */
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* pressWay(buttons, frames = 7) { yield* act(pressSteps(buttons, frames)); }
/* the pointer: press on target i's screen spot for 2 frames, release, then `frames` more (canvas px * A.k) */
function* tapAt(i, frames = 8) {
  const px = st().tpx;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
/* the pad: walk the cursor to target i, the way a person reads the screen (the way nearest the target's direction first) */
function* walk(i) {
  for (let n = 0; n < 80; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.tpx, c = s.cursor;
    const ang = Math.atan2(px[2 * i + 1] - px[2 * c + 1], px[2 * i] - px[2 * c]);
    const order = WAYS.map((w, j) => ({ w, d: Math.abs(((ang - (j * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
    let moved = false;
    for (const { w, d } of order) {
      if (d > Math.PI / 2 + 0.01) break;
      yield* pressWay(w);
      if (st().cursor !== c) { moved = true; break; }
    }
    if (!moved) return false;
  }
  return st().cursor === i;
}
/* choose target i through `via`: the pad walks there and confirms; the pointer taps it (the cursor goes there) and
 * taps again */
function* choose(i, via) {
  if (via === 'pad') {
    if (!(yield* walk(i))) return false;
    yield* press('south', 7);
  } else {
    if (st().cursor !== i) yield* tapAt(i, 4);
    yield* tapAt(i, 7);
  }
  return true;
}

/* play one move of `want` kind through `via`, part by part; returns false when the table offers no way to it now */
function* playKind(want, via, { goal = 'world' } = {}) {
  let s = st();
  function* go(i) { const ok = yield* choose(i, via); s = st(); return ok; }
  switch (want) {
  case K.mode: { const p = plaque(s, goal === 'capitals' ? BR.capitals : BR.world); return p >= 0 && (yield* go(p)); }
  case K.setup:
  case K.capital: { const t = lit(s, want); return t.length > 0 && (yield* go(t[t.length - 1])); }
  case K.keep: { const p = plaque(s, BR.keep); return p >= 0 && (yield* go(p)); }
  case K.stop: { for (let n = 0; n < 3 && s.stage && plaque(s, BR.back) >= 0; n++) yield* go(plaque(s, BR.back)); const p = plaque(s, BR.stop); return p >= 0 && (yield* go(p)); }
  case K.end: { for (let n = 0; n < 3 && s.stage && plaque(s, BR.back) >= 0; n++) yield* go(plaque(s, BR.back)); const p = plaque(s, BR.end); return p >= 0 && (yield* go(p)); }
  case K.trade: {
    for (let n = 0; n < 4 && plaque(s, BR.trade) < 0; n++) {
      const c = lit(s, STEP.card).find((i) => !s.pick[i - CARD0]);
      if (c === undefined || !(yield* go(c))) return false;
    }
    const p = plaque(s, BR.trade);
    if (p < 0) return false;
    yield* go(p);
    if (s.stage === 4) { const r = lit(s, K.trade); return r.length > 0 && (yield* go(r[0])); } /* the 2 extra troops: a region */
    return true;
  }
  case K.place: {
    if (s.stage === 0) { const t = lit(s, STEP.from); if (!t.length) return false; yield* go(t[0]); }
    const p = via === 'pointer' && plaque(s, BR.half) >= 0 ? plaque(s, BR.half) : plaque(s, BR.count);
    return p >= 0 && (yield* go(p));
  }
  case K.attack:
  case K.blitz: {
    if (s.stage === 0) { const f = bestFrom(s); if (f < 0) return false; yield* go(f); }
    if (s.stage === 1) { const t = weakestTo(s); if (t < 0) return false; yield* go(t); }
    const p = want === K.blitz ? plaque(s, BR.blitz) : [BR.roll3, BR.roll2, BR.roll1].map((r) => plaque(s, r)).find((i) => i >= 0);
    return p !== undefined && p >= 0 && (yield* go(p));
  }
  case K.occupy: { const p = plaque(s, via === 'pad' ? BR.all : BR.count); return p >= 0 && (yield* go(p)); }
  case K.fortify: {
    if (s.phase !== PH.fortify) return false;
    if (s.stage === 0) { const f = lit(s, STEP.from); if (!f.length) return false; yield* go(f.sort((a, b) => s.tr[b] - s.tr[a])[0]); }
    if (s.stage === 1) { const t = lit(s, STEP.to); if (!t.length) return false; yield* go(t[0]); }
    const p = plaque(s, via === 'pad' ? BR.count : BR.all) >= 0 ? plaque(s, via === 'pad' ? BR.count : BR.all) : plaque(s, BR.count);
    return p >= 0 && (yield* go(p));
  }
  default: return false;
  }
}

/* THE MOVES BOT (A.bot 'moves'): three hot seats; at each choice a kind of move that still lacks a pad or a pointer play.
 * Its state lives in R (JSON), so a run that stops for a pointer play (A.policy: the policy op takes pads only) goes
 * on from R in the next call. A.once: play R.pending (a pointer play) and return. */
const PREFER_MOVES = [K.keep, K.trade, K.occupy, K.blitz, K.fortify, K.mode, K.attack, K.stop, K.end, K.place, K.setup];
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
function* playOne(R, want, via) {
  const before = st();
  const okWay = yield* playKind(want, via);
  const after = st();
  if (!okWay) {
    /* no way to that kind from here: take the table's suggestion with the pad to move on */
    R.failedAt[want] = after.decisions;
    if (after.decisions === before.decisions) yield* press('south', 8);
    return true;
  }
  const cnt = after[`${via}_kinds`][want];
  const fx = effect(want, before, after);
  const fresh = !R.used[via][want];
  R.used[via][want] = cnt;
  if (!note(R, cnt >= 1 && after.last_kind === want && fx,
    `${A.gpu}: ${KIND[want]} by ${via} for seat ${before.turn} (round ${before.round}): last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
  if (fresh && !A.control && R.shots < 26) { R.shots++; yield { shot: `${A.gpu}-${String(R.shots).padStart(2, '0')}-${KIND[want]}-${via}` }; }
  return true;
}
function* movesMain(R) {
  if (A.once) { const p = R.pending; R.pending = null; if (!(yield* playOne(R, p.want, p.via))) R.done = true; return; }
  for (; R.iter < A.maxMoves; R.iter++) {
    const s = st();
    if (s.winner >= 0 || s.turn < 0) break;
    if (KIND.slice(1).every((_, i) => i + 1 === K.capital || (R.used.pad[i + 1] && R.used.pointer[i + 1]))) break;
    const off = offered(s);
    if (plaque(s, BR.blitz) >= 0) R.blitzOffered++;
    /* a kind still missing an input, else what keeps the game moving */
    let want = PREFER_MOVES.find((kd) => off.has(kd) && R.failedAt[kd] !== s.decisions && (!R.used.pad[kd] || !R.used.pointer[kd]) && !(kd === K.stop && s.took === 0 && s.round < 1));
    if (want === K.keep && !(R.used.pad[K.trade] && R.used.pointer[K.trade]) && off.has(K.trade) && (R.used.pad[K.keep] || R.used.pointer[K.keep])) want = K.trade;
    if (!want || (want === K.end && off.has(K.fortify))) want = s.phase === PH.attack ? (s.took > 1 || s.round > 30 ? K.stop : K.blitz) : [...off][0];
    if (s.phase === PH.attack && want === K.attack && s.stage === 0 && !lit(s, STEP.from).length) want = K.stop;
    if (s.phase === PH.attack && (want === K.attack || want === K.blitz) && s.stage === 0 && !lit(s, STEP.from).length) want = K.stop;
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !R.used.pad[want] ? 'pad' : !R.used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) { R.pending = { want, via }; R.iter++; return; }
    if (!(yield* playOne(R, want, via))) { R.done = true; return; }
  }
  R.done = true;
}

/* THE GOAL LOAD (A.bot 'goal'): the goal by A.via, the starting troops by the suggestion, then a capital named by the
 * pad and by the pointer. R.stage says how far it got (it stops before a pointer play when A.policy; A.once plays
 * that one stage here and returns). */
function* goalMain(R) {
  for (;;) {
    const s = st();
    if (R.stage === 0) {
      if (A.via === 'pointer' && A.policy) return;
      if (yield* playKind(K.mode, A.via, { goal: 'capitals' })) {
        const a2 = st();
        if (note(R, effect(K.mode, s, a2) && a2.goal === 1, `${A.gpu}: the goal by ${A.via}: capitals`)) R.used[A.via][K.mode]++;
      }
      R.stage = 1;
      if (A.once) return;
    } else if (R.stage === 1) {
      for (let n = 0; n < 200 && st().phase === PH.setup; n++) yield* press('south', 6); /* (the suggestion: a starting troop) */
      R.stage = 2;
    } else if (R.stage === 2 || R.stage === 3) {
      const v = R.stage === 2 ? 'pad' : 'pointer';
      if (s.phase !== PH.capital) { R.stage = 4; continue; }
      if (v === 'pointer' && A.policy) return;
      const ok = yield* playKind(K.capital, v);
      const a2 = st();
      if (note(R, ok && effect(K.capital, s, a2) && a2[`${v}_kinds`][K.capital] >= 1, `${A.gpu}: a capital named by ${v} (seat ${s.turn})`)) R.used[v][K.capital]++;
      R.stage++;
      if (A.once) return;
    } else { R.done = true; return; }
  }
}

/* THE NEWCOMER (A.bot 'newcomer', tests/atlasmarch-newcomer.mjs): one pad against CPU Easy, from what the screen shows */
const PREFER_NEW = [K.mode, K.capital, K.keep, K.trade, K.occupy, K.blitz, K.attack, K.fortify, K.stop, K.end, K.place, K.setup];
function* newcomerMain(R) {
  const tried = new Set(), failedAt = {};
  yield* act([{ frames: 90 }]);
  if (st().help) yield* press('south', 20);
  let moves = 0, attacks = 0;
  for (let iter = 0; iter < 6000; iter++) {
    const s = st();
    if (s.winner >= 0) break;
    if (s.turn !== 0 || s.ntargets === 0) { yield* act([{ frames: 30 }]); continue; }
    const off = offered(s);
    let want = PREFER_NEW.find((kd) => off.has(kd) && !tried.has(kd) && failedAt[kd] !== s.decisions && !(kd === K.stop && s.took === 0) && !(kd === K.end && off.has(K.fortify)));
    if (s.phase === PH.attack && s.stage === 0) attacks++;
    /* a newcomer stops attacking after a while even when the suggestion would go on */
    if (!want && s.phase === PH.attack && s.stage === 0 && attacks > 12 && s.took > 0) want = K.stop;
    const before = s.decisions;
    let ok = false;
    if (want) ok = yield* playKind(want, 'pad', { goal: A.seats >= 3 ? 'capitals' : 'world' });
    if (want && !ok) failedAt[want] = st().decisions;
    if (!want || (!ok && st().decisions === before)) yield* press('south', 8);
    const a = st();
    if (a.decisions > before) {
      moves++;
      if (a.last_kind) tried.add(a.last_kind);
      if (a.phase !== PH.attack) attacks = 0;
    }
    R.moves = moves;
  }
}

function* main(A0, f, R) {
  F = f;
  if (A.bot === 'moves') { yield* movesMain(R); return; }
  if (A.bot === 'goal') { yield* goalMain(R); return; }
  yield* newcomerMain(R);
}

/* the bot's source: the constants, the rules helpers and the driver above, for romdev's sandbox */
export const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, PH = ${JSON.stringify(PH)}, STEP = ${JSON.stringify(STEP)}, BR = ${JSON.stringify(BR)};`,
  `const NT = ${NT}, CARD0 = ${CARD0}, BTN0 = ${BTN0};`,
  PAD_SRC,
  `const lit = ${lit}; const plaque = ${plaque};`,
  bestFrom, weakestTo, effect, offered,
  `let F = null; const st = ${st}; ${act} ${press} ${pressWay} ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${walk} ${choose} ${playKind}`,
  `const PREFER_MOVES = ${JSON.stringify(PREFER_MOVES)}; ${note} ${playOne} ${movesMain} ${goalMain}`,
  `const PREFER_NEW = ${JSON.stringify(PREFER_NEW)}; ${newcomerMain} ${main}`,
].join('\n');

/* every am.* field (the bot reads them all at each look) */
export const amFields = (h) => fieldNames(h, 'am.');
/* the canvas px (1280 wide) to the cart's pixels */
export const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;
const asState = (f) => { const o = {}; for (const [key, v] of Object.entries(f)) if (key.startsWith('am.')) o[key.slice(3)] = v; return o; };

/* a bot that may stop for pointer plays: in the policy op until it asks for one, that play here, then on again */
async function runWithPointer(h, args, fields, R, log) {
  let last = null;
  for (let leg = 0; leg < 400; leg++) {
    const r = await runBot(h, { src: BOT_SRC, args: { ...args, policy: true, R }, fields, maxFrames: 400000, shotDir: args.shotDir });
    log.calls = (log.calls || 0) + r.calls; R = r.result; last = r.fields;
    if (r.stopped && r.stopped.reason === 'maxFrames') throw new Error(`atlasmarch ${args.bot}: the policy run used its frame budget`);
    if (R.done || r.stopped.reason !== 'script') break;
    /* it stopped for a pointer play: that play here (a sequence a tap), then back to the policy op */
    const p = await runBot(h, { src: BOT_SRC, args: { ...args, policy: false, once: true, R }, fields, maxFrames: 20000, mode: 'local', shotDir: args.shotDir });
    log.calls += p.calls; R = p.result; last = p.fields;
    if (R.done) break;
  }
  return { R, fields: last };
}

async function drive(gpu, { control = false, maxMoves = 900 } = {}) {
  const h = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const used = { pad: new Array(13).fill(0), pointer: new Array(13).fill(0) };
  let blitzOffered = 0;
  const log = {};
  try {
    await h.command(`env ATLASMARCH_SEATS=h,h,h ATLASMARCH_SEED=5 ATLASMARCH_FAST=1${control ? ' ATLASMARCH_TEST_HIDE=blitz' : ''}`);
    const fields = await amFields(h);
    /* the card: 90 frames, then confirm when it shows (one sequence, its look) */
    let f = (await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 90 }], fields }, h.session)).fields;
    if (f['am.help']) f = (await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 2 }, { input: { ports: [{ south: true }] }, frames: 3 }, { input: { ports: [{}] }, frames: 15 }], fields }, h.session)).fields;
    let s = asState(f);
    check(s.help === 0 && s.phase === PH.mode, `${gpu}: the match is open, the card closed (phase ${s.phase})`);
    const R0 = { used, failedAt: {}, blitzOffered: 0, shots: 0, iter: 0, checks: [], pending: null };
    const { R, fields: last } = await runWithPointer(h, { bot: 'moves', gpu, control, maxMoves, k: kOf(h), shotDir: control ? null : OUT }, fields, R0, log);
    for (const [ok, msg] of R.checks) check(ok, msg);
    Object.assign(used, R.used); blitzOffered = R.blitzOffered;
    /* the truth: the cart's own counts of moves by the pad and by the pointer */
    s = asState(last);
    for (let kd = 1; kd <= 12; kd++) used.pad[kd] = Math.max(used.pad[kd], s.pad_kinds[kd] || 0), used.pointer[kd] = Math.max(used.pointer[kd], s.pointer_kinds[kd] || 0);
  } finally {
    await h.close();
  }
  /* the goal by the other input (capitals), on a load of its own; then the starting troops and the capitals, named by
   * the pad and by the pointer */
  if (!control) {
    const h2 = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}-moves-goal` });
    try {
      await h2.command('env ATLASMARCH_SEATS=h,h,h ATLASMARCH_SEED=6 ATLASMARCH_FAST=1 ATLASMARCH_HELP=0');
      const fields = await amFields(h2);
      const s = asState((await call('input', { op: 'sequence', steps: [{ input: { ports: [{}] }, frames: 90 }], fields }, h2.session)).fields);
      /* the tooltip: the pointer resting (no press) on a lit plaque shows its box at once, for that plaque */
      {
        const i = s.tkind.findIndex((v, t) => t >= BTN0 && v > 0);
        const k = kOf(h2), b0 = await h2.state();
        await call('input', { op: 'sequence', steps: [{ input: { ports: [{}], pointer: { x: Math.round(s.tpx[2 * i] * k), y: Math.round(s.tpx[2 * i + 1] * k), left: false } }, frames: 6 }] }, h2.session);
        const b1 = await h2.state();
        check(i >= 0 && b1['bk.tip_shown'] > b0['bk.tip_shown'] && b1['bk.tip_focus'] === 1024 + 102 + (i - BTN0) /* the plaque's HUD region (src/tips.c R_BTN0) */ && b1['bk.tip_pointer'] === 1,
          `${gpu}: the pointer resting on plaque ${i} shows its tooltip (shown ${b0['bk.tip_shown']} -> ${b1['bk.tip_shown']}, focus ${b1['bk.tip_focus']}, by the pointer ${b1['bk.tip_pointer']})`);
      }
      const via = used.pointer[K.mode] ? 'pad' : 'pointer';
      const R0 = { used: { pad: new Array(13).fill(0), pointer: new Array(13).fill(0) }, stage: 0, checks: [] };
      const { R } = await runWithPointer(h2, { bot: 'goal', gpu, via, k: kOf(h2) }, fields, R0, log);
      for (const [ok, msg] of R.checks) check(ok, msg);
      for (const v of ['pad', 'pointer']) for (let kd = 1; kd <= 12; kd++) used[v][kd] += R.used[v][kd];
    } finally {
      await h2.close();
    }
  }
  const missing = [];
  for (let kd = 1; kd <= 12; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
  if (control) check(!used.pad[K.blitz] && !used.pointer[K.blitz] && blitzOffered === 0 && used.pad[K.attack] + used.pointer[K.attack] > 0,
    `CONTROL ${gpu}: with rolling till it falls left off the table it is never played (pad ${used.pad[K.blitz]}, pointer ${used.pointer[K.blitz]}, offered ${blitzOffered}): caught`);
  else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
  console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
}

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
let OUT = '';
if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/atlasmarch-moves.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'atlasmarch-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2), outIdx = argv.indexOf('--out');
  OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/atlasmarch-moves');
  mkdirSync(OUT, { recursive: true });
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true, maxMoves: 260 });
  console.log(failed ? `${failed} failed` : 'atlasmarch moves: all passed');
  process.exit(failed ? 1 : 0);
}
