// Saltmark: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/saltmark-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/saltmark-moves]
//
// Two hot seats (both people, the free pad drives whoever is to move; seed 5, no pauses). At each choice the driver
// looks at what the table lights (sm.tkind) and picks a kind of move that still lacks a pad or a pointer play: end the
// turn, bring traders, place, push, pick up, set down, stop moving, claim, open an office, learn an ability, take a
// point, set a pushed trader down. Among targets of that kind it takes the one the table rates best (sm.tval). The pad
// walks the cursor there with the direction actions and confirms; the pointer taps the target (the cursor goes there),
// then taps it again. After each move the rules state must show it (a trader more on the board, the supply up, a
// phase begun or ended, an office or an ability more, a point more). Every kind must be played through each input.
// CONTROL that must fail: SALTMARK_TEST_HIDE=push (the rules allow pushing but the table never offers it): push is
// never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays it here (one input sequence a tap,
// its look in the same call) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';

const argv = process.argv.slice(2);
const MAIN = process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/saltmark-moves.mjs');
if (MAIN && !process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'saltmark-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/saltmark-moves');
if (MAIN) mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
export const KIND = ['', 'end', 'income', 'place', 'push', 'lift', 'drop', 'stop', 'claim', 'office', 'learn', 'point', 'bump'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = [K.learn, K.point, K.office, K.bump, K.claim, K.push, K.stop, K.drop, K.lift, K.end, K.income, K.place];
const PH = { act: 0, drop: 1, moveon: 2, reward: 3, bump: 4, over: 5 };

/* which target of a kind to take: the best rated */
export function pick(s, want) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  const ab = (s) => s.ab.slice(seat * 5, seat * 5 + 5).reduce((x, y) => x + y, 0);
  switch (want) {
  case K.end: return a.turn !== seat || a.round !== b.round;
  case K.income: return a.supply[seat] > b.supply[seat];
  case K.place: return a.board[seat] === b.board[seat] + 1 && a.supply[seat] === b.supply[seat] - 1;
  case K.push: return a.board[seat] === b.board[seat] + 1 && a.supply[seat] === b.supply[seat] - 2 && a.phase === PH.bump;
  case K.lift: return a.phase === PH.drop && a.board[seat] === b.board[seat] - 1;
  case K.drop: return a.board[seat] === b.board[seat] + 1 && a.phase !== PH.drop;
  case K.stop: return a.phase === PH.act || a.turn !== seat || a.round !== b.round;
  case K.claim: return a.phase === PH.reward;
  case K.office: return a.offices[seat] === b.offices[seat] + 1;
  case K.learn: return ab(a) === ab(b) + 1;
  case K.point: return a.points[seat] >= b.points[seat] + 1;
  case K.bump: return a.board[seat] === b.board[seat] + 1;
  default: return false;
  }
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('sm.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* tapAt(i, frames = 8) {
  const px = st().tpx;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
/* the pad: walk the cursor to target i with the direction actions, the way a person reads the screen: the way
 * (of eight: a diagonal is two directions held together) that points nearest the target first, the next nearest when
 * that one does not move the cursor (a hop back over ground already crossed is still a move) */
const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
function* pressWay(buttons, frames = 8) { yield* act(pressSteps(buttons, frames)); }
function* walk(i) {
  for (let n = 0; n < 60; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.tpx, c = s.cursor;
    const ang = Math.atan2(px[2 * i + 1] - px[2 * c + 1], px[2 * i] - px[2 * c]);
    const order = WAYS.map((w, k) => ({ w, d: Math.abs(((ang - (k * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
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

/* one move of `want` on `target` through `via`, checked against the rules */
function* playOne(R, want, target, via) {
  const s = st(), seat = s.turn, before = s;
  if (via === 'pad') {
    if (!note(R, yield* walk(target), `${A.gpu}: the pad walks the cursor to a ${KIND[want]} target (${target})`)) return false;
    yield* press('south', 6);
  } else {
    if (s.cursor !== target) yield* tapAt(target, 4);
    yield* tapAt(target, 6);
  }
  const after = st();
  const cnt = after[`${via}_kinds`][want];
  const fx = effect(want, before, after, seat);
  const fresh = !R.used[via][want];
  R.used[via][want] = cnt;
  if (!note(R, after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && fx,
    `${A.gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
  if (fresh && !A.control && R.shots < 24) { R.shots++; yield { shot: `${A.gpu}-${String(R.shots).padStart(2, '0')}-${KIND[want]}-${via}` }; if (A.policy) yield* act([{ frames: 1 }]); } /* (the policy op takes a shot with the next step: one frame, so a leg that ends here keeps it) */
  return true;
}

/* THE MOVES BOT (A.bot 'moves'): state in R (JSON); a pointer play stops the policy leg (R.pending), A.once plays it */
function* movesMain(R) {
  if (A.once) {
    const p = R.pending; R.pending = null;
    if (!(yield* playOne(R, p.want, p.target, 'pointer')) || allUsed(R)) R.done = true;
    return;
  }
  const used = R.used;
  for (; R.iter < 900; R.iter++) {
    const s = st();
    if (s.winner >= 0 || s.round > A.maxRound || s.turn < 0) break;
    const kinds = s.tkind;
    for (const kd of new Set(kinds)) if (kd) R.offered[kd]++;
    let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]) && !(kd === K.end && s.round < 3));
    /* placing builds toward claims: take the table's suggestion otherwise */
    if (!want || (want === K.end && kinds.includes(K.place))) want = kinds[s.cursor] || kinds.find((x) => x);
    if (want === K.point && kinds.includes(K.office) && !(used.pad[K.office] && used.pointer[K.office])) want = K.office;
    const target = want === kinds[s.cursor] && ![K.learn, K.office, K.point, K.claim].includes(want) ? s.cursor : pick(s, want);
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) { R.pending = { want, target }; R.iter++; return; }
    if (!(yield* playOne(R, want, target, via))) { R.done = true; return; }
    if (allUsed(R)) break;
  }
  R.done = true;
}

/* THE NEWCOMER (A.bot 'newcomer', tests/saltmark-newcomer.mjs): one pad against CPU Easy, from what the screen shows */
const PREFER_NEW = [K.learn, K.point, K.office, K.bump, K.claim, K.push, K.stop, K.drop, K.lift, K.income, K.place, K.end];
function* newcomerMain(R) {
  const tried = new Set();
  yield* act([{ frames: 90 }]);
  if (st().help) yield* press('south', 20);
  R.moves = 0; R.reached = 0;
  for (let iter = 0; iter < 3000; iter++) {
    const s = st();
    if (s.winner >= 0) break;
    if (s.turn !== 0 || s.ntargets === 0) { yield* act([{ frames: 30 }]); continue; }
    const kinds = s.tkind;
    let want = PREFER_NEW.find((kd) => kinds.includes(kd) && !tried.has(kd) && !(kd === K.end && s.round < 8));
    const target = want ? pick(s, want) : s.cursor;
    if (!want) want = kinds[target];
    /* (every reach is judged; a miss is reported, the reaches counted) */
    if (!(yield* walk(target))) { note(R, false, `${A.gpu}: the pad reaches the ${KIND[want]} target`); break; }
    R.reached++;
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
  `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, PH = ${JSON.stringify(PH)}, PREFER = ${JSON.stringify(PREFER)};`,
  PAD_SRC, pick, effect,
  `let F = null; const st = ${st}; ${act} ${press} ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${pressWay} ${walk} ${note} const allUsed = ${allUsed};`,
  playOne, movesMain, `const PREFER_NEW = ${JSON.stringify(PREFER_NEW)};`, newcomerMain, main,
].join('\n');
export const smFields = (h) => fieldNames(h, 'sm.');
const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;
const asState = (f) => { const o = {}; for (const [key, v] of Object.entries(f)) if (key.startsWith('sm.')) o[key.slice(3)] = v; return o; };

async function drive(gpu, { control = false, maxRound = 15 } = {}) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  try {
    await h.command(`env SALTMARK_SEATS=h,h SALTMARK_SEED=5 SALTMARK_FAST=1${control ? ' SALTMARK_TEST_HIDE=push' : ''}`);
    const fields = await smFields(h);
    const seq = async (steps) => asState((await call('input', { op: 'sequence', fields, steps: steps.map((x) => ({ input: { ports: x.ports || [{}] }, frames: x.frames })) }, h.session)).fields);
    /* 90 frames, then confirm when the card shows (one sequence each, its look) */
    let s = await seq([{ frames: 90 }]);
    if (s.help) s = await seq([{ frames: 2 }, { ports: [{ south: true }], frames: 3 }, { frames: 15 }]);
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    const R0 = { used: { pad: new Array(13).fill(0), pointer: new Array(13).fill(0) }, offered: new Array(13).fill(0), shots: 0, iter: 0, checks: [], pending: null };
    const { R, calls } = await runLegs(h, { src: BOT_SRC, args: { bot: 'moves', gpu, control, maxRound, k: kOf(h) }, fields, R: R0, shotDir: control ? null : OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = R.used, offered = R.offered;
    const missing = [];
    for (let kd = 1; kd <= 12; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.push] && !used.pointer[K.push] && offered[K.push] === 0 && used.pad[K.place] + used.pointer[K.place] > 0,
      `CONTROL ${gpu}: with push left off the table it is never played (pad ${used.pad[K.push]}, pointer ${used.pointer[K.push]}, offered ${offered[K.push]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')} (${calls} bot requests)`);
  } finally {
    await h.close();
  }
}

if (MAIN) {
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true, maxRound: 4 });
  console.log(failed ? `${failed} failed` : 'saltmark moves: all passed');
  process.exit(failed ? 1 : 0);
}
