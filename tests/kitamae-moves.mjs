// Kitamae: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/kitamae-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/kitamae-moves]
//
// Two hot seats (both people, the free pad drives whoever is to move; seed 5, no pauses). At each choice the driver
// looks at what the table lights (ki.tkind) and picks a kind of move that still lacks a pad or a pointer play: play a
// card, pick up a traveller, move it, start building, build, end the turn, a province's goods, take coins, buy a good,
// sell a good, copy a pile, buy a card, hire. When a card must be played it picks one whose action reaches a kind still
// missing (ki.ttype names each hand card's kind). Among targets of a kind it takes the one the table rates best
// (ki.tval). The pad walks the cursor there with the direction actions and confirms; the pointer taps the target (the
// cursor goes there), then taps it again. After each move the rules state must show it (a hand card gone, a traveller
// lifted or moved, a house more, the turn passed, goods or coins changed, a card more in the hand, a traveller more on
// the map). Every kind must be played through each input.
// CONTROL that must fail: KITAMAE_TEST_HIDE=copy (the rules allow an Envoy's copy but the table never offers it): copy
// is never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays it here (one input sequence a tap,
// its look in the same call) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';

const argv = process.argv.slice(2);
const MAIN = process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/kitamae-moves.mjs');
if (MAIN && !process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'kitamae-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/kitamae-moves');
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
export const KIND = ['', 'play', 'lift', 'drop', 'buildnow', 'build', 'done', 'prod', 'coins', 'buy', 'sell', 'copy', 'card', 'hire'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const PH = { setup: 0, play: 1, move: 2, drop: 3, build: 4, steward: 5, trade: 6, envoy: 7, buycard: 8, hire: 9, settler: 10, over: 11 };
/* card kinds (rules.h) and the moves their actions offer */
export const CT = { builder: 0, steward: 1, merchant: 2, envoy: 3, broker: 4, agent: 5, magistrate: 6, settler: 7 };
export const LEADS = { 0: [K.lift, K.drop, K.buildnow, K.build], 1: [K.prod, K.coins], 2: [K.buy, K.sell], 3: [K.copy], 4: [K.card], 5: [K.card], 6: [K.hire], 7: [K.hire, K.coins] };

export function pick(s, want, filter = () => true) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && filter(t) && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
const sum = (a) => a.reduce((x, y) => x + y, 0);
const goodsOf = (s, seat) => sum(s.goods.slice(seat * 5, seat * 5 + 5));
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  const passed = a.turn !== seat;
  switch (want) {
  case K.play: return a.decisions === b.decisions + 1 && (a.hand[seat] !== b.hand[seat] || passed || a.phase !== PH.play);
  case K.lift: return a.phase === PH.drop && a.lifted >= 0;
  case K.drop: return a.lifted < 0 && (a.mp < b.mp || passed || a.phase !== PH.move);
  case K.buildnow: return a.phase !== PH.move;
  case K.build: return a.houses[seat] === b.houses[seat] + 1;
  case K.done: return passed;
  case K.prod: return passed && goodsOf(a, seat) >= goodsOf(b, seat);
  case K.coins: return passed && a.money[seat] >= b.money[seat];
  case K.buy: return a.money[seat] < b.money[seat] && goodsOf(a, seat) === goodsOf(b, seat) + 1;
  case K.sell: return a.money[seat] > b.money[seat] && goodsOf(a, seat) === goodsOf(b, seat) - 1;
  case K.copy: return b.phase === PH.envoy && a.phase !== PH.envoy;
  case K.card: return a.hand[seat] === b.hand[seat] + 1;
  case K.hire: return a.board[seat] === b.board[seat] + 1;
  default: return false;
  }
}

/* the kind to play now: the rarest still missing on `need` (a Set), else the table's suggestion */
const RARE = [K.copy, K.build, K.hire, K.card, K.sell, K.buy, K.coins, K.prod, K.drop, K.lift, K.buildnow, K.done, K.play];
export function choose(s, need) {
  const kinds = s.tkind;
  if (s.phase === PH.play) {
    /* a card whose action reaches a missing kind, the rarest first */
    for (const kd of RARE) {
      if (!need.has(kd) || kd === K.play) continue;
      const t = pick(s, K.play, (i) => (LEADS[s.ttype[i]] || []).includes(kd));
      if (t >= 0) return { want: K.play, target: t };
    }
    return { want: K.play, target: kinds[s.cursor] === K.play ? s.cursor : pick(s, K.play) };
  }
  /* still to build: use every step first, so the travellers stand next to as many towns as they can */
  if (need.has(K.build) && s.phase === PH.move && kinds.includes(K.lift)) return { want: K.lift, target: pick(s, K.lift) };
  for (const kd of RARE) if (kinds.includes(kd) && need.has(kd) && !(kd === K.done && kinds.some((x) => x && x !== K.done && need.has(x)))) return { want: kd, target: pick(s, kd) };
  return { want: kinds[s.cursor], target: s.cursor };
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('ki.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* pressWay(buttons, frames = 7) { yield* act(pressSteps(buttons, frames)); }
/* the pointer: press on target i's screen spot for 2 frames, release, then `frames` more (canvas px * A.k) */
function* tapAt(i, frames = 8) {
  const px = st().tpx;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
/* the pad: walk the cursor to target i, the way (of eight) pointing nearest the target first */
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
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }

/* one move of `want` on `target` through `via`, checked against the rules */
function* playOne(R, want, target, via) {
  const s = st(), seat = s.turn, before = s;
  if (via === 'pad') {
    if (!note(R, yield* walk(target), `${A.gpu}: the pad walks the cursor to a ${KIND[want]} target (${target})`)) return false;
    yield* press('south', 8);
  } else {
    if (s.cursor !== target) yield* tapAt(target, 4);
    yield* tapAt(target, 8);
  }
  const after = st();
  const cnt = after[`${via}_kinds`][want];
  const fx = effect(want, before, after, seat);
  const fresh = !R.used[via][want];
  R.used[via][want] = cnt;
  if (!note(R, after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && fx,
    `${A.gpu}: ${KIND[want]} by ${via} for seat ${seat} (turn ${before.turns}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
  if (fresh && !A.control && R.shots < 26) { R.shots++; yield { shot: `${A.gpu}-${String(R.shots).padStart(2, '0')}-${KIND[want]}-${via}` }; if (A.policy) yield* act([{ frames: 1 }]); } /* (the policy op takes a shot with the next step: one frame, so a leg that ends here keeps it) */
  return true;
}

/* THE MOVES BOT (A.bot 'moves'): state in R (JSON), so a run that stops for a pointer play (A.policy) goes on from R in
 * the next call; A.once plays R.pending (a pointer play) and returns */
function* movesMain(R) {
  if (A.once) {
    const p = R.pending; R.pending = null;
    if (!(yield* playOne(R, p.want, p.target, p.via))) { R.done = true; return; }
    if (KIND.slice(1).every((_, i) => R.used.pad[i + 1] && R.used.pointer[i + 1])) R.done = true;
    return;
  }
  for (; R.iter < 2500; R.iter++) {
    const s = st();
    if (s.winner >= 0 || s.turns > A.maxTurns || s.turn < 0) break;
    for (const kd of new Set(s.tkind)) if (kd) R.offered[kd]++;
    const need = new Set(KIND.map((_, i) => i).filter((i) => i && (!R.used.pad[i] || !R.used.pointer[i])));
    const { want, target } = choose(s, need);
    if (target < 0) { if (!A.control) note(R, false, `${A.gpu}: no target for ${KIND[want]}`); break; } /* (the control's Envoy can be left with nothing lit) */
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !R.used.pad[want] ? 'pad' : !R.used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) { R.pending = { want, target, via }; R.iter++; return; }
    if (!(yield* playOne(R, want, target, via))) { R.done = true; return; }
    if (KIND.slice(1).every((_, i) => R.used.pad[i + 1] && R.used.pointer[i + 1])) break;
  }
  R.done = true;
}

/* THE NEWCOMER (A.bot 'newcomer', tests/kitamae-newcomer.mjs): one pad against CPU Easy, from what the screen shows */
function* newcomerMain(R) {
  const tried = new Set();
  yield* act([{ frames: 120 }]);
  if (st().help) yield* press('south', 20);
  R.moves = 0;
  for (let iter = 0; iter < A.iters; iter++) {
    const s = st();
    if (s.winner >= 0) break;
    if (s.turn !== 0 || s.ntargets === 0) { yield* act([{ frames: 30 }]); continue; }
    const need = new Set(KIND.map((_, i) => i).filter((i) => i && !tried.has(i)));
    const { want, target } = choose(s, need);
    /* (every reach is judged; a miss is reported, the reaches counted) */
    if (!(target >= 0 && (yield* walk(target)))) { note(R, false, `${A.gpu}: the pad reaches the ${KIND[want]} target`); break; }
    R.reached = (R.reached || 0) + 1;
    yield* press('south', 6);
    const a = st();
    if (a.decisions > s.decisions) tried.add(want), R.moves++;
  }
}

function* main(A0, f, R) {
  F = f;
  if (A.bot === 'moves') { yield* movesMain(R); return; }
  yield* newcomerMain(R);
}

/* the bot's source: the constants, the rules helpers and the driver above, for romdev's sandbox */
export const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, PH = ${JSON.stringify(PH)}, LEADS = ${JSON.stringify(LEADS)};`,
  PAD_SRC,
  `const sum = ${sum}; const goodsOf = ${goodsOf}; const RARE = ${JSON.stringify(RARE)};`,
  pick, effect, choose,
  `let F = null; const st = ${st}; ${act} ${press} ${pressWay} ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${walk} ${note}`,
  playOne, movesMain, newcomerMain, main,
].join('\n');

/* every ki.* field (the bot reads them all at each look) */
export const kiFields = (h) => fieldNames(h, 'ki.');
/* the canvas px (1280 wide) to the cart's pixels */
export const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;
const asState = (f) => { const o = {}; for (const [key, v] of Object.entries(f)) if (key.startsWith('ki.')) o[key.slice(3)] = v; return o; };
const seqLook = async (h, fields, steps) => asState((await call('input', { op: 'sequence', fields, steps: steps.map((s) => ({ input: { ports: s.ports || [{}] }, frames: s.frames })) }, h.session)).fields);

async function drive(gpu, { control = false, maxTurns = 160 } = {}) {
  const h = await openCart('kitamae', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  if (!control) mkdirSync(OUT, { recursive: true });
  try {
    await h.command(`env KITAMAE_SEATS=h,h KITAMAE_SEED=5 KITAMAE_FAST=1${control ? ' KITAMAE_TEST_HIDE=copy' : ''}`);
    const fields = await kiFields(h);
    /* 120 frames, then confirm when the card shows (one sequence each, its look) */
    let s = await seqLook(h, fields, [{ frames: 120 }]);
    if (s.help) s = await seqLook(h, fields, [{ frames: 2 }, { ports: [{ south: true }], frames: 3 }, { frames: 15 }]);
    check(s.help === 0 && s.phase === PH.play, `${gpu}: the match is open, the card closed (phase ${s.phase})`);
    const used = { pad: new Array(KIND.length).fill(0), pointer: new Array(KIND.length).fill(0) };
    const R0 = { used, offered: new Array(KIND.length).fill(0), shots: 0, iter: 0, checks: [], pending: null };
    const { R, calls } = await runLegs(h, { src: BOT_SRC, args: { bot: 'moves', gpu, control, maxTurns, k: kOf(h) }, fields, R: R0, shotDir: control ? null : OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const u = R.used;
    const missing = [];
    for (let kd = 1; kd < KIND.length; kd++) for (const via of ['pad', 'pointer']) if (!u[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!u.pad[K.copy] && !u.pointer[K.copy] && R.offered[K.copy] === 0 && u.pad[K.play] + u.pointer[K.play] > 0,
      `CONTROL ${gpu}: with copy left off the table it is never played (pad ${u.pad[K.copy]}, pointer ${u.pointer[K.copy]}, offered ${R.offered[K.copy]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${u.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${u.pointer[i + 1]}`).join(', ')} (${calls} bot requests)`);
  } finally {
    await h.close();
  }
}

if (MAIN) {
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true, maxTurns: 30 });
  console.log(failed ? `${failed} failed` : 'kitamae moves: all passed');
  process.exit(failed ? 1 : 0);
}
