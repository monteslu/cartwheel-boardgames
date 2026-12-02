// Ochre Row: every kind of move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/ochrerow-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/ochrerow-moves]
//
// Two hot seats (both people; the free pad drives whoever is to move; seed 5). At each decision the driver reads what
// the table lights (or.active, or.kind: the kind of move choosing a target starts) and picks a kind that still lacks a
// pad or a pointer play: gather, refine, swap, take the free card, take a card further along (paying cubes), claim a
// commission, rest, put a cube back past ten, and take a put-back back. The pad walks the cursor there with the
// direction buttons and accepts; the pointer taps the target (the cursor goes there) and taps it again. A refine then
// raises a cube and finishes on Refine, a swap asks for Once more when it can and finishes on Swap, a paid take picks
// cubes in the chest until Take card. After each move the rules state must show it (pigments added, raised or
// swapped, a card more in hand, a commission more, the played pile back in hand, a cube fewer). Every kind must be
// played through each input.
// CONTROL that must fail: OCHREROW_TEST_HIDE=refine (the rules allow refining but the table never offers it): refine
// is never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays it here (one input sequence a tap,
// its look in the same call) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';
import { looker } from './lib/seqlook.mjs';

export const TG = { COMM: 0, ROW: 5, HAND: 11, GOOD: 35, REST: 39, OK: 40, ALT: 41, ALT2: 42 };
export const MV = { gather: 1, refine: 2, swap: 3, take: 4, claim: 5, rest: 6, drop: 7 };
/* the kinds this test counts: take split into the free card and a paid one; undo a put-back taken back */
export const KINDS = ['gather', 'refine', 'swap', 'free', 'paid', 'claim', 'rest', 'drop', 'undo'];

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => {
  const o = {};
  for (const key in F) if (key.startsWith('or.')) o[key.slice(3)] = F[key];
  o.list = o.active.slice(0, o.active_n);
  return o;
};
function* act(steps) { F = yield { steps }; }
function* pressWay(buttons, frames = 8) { yield* act(pressSteps(buttons, frames)); }
function* press(button, frames = 8) { yield* pressWay([button], frames); }
const xy = (s, target) => { const i = s.list.indexOf(target); return i < 0 ? null : [s.active_xy[2 * i], s.active_xy[2 * i + 1]]; };
function* tapAt(s, target, frames = 8) {
  const p = xy(s, target);
  if (!p) return false;
  yield* act(tapSteps(Math.round(p[0] * A.k), Math.round(p[1] * A.k), frames));
  return true;
}
/* the pad: walk the cursor to a target with the direction buttons as a person reading the screen would: the way (of
 * eight) pointing nearest the target first, the next nearest when that one does not move the cursor */
const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
function* walk(target) {
  for (let n = 0; n < 60; n++) {
    const s = st();
    if (s.cursor === target) return true;
    const to = xy(s, target), from = xy(s, s.cursor);
    if (!to || !from) return false;
    const ang = Math.atan2(to[1] - from[1], to[0] - from[0]);
    const order = WAYS.map((w, i) => ({ w, d: Math.abs(((ang - (i * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
    let moved = false;
    for (const { w, d } of order) {
      if (d > Math.PI / 2 + 0.01) break;
      yield* pressWay(w);
      if (st().cursor !== s.cursor) { moved = true; break; }
    }
    if (!moved) return false;
  }
  return st().cursor === target;
}
/* choose a target: the pad walks there and accepts; the pointer taps it (and again, when the first tap only moved the cursor) */
function* choose(via, target) {
  let s = st();
  if (via === 'pad') {
    if (!(yield* walk(target))) return false;
    yield* press('south', 6);
    return true;
  }
  if (s.cursor !== target) {
    if (!(yield* tapAt(s, target, 4))) return false;
    s = st();
  }
  return yield* tapAt(s, target, 6);
}
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }

const sum = (a, seat) => a.goods.slice(seat * 4, seat * 4 + 4).reduce((x, y) => x + y, 0);
const grade = (a, seat) => a.goods.slice(seat * 4, seat * 4 + 4).reduce((x, y, i) => x + y * (i + 1), 0);
export function effect(kind, b, a, seat) {
  switch (kind) {
  case 'gather': return sum(a, seat) > sum(b, seat);
  case 'refine': return grade(a, seat) > grade(b, seat) && sum(a, seat) === sum(b, seat);
  case 'swap': return a.goods.slice(seat * 4, seat * 4 + 4).join() !== b.goods.slice(seat * 4, seat * 4 + 4).join();
  case 'free': case 'paid': return a.hands[seat] === b.hands[seat] + 1;
  case 'claim': return a.ncomm[seat] === b.ncomm[seat] + 1;
  case 'rest': return a.played[seat] === 0 && a.hands[seat] === b.hands[seat] + b.played[seat];
  case 'drop': return sum(a, seat) === sum(b, seat) - 1;
  case 'undo': return sum(a, seat) === sum(b, seat) + 1 && a.undos === b.undos + 1;
  default: return false;
  }
}

/* the kinds the table offers now: kind name -> target ids */
export function offered(s) {
  const out = {};
  const add = (n, t) => { (out[n] ||= []).push(t); };
  s.list.forEach((t, i) => {
    const kd = s.kind[i];
    if (kd === MV.gather) add('gather', t);
    else if (kd === MV.refine) add('refine', t);
    else if (kd === MV.swap) add('swap', t);
    else if (kd === MV.take) add(t === TG.ROW ? 'free' : 'paid', t);
    else if (kd === MV.claim) add('claim', t);
    else if (kd === MV.rest) add('rest', t);
    else if (kd === MV.drop) add('drop', t);
  });
  return out;
}

/* finish a choice that needs more steps (refine, swap, a paid take) the way a person would, through the same input */
function* finish(via, check, dec0) {
  for (let n = 0; n < 20; n++) {
    const s = st();
    if (s.ui_mode === 0 || s.decisions > dec0) return true; /* done (the next seat's choices are not ours) */
    let t = null;
    if (s.ui_mode === 1) { /* refine: raise the first cube offered, then Refine */
      const comp = s.list.find((x) => x >= TG.GOOD && x < TG.GOOD + 3);
      t = s.list.includes(TG.OK) && (n > 0 || comp === undefined) ? TG.OK : comp;
    } else if (s.ui_mode === 2) { /* swap: Once more when it can, then Once fewer, then Swap */
      t = n === 0 && s.list.includes(TG.ALT) ? TG.ALT : n === 1 && s.list.includes(TG.ALT2) ? TG.ALT2 : TG.OK;
    } else if (s.ui_mode === 3) { /* a paid take: the cheapest cube offered, until Take card */
      t = s.list.includes(TG.OK) ? TG.OK : s.list.find((x) => x >= TG.GOOD && x < TG.REST);
    }
    if (t === null || t === undefined) return check(false, `no next step in mode ${s.ui_mode} (${s.list})`);
    if (!(yield* choose(via, t))) return check(false, `${via} could not reach target ${t} in mode ${s.ui_mode}`);
  }
  return check(false, 'a choice that never finished');
}

/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = ['undo', 'drop', 'claim', 'rest', 'refine', 'swap', 'paid', 'free', 'gather'];

/* one move of `want` through `via`, checked against the rules (false: stop) */
function* playOne(R, want, via) {
  const s = st(), seat = s.seat, before = s, used = R.used;
  if (want === 'undo') {
    if (via === 'pad') yield* press('east', 8);
    else yield* act([{ pointer: { x: 20, y: 20, right: true }, frames: 2 }, { pointer: { x: 20, y: 20, right: false }, frames: 6 }]);
    const after = st();
    R.undoPending = false;
    if (!note(R, effect('undo', before, after, seat), `${A.gpu}: undo by ${via} for seat ${seat}: a put-back taken back (cubes ${sum(before, seat)} to ${sum(after, seat)})`)) return false;
    used[via].undo = (used[via].undo || 0) + 1;
    return true;
  }
  const off = offered(s), targets = off[want];
  if (!targets) { note(R, false, `${A.gpu}: nothing of kind ${want} offered`); return false; }
  const target = want === 'paid' ? targets[targets.length > 1 ? 1 : 0] : targets[0];
  if (!note(R, yield* choose(via, target), `${A.gpu}: ${via} chooses a ${want} target (${target})`)) return false;
  if (!(yield* finish(via, (ok, m) => note(R, ok, `${A.gpu}: ${want}: ${m}`), before.decisions))) return false;
  const after = st();
  const fx = effect(want, before, after, seat);
  const ok = after.decisions === before.decisions + 1 && after.last_via === (via === 'pad' ? 0 : 1) && fx;
  if (!note(R, ok, `${A.gpu}: ${want} by ${via} for seat ${seat}: decisions ${before.decisions} to ${after.decisions}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
  const fresh = !used[via][want];
  used[via][want] = (used[via][want] || 0) + 1;
  if (want === 'drop' && after.phase === 1 && after.seat === seat) R.undoPending = true;
  if (fresh && !A.control && R.shots < 24) { R.shots++; yield { shot: `${A.gpu}-${String(R.shots).padStart(2, '0')}-${want}-${via}` }; if (A.policy) yield* act([{ frames: 1 }]); } /* (the policy op takes a shot with the next step: one frame, so a leg that ends here keeps it) */
  return true;
}
const allUsed = (R) => KINDS.every((n) => R.used.pad[n] && R.used.pointer[n]);

/* THE MOVES BOT (A.bot 'moves'): state in R (JSON); a pointer play stops the policy leg (R.pending), A.once plays it */
function* movesMain(R) {
  if (A.once) {
    const p = R.pending; R.pending = null;
    if (!(yield* playOne(R, p.want, 'pointer')) || allUsed(R)) R.done = true;
    return;
  }
  const used = R.used;
  for (; R.iter < A.maxDecisions; R.iter++) {
    const s = st();
    if (s.over || s.flow !== 1) break;
    const seat = s.seat, off = offered(s);
    for (const n of Object.keys(off)) R.offeredN[n] = (R.offeredN[n] || 0) + 1;
    const lacks = (n) => !used.pad[n] || !used.pointer[n];
    let want;
    if (s.phase === 1) want = R.undoPending && lacks('undo') ? 'undo' : 'drop';
    else {
      want = PREFER.find((n) => n !== 'drop' && n !== 'undo' && off[n] && lacks(n));
      /* to see a put-back, fill the chest past ten with a gather */
      const chest = sum(s, seat);
      if ((lacks('drop') || lacks('undo')) && chest >= 8 && off.gather && !(want === 'claim')) want = 'gather';
      if (!want) want = off.claim ? 'claim' : off.refine ? 'refine' : off.swap ? 'swap' : off.rest && s.hands[seat] < 2 ? 'rest' : off.gather ? 'gather' : off.free ? 'free' : Object.keys(off)[0];
    }
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) { R.pending = { want }; R.iter++; return; }
    if (!(yield* playOne(R, want, via))) { R.done = true; return; }
    if (want !== 'undo' && allUsed(R)) break;
  }
  R.done = true;
}

/* THE NEWCOMER (A.bot 'newcomer', tests/ochrerow-newcomer.mjs): seat 0 on one pad against an Easy trader */
function* newcomerMain(R) {
  const used = {};
  yield* act([{ frames: 90 }]);
  R.flow0 = st().flow;
  yield* press('south', 20);
  R.flow1 = st().flow;
  let decisions = 0, shot = 0, s;
  R.reached = 0;
  for (let iter = 0; iter < 900; iter++) {
    s = st();
    if (s.over || s.flow === 2) break;
    if (s.seat !== 0) { yield* act([{ frames: 30 }]); continue; } /* the Easy trader's turn */
    const off = offered(s);
    if (!Object.keys(off).length) { yield* act([{ frames: 4 }]); continue; }
    let want;
    if (s.phase === 1) want = 'drop';
    else if (off.claim) want = 'claim';
    else {
      want = ['rest', 'refine', 'swap', 'paid', 'free', 'gather'].find((n) => off[n] && !used[n]);
      if (!used.drop && sum(s, 0) >= 8 && off.gather) want = 'gather';
      if (!want) want = off.refine ? 'refine' : off.swap ? 'swap' : off.rest && s.hands[0] < 2 ? 'rest' : off.gather ? 'gather' : off.free ? 'free' : Object.keys(off)[0];
    }
    const target = want === 'paid' ? off.paid[0] : off[want][0];
    const before = s;
    /* (every reach and every move is judged; a miss is reported, the rest counted) */
    if (!(yield* choose('pad', target))) { note(R, false, `${A.gpu}: the pad reaches a lit ${want} target (${target})`); break; }
    R.reached++;
    if (!(yield* finish('pad', (ok, m) => note(R, ok, `${A.gpu}: ${want}: ${m}`), before.decisions))) break;
    const after = st();
    if (!(after.decisions > before.decisions && effect(want, before, after, 0))) { note(R, false, `${A.gpu}: ${want}: the rules changed as expected (decisions ${before.decisions} to ${after.decisions})`); break; }
    used[want] = (used[want] || 0) + 1;
    decisions++;
    if (decisions % 25 === 0 && shot < 4) { yield { shot: `${A.gpu}-mid-${++shot}` }; yield* act([{ frames: 1 }]); }
  }
  for (let i = 0; i < 40 && !st().finished; i++) yield* act([{ frames: 60 }]);
  R.used = used; R.decisions = decisions;
}

function* main(A0, f, R) {
  F = f;
  if (A.bot === 'moves') { yield* movesMain(R); return; }
  yield* newcomerMain(R);
}

/* the bot's source: the constants, the rules helpers and the driver above, for romdev's sandbox */
export const BOT_SRC = [
  `const TG = ${JSON.stringify(TG)}, MV = ${JSON.stringify(MV)}, KINDS = ${JSON.stringify(KINDS)}, PREFER = ${JSON.stringify(PREFER)};`,
  PAD_SRC,
  `let F = null; const st = ${st}; ${act} ${pressWay} ${press} const xy = ${xy}; ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${walk} ${choose} ${note}`,
  `const sum = ${sum}; const grade = ${grade};`, effect, offered, finish,
  playOne, `const allUsed = ${allUsed};`, movesMain, newcomerMain, main,
].join('\n');
export const orFields = (h) => fieldNames(h, 'or.');
export const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

async function drive(gpu, OUT, { control = false, maxDecisions = 220 } = {}) {
  const h = await openCart('ochrerow', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  try {
    await h.command(`env OCHREROW_SEATS=h,h OCHREROW_SEED=5${control ? ' OCHREROW_TEST_HIDE=refine' : ''}`);
    const fields = await orFields(h);
    /* each step below is one input sequence with its look (tests/lib/seqlook.mjs) */
    const L = looker(h, [...fields, 'bk.tip_focus', 'bk.tip_pointer', 'bk.tip_shown'], 'or.');
    let s = await L.run([{ frames: 90 }]);
    if (s.flow === 0) s = await L.run([{ frames: 2 }, { ports: [{ south: true }], frames: 3 }, { frames: 15 }]);
    check(s.flow === 1 && s.in_match === 1, `${gpu}: the match is open, the card closed (flow ${s.flow}, in match ${s.in_match}, players ${s.players})`);
    if (!control) {
      /* the tooltip follows the pointer at rest: on an empty corner nothing (the control: the pad cursor's box would show if
       * the pointer were ignored), on a thing of the table its words, at once */
      const k = kOf(h);
      const rest = (x, y) => L.run([{ pointer: { x: Math.round(x * k), y: Math.round(y * k), left: false }, frames: 6 }]);
      const t = await rest(1279, 1);
      const list = t.active.slice(0, t.active_n);
      const f0 = t['bk.tip_focus'], shown0 = t['bk.tip_shown'];
      check(f0 === -1, `CONTROL ${gpu}: the pointer resting on an empty corner shows no tooltip (focus ${f0}): caught`);
      const i = list.findIndex((x) => x !== t.cursor);
      const u = await rest(t.active_xy[2 * i], t.active_xy[2 * i + 1]);
      const [f1, p1, shown1] = [u['bk.tip_focus'], u['bk.tip_pointer'], u['bk.tip_shown']];
      check(f1 >= 0 && p1 === 1 && shown1 > shown0, `${gpu}: the pointer resting on target ${list[i]} shows its tooltip (focus ${f1}, by the pointer ${p1}, shown frames ${shown0} to ${shown1})`);
      await rest(1279, 1);
    }
    const R0 = { used: { pad: {}, pointer: {} }, offeredN: {}, undoPending: false, shots: 0, iter: 0, checks: [], pending: null };
    const { R, calls } = await runLegs(h, { src: BOT_SRC, args: { bot: 'moves', gpu, control, maxDecisions, k: kOf(h) }, fields, R: R0, shotDir: control ? null : OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = R.used, offeredN = R.offeredN;
    const missing = [];
    for (const n of KINDS) for (const via of ['pad', 'pointer']) if (!used[via][n]) missing.push(`${n} by ${via}`);
    if (control) check(!used.pad.refine && !used.pointer.refine && !offeredN.refine && (used.pad.gather || 0) + (used.pointer.gather || 0) > 0,
      `CONTROL ${gpu}: with refine left off the table it is never played (pad ${used.pad.refine || 0}, pointer ${used.pointer.refine || 0}, offered ${offeredN.refine || 0}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KINDS.map((n) => `${n} ${used.pad[n] || 0}`).join(', ')}; pointer ${KINDS.map((n) => `${n} ${used.pointer[n] || 0}`).join(', ')} (${calls} bot requests)`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/ochrerow-moves.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ochrerow-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2);
  const oi = argv.indexOf('--out');
  const OUT = resolve(ROOT, oi >= 0 ? argv[oi + 1] : 'out/ochrerow-moves');
  mkdirSync(OUT, { recursive: true });
  for (const gpu of gpusArg(process.argv)) await drive(gpu, OUT);
  await drive(gpusArg(process.argv)[0], OUT, { control: true, maxDecisions: 40 });
  console.log(failed ? `${failed} failed` : 'ochrerow moves: all passed');
  process.exit(failed ? 1 : 0);
}
