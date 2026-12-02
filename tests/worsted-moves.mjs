// Worsted: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/worsted-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/worsted-moves]
//
// Three hot seats (all people, the free pad drives whoever is to move; no pauses; three players give the markets
// enough tiles that a sale can have a choice of market). At each choice the driver looks at
// what the table lights (wo.tkind) and picks a kind of move that still lacks a pad or a pointer play: build, a canal or
// railway, sell, develop, a loan, scout, pass, a card, done, a free develop. Among targets of that kind it takes the one
// the table rates best (wo.tval). The pad walks the cursor there with the direction actions and confirms; the pointer
// taps the target (the cursor goes there), then taps it again. After each move the rules state must show it (the card
// choice up after an action, a link more, a tile flipped, money 30 more, a card spent, the action closed). Every kind must be
// played through each input.
// CONTROL that must fail: WORSTED_TEST_HIDE=scout (the rules allow scouting but the table never offers it): scout is
// never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays it here (one input sequence a tap,
// its look in the same call) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';
import { K, PH } from './worsted-play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER && process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/worsted-moves.mjs')) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'worsted-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/worsted-moves');
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
export const KIND = ['', 'build', 'link', 'sell', 'develop', 'loan', 'scout', 'pass', 'card', 'stop', 'freedev', 'market'];
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const SEEDS = (process.env.WORSTED_MOVES_SEED || '21').split(',');
const PREFER = [K.freedev, K.market, K.sell, K.stop, K.scout, K.develop, K.loan, K.link, K.build, K.pass, K.card];

/* The places the bots read off the board (data/map.json: the same names the board shows). Until it has had a free
 * develop, a bot heads for Manchester, whose label says its barrel pays one: it lays the lines into Manchester and its
 * neighbours and builds there first, sells whenever it can, and sells to Manchester when the choice comes up. */
const MAP = JSON.parse(readFileSync(join(ROOT, 'games/worsted/data/map.json'), 'utf8'));
const PLACE = Object.fromEntries(MAP.places.map((p, i) => [p.name, i]));
const NEAR_AT = ['Manchester', 'Todmorden', 'Huddersfield', 'Halifax', 'Brighouse'].map((n) => PLACE[n]);
const NEAR = new Set(NEAR_AT);
export function towardDevelop(s, want) {
  const near = (t) => NEAR.has(s.tplace[2 * t]) || NEAR.has(s.tplace[2 * t + 1]);
  if (want === K.market) { const dv = s.tbonus.findIndex((b, t) => b === 1 && s.tkind[t] === K.market); return dv; }
  if (want === K.link || want === K.build) {
    let best = -1;
    for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && near(t) && (best < 0 || s.tval[t] > s.tval[best])) best = t;
    return best;
  }
  return -1;
}
/* which target of a kind to take: the best rated */
export function pick(s, want) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  switch (want) {
  case K.build: return a.phase === PH.card && a.tiles[seat] >= b.tiles[seat];
  case K.link: return a.links[seat] === b.links[seat] + 1;
  case K.sell: return a.flipped[seat] > b.flipped[seat] || a.phase === PH.sellm || a.era !== b.era; /* (its beer may flip a brewery of yours too) */
  case K.market: return a.flipped[seat] > b.flipped[seat] || a.era !== b.era;
  case K.develop: return b.phase === PH.act ? a.phase === PH.card : a.phase !== PH.dev2 || a.turn !== seat;
  case K.loan: return a.money[seat] === b.money[seat] + 30 && a.phase === PH.card;
  case K.scout:
  case K.pass: return a.phase === PH.card;
  case K.card: return a.hand[seat] < b.hand[seat] || a.turn !== seat || a.phase !== PH.card;
  case K.stop: return a.phase !== b.phase || a.turn !== seat;
  case K.freedev: return a.phase !== PH.bonus;
  default: return false;
  }
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('wo.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* tapAt(i, frames = 8) {
  const px = st().tpx;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
/* the pad: walk the cursor to target i with the direction actions, the way a person reads the screen: the way (of
 * eight: a diagonal is two directions held together) that points nearest the target first, the next nearest when that
 * one does not move the cursor */
const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
function* pressWay(buttons, frames = 8) { yield* act(pressSteps(buttons, frames)); }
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
    `${A.gpu}: ${KIND[want]} by ${via} for seat ${seat} (era ${before.era} round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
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
  for (; R.iter < 1400; R.iter++) {
    const s = st(), iter = R.iter;
    if (s.winner >= 0 || s.turn < 0) break;
    if (A.control && s.era > 0) break;
    const kinds = s.tkind;
    for (const kd of new Set(kinds)) if (kd) R.offered[kd]++;
    let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]));
    /* a loan or a pass only now and then: the table's suggestion otherwise */
    if (!want || ((want === K.loan || want === K.pass) && iter % 5)) want = kinds[s.cursor] || kinds.find((x) => x);
    let target = want === kinds[s.cursor] ? s.cursor : pick(s, want);
    if (!used.pad[K.freedev] || !used.pointer[K.freedev]) { const tw = towardDevelop(s, want); if (tw >= 0) target = tw; }
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) { R.pending = { want, target }; R.iter++; return; }
    if (!(yield* playOne(R, want, target, via))) { R.done = true; return; }
    if (allUsed(R)) break;
  }
  R.done = true;
}

/* THE NEWCOMER (A.bot 'newcomer', tests/worsted-newcomer.mjs): one pad against CPU Easy, from what the screen shows */
const PREFER_NEW = [K.freedev, K.market, K.sell, K.stop, K.develop, K.scout, K.link, K.build, K.loan, K.pass, K.card];
function* newcomerMain(R) {
  const tried = new Set();
  yield* act([{ frames: 90 }]);
  if (st().help) yield* press('south', 20);
  R.moves = 0; R.reached = 0;
  for (let iter = 0; iter < 4000; iter++) {
    const s = st();
    if (s.winner >= 0) break;
    if (s.turn !== 0 || s.ntargets === 0) { yield* act([{ frames: 30 }]); continue; }
    const kinds = s.tkind;
    /* a kind not yet played when lit (a loan or a pass only late in the canal era, where a newcomer would try them) */
    let want = PREFER_NEW.find((kd) => kinds.includes(kd) && !tried.has(kd) && !((kd === K.loan || kd === K.pass) && s.round < 6 && s.era === 0));
    let target = want ? pick(s, want) : s.cursor;
    /* curious about the free develop Manchester's label promises: lines and buildings toward it first */
    if (!tried.has(K.freedev)) {
      const tw = towardDevelop(s, want);
      if (tw >= 0) target = tw;
      else if (!want || want === K.card) { const tl = towardDevelop(s, K.link), tb = towardDevelop(s, K.build); if (tl >= 0 || tb >= 0) target = tl >= 0 ? tl : tb, want = kinds[target]; }
    }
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
  `const NEAR = new Set(${JSON.stringify(NEAR_AT)});`,
  PAD_SRC,
  towardDevelop, pick, effect,
  `let F = null; const st = ${st}; ${act} ${press} ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${pressWay} ${walk} ${note} const allUsed = ${allUsed};`,
  playOne, movesMain, `const PREFER_NEW = ${JSON.stringify(PREFER_NEW)};`, newcomerMain, main,
].join('\n');
/* every wo.* field (the bot reads them all at each look) */
export const woFields = (h) => fieldNames(h, 'wo.');
const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;
const asState = (f) => { const o = {}; for (const [key, v] of Object.entries(f)) if (key.startsWith('wo.')) o[key.slice(3)] = v; return o; };

async function drive(gpu, { control = false, seed = SEEDS[0] } = {}) {
  const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  if (!control) mkdirSync(OUT, { recursive: true });
  try {
    await h.command(`env WORSTED_SEATS=h,h,h WORSTED_SEED=${seed} WORSTED_FAST=1${control ? ' WORSTED_TEST_HIDE=scout' : ''}`);
    const fields = await woFields(h);
    const seq = async (steps) => asState((await call('input', { op: 'sequence', fields, steps: steps.map((x) => ({ input: { ports: x.ports || [{}] }, frames: x.frames })) }, h.session)).fields);
    /* 90 frames, then confirm when the card shows (one sequence each, its look) */
    let s = await seq([{ frames: 90 }]);
    if (s.help) s = await seq([{ frames: 2 }, { ports: [{ south: true }], frames: 3 }, { frames: 15 }]);
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    const R0 = { used: { pad: new Array(12).fill(0), pointer: new Array(12).fill(0) }, offered: new Array(12).fill(0), shots: 0, iter: 0, checks: [], pending: null };
    const { R, calls } = await runLegs(h, { src: BOT_SRC, args: { bot: 'moves', gpu, control, k: kOf(h) }, fields, R: R0, shotDir: control ? null : OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = R.used, offered = R.offered;
    const missing = [];
    for (let kd = 1; kd <= 11; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.scout] && !used.pointer[K.scout] && offered[K.scout] === 0 && used.pad[K.build] + used.pointer[K.build] > 0,
      `CONTROL ${gpu}: with scout left off the table it is never played (pad ${used.pad[K.scout]}, pointer ${used.pointer[K.scout]}, offered ${offered[K.scout]}): caught`);
    else check(missing.length === 0, `${gpu} seed ${seed}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')} (${calls} bot requests)`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/worsted-moves.mjs')) {
  if (SEEDS.length > 1) { for (const seed of SEEDS) await drive(gpusArg(process.argv)[0], { seed }); process.exit(0); } /* (a seed search) */
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true });
  console.log(failed ? `${failed} failed` : 'worsted moves: all passed');
  process.exit(failed ? 1 : 0);
}
