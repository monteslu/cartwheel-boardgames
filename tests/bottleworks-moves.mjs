// Bottleworks: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/bottleworks-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/bottleworks-moves]
//
// Three hot seats (all people, the free pad drives whoever is to move; seed 5, no pauses). At each choice the driver
// looks at what the table lights (bw.tkind) and picks a kind of move that still lacks a pad or a pointer play: pick an
// order tile, bid, drop out, leave crew on the last tile, bring a column's tile to market, add no more, buy, set a tile
// in a bay, keep it for later, set a kept tile, tear one down, done building, hire temps, choose a shift. Among targets
// of that kind it takes the one the table rates best (bw.tval). The pad walks the cursor there with the direction
// actions and confirms; the pointer taps the target (the cursor goes there), then taps it again. After each move the
// rules state must show it (the phase moved on, a tile more in the market, a tile more in a bay or kept, one fewer,
// the turn passed). Every kind must be played through each input. CONTROL that must fail:
// BOTTLEWORKS_TEST_HIDE=keep (the rules allow keeping a tile but the table never offers it): keep is never played.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays it here (one input sequence a tap,
// its look in the same call) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { tipHover } from './lib/tiphover.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';

export const KIND = ['', 'pick', 'bid', 'pass', 'pledge', 'column', 'enough', 'buy', 'place', 'keep', 'setkept', 'tear', 'done', 'hire', 'run'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const PH = { setup: 0, draw: 1, pick: 2, bid: 3, pledge: 4, market: 5, extra: 6, build: 7, place: 8, hire: 9, run: 10, power: 11, over: 12 };
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
export const PREFER = [K.setkept, K.keep, K.enough, K.pledge, K.tear, K.pass, K.bid, K.hire, K.pick, K.run, K.done, K.place, K.buy, K.column];

/* which target of a kind to take: the best rated */
export function pick(s, want) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  const moved = a.turn !== seat || a.phase !== b.phase || a.round !== b.round;
  switch (want) {
  case K.pick: return a.phase !== PH.pick || a.turn !== seat; /* (a forced opening bid and a computer reply may follow at once) */
  case K.bid:
  case K.pass: return a.turn !== seat || a.phase !== PH.bid || a.decisions >= b.decisions + 2; /* (a raise may come straight back) */
  case K.pledge: return a.phase !== PH.pledge;
  case K.column: return a.nmarket > b.nmarket || a.phase !== b.phase; /* (a computer player may bring more right after) */
  case K.enough: return a.phase !== PH.extra || a.round !== b.round; /* (a computer player may build right after) */
  case K.buy: return a.cash[seat] <= b.cash[seat] && (a.phase === PH.place || a.placed[seat] === b.placed[seat] + 1 || a.kept[seat] === b.kept[seat] + 1); /* (one bay and no room to keep: it goes in by itself) */
  case K.place: return a.placed[seat] === b.placed[seat] + 1;
  case K.keep: return a.kept[seat] === b.kept[seat] + 1;
  case K.setkept: return a.kept[seat] === b.kept[seat] - 1 && (a.phase === PH.place || a.placed[seat] === b.placed[seat] + 1);
  case K.tear: return a.placed[seat] === b.placed[seat] - 1;
  case K.done:
  case K.hire:
  case K.run: return moved;
  default: return false;
  }
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('bw.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* tapAt(i, frames = 8) {
  const px = st().tpx;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
/* the pad: walk the cursor to target i the way a person reads the screen: the way (of eight) that points nearest the
 * target first, the next nearest when that one does not move the cursor */
const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
function* pressWay(buttons, frames = 8) { yield* act(pressSteps(buttons, frames)); }
function* walk(i) {
  for (let n = 0; n < 60; n++) {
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
const allUsed = (R) => KIND.slice(1).every((_, i) => R.used.pad[i + 1] && R.used.pointer[i + 1]);

/* one move of kind `want` through `via`: returns [ok, after, why] */
function* playKind(s, want, via, chosen = -1) {
  const target = chosen >= 0 ? chosen : want === s.tkind[s.cursor] ? s.cursor : pick(s, want);
  if (via === 'pad') {
    if (!(yield* walk(target))) return [false, s, `the pad could not walk to target ${target}`];
    yield* press('south', 6);
  } else {
    if (s.cursor !== target) yield* tapAt(target, 4);
    yield* tapAt(target, 6);
  }
  return [true, st(), ''];
}
function* playOne(R, want, via) {
  const s = st(), seat = s.turn;
  const [walked, after, why] = yield* playKind(s, want, via);
  if (!note(R, walked, `${A.gpu}: ${KIND[want]} by ${via}: ${why || 'reached'}`)) return false;
  const cnt = after[`${via}_kinds`][want];
  const fx = effect(want, s, after, seat);
  const fresh = !R.used[via][want];
  R.used[via][want] = cnt;
  if (!note(R, after.decisions === s.decisions + 1 && after.last_kind === want && cnt >= 1 && fx,
    `${A.gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${s.round}): decisions ${s.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
  if (fresh && !A.control && R.shots < 30 && A.shots) { R.shots++; yield { shot: `${A.gpu}-${String(R.shots).padStart(2, '0')}-${KIND[want]}-${via}` }; if (A.policy) yield* act([{ frames: 1 }]); } /* (the policy op takes a shot with the next step: one frame, so a leg that ends here keeps it) */
  return true;
}

/* THE MOVES BOT (A.bot 'moves'): state in R (JSON); a pointer play stops the policy leg (R.pending), A.once plays it */
function* movesMain(R) {
  if (A.once) {
    const p = R.pending; R.pending = null;
    if (!(yield* playOne(R, p.want, 'pointer')) || allUsed(R)) R.done = true;
    return;
  }
  const used = R.used;
  for (; R.iter < 1500; R.iter++) {
    const s = st();
    if (s.winner >= 0 || s.round > A.maxRounds || s.turn < 0) break;
    const seat = s.turn, kinds = s.tkind;
    for (const kd of new Set(kinds)) if (kd) R.offered[kd]++;
    let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]));
    /* building: buy and place what the table suggests before ending, so the works grow and tiles are kept */
    if (!want || (want === K.done && kinds.includes(K.buy) && s.round < 3)) want = kinds[s.cursor] || kinds.find((x) => x);
    if (want === K.tear && s.placed[seat] <= 4) want = kinds[s.cursor] || want; /* (never strip a works bare) */
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) { R.pending = { want }; R.iter++; return; }
    if (!(yield* playOne(R, want, via))) { R.done = true; return; }
    if (allUsed(R)) break;
  }
  R.done = true;
}

/* THE NEWCOMER (A.bot 'newcomer', tests/bottleworks-newcomer.mjs): one pad against two Easy computer players */
function* newcomerMain(R) {
  const used = new Array(KIND.length).fill(0);
  yield* act([{ frames: 60 }]);
  if (st().help) yield* press('south', 20);
  R.help = st().help;
  R.reached = 0;
  for (let iter = 0; iter < 3000; iter++) {
    const s = st();
    if (s.winner >= 0) break;
    if (s.turn !== 0) { yield* act([{ frames: 20 }]); continue; }
    const kinds = s.tkind;
    let want = PREFER.find((kd) => kinds.includes(kd) && !used[kd]);
    if (!used[K.enough] && used[K.pass] && kinds.includes(K.bid) && want === K.pass) want = K.bid;
    if (want === K.tear && s.placed[0] <= 5) want = undefined; /* (a newcomer does not strip its works) */
    if (want === K.done && kinds.includes(K.buy) && !used[K.buy]) want = K.buy;
    if (!want) want = kinds[s.cursor] || kinds.find((x) => x);
    /* to be last in line once (the only seat that may add more to the market), go for the highest order tile: the
     * right-most tile on the rack and the biggest bid plate */
    let chosen = -1;
    if (!used[K.enough] && (want === K.pick || want === K.bid)) for (let t = 0; t < kinds.length; t++) if (kinds[t] === want) chosen = t;
    /* then the lowest tile, so next round another seat picks first and opens bidding the newcomer may drop out of */
    else if (!used[K.pass] && want === K.pick) chosen = kinds.indexOf(K.pick);
    const [walked, after, why] = yield* playKind(s, want, 'pad', chosen);
    /* (every reach and every move is judged; a miss is reported, the rest counted) */
    if (!walked) { note(R, false, `${A.gpu}: the pad reaches a lit ${KIND[want]} (${why})`); break; }
    R.reached++;
    const fx = effect(want, s, after, 0);
    if (!(after.decisions > s.decisions && fx)) { note(R, false, `${A.gpu}: ${KIND[want]} by pad in round ${s.round}: NOT as expected`); break; }
    used[want]++;
  }
  R.used = used;
}

function* main(A0, f, R) {
  F = f;
  if (A.bot === 'moves') { yield* movesMain(R); return; }
  yield* newcomerMain(R);
}

/* the bot's source: the constants, the rules helpers and the driver above, for romdev's sandbox */
export const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, PH = ${JSON.stringify(PH)}, PREFER = ${JSON.stringify(PREFER)};`,
  PAD_SRC, pick, effect,
  `let F = null; const st = ${st}; ${act} ${press} ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${pressWay} ${walk} ${note} const allUsed = ${allUsed};`,
  playKind, playOne, movesMain, newcomerMain, main,
].join('\n');
export const bwFields = (h) => fieldNames(h, 'bw.');
const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;
const asState = (f) => { const o = {}; for (const [key, v] of Object.entries(f)) if (key.startsWith('bw.')) o[key.slice(3)] = v; return o; };

async function drive(gpu, OUT, check, { control = false, maxRounds = 5 } = {}) {
  const h = await openCart('bottleworks', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  try {
    await h.command(`env BOTTLEWORKS_SEATS=h,h,h BOTTLEWORKS_SEED=5 BOTTLEWORKS_FAST=1${control ? ' BOTTLEWORKS_TEST_HIDE=keep' : ''}`);
    const fields = await bwFields(h);
    const seq = async (steps) => asState((await call('input', { op: 'sequence', fields, steps: steps.map((x) => ({ input: { ports: x.ports || [{}] }, frames: x.frames })) }, h.session)).fields);
    /* 90 frames, then confirm when the card shows (one sequence each, its look) */
    let s = await seq([{ frames: 90 }]);
    if (s.help) s = await seq([{ frames: 2 }, { ports: [{ south: true }], frames: 3 }, { frames: 15 }]);
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    await tipHover(h, check, `${gpu}: the middle seat's panel`, 0.5, 0.079);
    const R0 = { used: { pad: new Array(KIND.length).fill(0), pointer: new Array(KIND.length).fill(0) }, offered: new Array(KIND.length).fill(0), shots: 0, iter: 0, checks: [], pending: null };
    const { R, calls } = await runLegs(h, { src: BOT_SRC, args: { bot: 'moves', gpu, control, maxRounds, k: kOf(h), shots: !!OUT }, fields, R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = R.used, offered = R.offered;
    const missing = [];
    for (let kd = 1; kd < KIND.length; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.keep] && !used.pointer[K.keep] && offered[K.keep] === 0 && used.pad[K.place] + used.pointer[K.place] > 0,
      `CONTROL ${gpu}: with keep left off the table it is never played (pad ${used.pad[K.keep]}, pointer ${used.pointer[K.keep]}, offered ${offered[K.keep]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')} (${calls} bot requests)`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/bottleworks-moves.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'bottleworks-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2);
  const outIdx = argv.indexOf('--out');
  const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/bottleworks-moves');
  mkdirSync(OUT, { recursive: true });
  let failed = 0;
  const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
  for (const gpu of gpusArg(process.argv)) await drive(gpu, OUT, check);
  await drive(gpusArg(process.argv)[0], null, check, { control: true, maxRounds: 2 });
  console.log(failed ? `${failed} failed` : 'bottleworks moves: all passed');
  process.exit(failed ? 1 : 0);
}
