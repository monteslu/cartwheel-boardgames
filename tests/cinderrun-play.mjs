// Cinder Run through romdev, on GL and WebGPU: every kind of move a person makes, through the pad AND the pointer, and a
// newcomer's whole race on the pad alone from what the screen offers.
//
//   node tests/cinderrun-play.mjs [--gpu gl|webgpu|gl,webgpu] [--part moves|newcomer|all] [--out out/cinderrun-play]
//
// moves: three hot seats (people passing one pad; seed CR_MOVES_SEED, short beats). At each choice the driver reads what
//   the table lights up (cr.target_kind: the kind of move each target makes now, 0 when it is not a choice) and plays a
//   kind that still lacks a pad or a pointer play: choose a die, choose a car, drive straight on, veer, fire, hold fire,
//   roll a boulder from the ridge, pass. The pad walks the cursor there with the direction actions and confirms; the
//   pointer taps the target (the cursor goes there) and taps it again. Sage (the third crew) dawdles (the smallest die,
//   the slowest way) so the road leaves its cars behind and it takes its turns from the ridge. After each move the
//   rules must show it: a die chosen (a car is next), a car chosen (a way is next), the drive by that car that way, a shot
//   fired (the damage die rolled), the turn passed on, a boulder more on the road. Every kind through each input, then
//   the match replayed from its own recording must reach the same state and input hash (cr.replay_match). The pad's back
//   takes a choice back once (an undo).
//   CONTROL that must fail: CINDERRUN_TEST_HIDE=hold (the rules allow holding fire, the table never offers it): hold is
//   never played, by either input.
// newcomer: one person on a pad against two Hard CPUs, from the how-to card to the end of the race, pressing
//   only directions and confirm, always on a lit target: the rarest kind of move on the table first, else whatever the
//   cursor starts on (the table's suggestion); once it has tried every driving kind it takes it easy (the smallest die, the
//   way whose mark is furthest back), so the road leaves its cars behind and it rolls boulders from the ridge. The race must end with a legal winner and the newcomer must have played
//   every kind of move at least once.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the moves run stops for each pointer play, plays its taps here (one input
// sequence, its look in the same call; tests/lib/tapleg.mjs) and goes on; a kind both inputs have played goes by the pad.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runBot } from './lib/bot.mjs';
import { runTapLegs } from './lib/tapleg.mjs';
import { stepTo } from './lib/ranges.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/cinderrun-play'));
const PART = opt('--part', 'all');
const MOVES_SEED = process.env.CR_MOVES_SEED || '13', NEWCOMER_SEED = process.env.CR_NEWCOMER_SEED || '5';
const NEWCOMER_SEATS = process.env.CR_NEWCOMER_SEATS || 'p,c2,c2';
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const KIND = ['', 'die', 'car', 'straight', 'veer', 'fire', 'hold', 'rock', 'pass'];
const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
const PREFER = [K.pass, K.rock, K.hold, K.fire, K.veer, K.straight, K.car, K.die]; /* the rarest first */
const P = { DIE: 2, CAR: 3, PATH: 4, ATTACK: 5, ROCK: 7, OVER: 9 };

/* the rules' effect of a move of this kind, from the state before and after */
function effect(want, b, a, target) {
  switch (want) {
    case K.die: return a.phase === P.CAR && a.turn === b.turn;
    case K.car: return a.phase === P.PATH && a.turn === b.turn;
    case K.straight: case K.veer: return a.drive[0] === b.pick && a.drive[1] === target - 15 - 1 && (want === K.straight) === (a.drive[1] === 0);
    case K.fire: return a.shots > b.shots;
    case K.hold: case K.pass: return a.turn !== b.turn || a.over || a.round !== b.round;
    case K.rock: return a.boulders > b.boulders;
    default: return false;
  }
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run inside romdev's sandbox (input({op:'policy'})) or
 * here for a pointer play. F is the latest look; every action yields its input steps and gets the look after them. Its
 * state lives in R (JSON), so a run stopped for a pointer play goes on from R in the next call. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('cr.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* settle(limit = 6000, person = () => true) {
  let s = st();
  for (let n = 0; n < limit && !s.over && (s.busy || s.turn < 0 || !person(s)); n += 20) { yield* act([{ frames: 20 }]); s = st(); }
  return s;
}
/* a picture (one frame on, so a run that hands over right after it still takes it) */
function* shot(name) { F = yield { shot: name, steps: [{ frames: 1 }] }; }
function* walk(i) {
  for (let n = 0; n < 24; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.target_px, c = s.cursor;
    if (c < 0) { yield* press('right'); continue; }
    const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
    /* the way that points most nearly at it, then the diagonal (the d-pad held two ways), then the other way: the first
     * press that lands nearer is taken (a press that hops away only to hop back never reaches it) */
    const h1 = dx > 0 ? 'right' : 'left', v1 = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h1, [h1, v1], v1] : [v1, [v1, h1], h1];
    const dist = (q) => Math.hypot(q.target_px[2 * i] - q.target_px[2 * q.cursor], q.target_px[2 * i + 1] - q.target_px[2 * q.cursor + 1]);
    const d0 = Math.hypot(dx, dy);
    for (const way of order) {
      yield* press(way);
      const q = st();
      if (q.cursor === i || (q.cursor >= 0 && dist(q) < d0)) break;
    }
  }
  return st().cursor === i;
}
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
const litOf = (s) => { const lit = []; s.target_kind.forEach((kd, i) => { if (kd) lit.push(i); }); return lit; };

/* a pointer play: a tap to bring the cursor there (when it is elsewhere) and a tap to play, run here in one sequence
 * (tests/lib/tapleg.mjs); the policy leg after it goes on in afterMove */
function tapPlay(R, target, want, before) {
  const s = st(), x = Math.round(s.target_px[2 * target] * A.k), y = Math.round(s.target_px[2 * target + 1] * A.k);
  R.tap = { steps: s.cursor !== target ? [...tapSteps(x, y, 4), ...tapSteps(x, y, 6)] : tapSteps(x, y, 6) };
  R.wait = { target, want, before };
}
/* one move of `want` on target `target` by the pad, and its checks; sets R.stop to end the run */
function* playMove(R, target, want, via, before) {
  if (!note(R, yield* walk(target), `${A.gpu}: the pad walks the cursor to a ${KIND[want]} target`)) { R.stop = true; return; }
  yield* press('south', 6);
  yield* afterMove(R, target, want, via, before);
}
function* afterMove(R, target, want, via, before) {
  const seat = before.turn;
  const after = yield* settle();
  const cnt = after[`${via}_kinds`][want];
  const fx = effect(want, before, after, target);
  const ok = after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && fx;
  if (!note(R, ok, `${A.gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) { R.stop = true; return; }
  if (!R.used[via][want] && R.shots < 24) { R.shots++; if (!A.control) yield* shot(`${A.gpu}-moves-${String(R.shots).padStart(2, '0')}-${KIND[want]}-${via}`); }
  R.used[via][want] = cnt;
  if (KIND.slice(1).every((_, i) => R.used.pad[i + 1] && R.used.pointer[i + 1])) R.stop = true;
  if (A.control && after.round >= 5) R.stop = true;
}

function* movesMain(R) {
  if (A.part === 'start') { /* the how-to card closes on confirm */
    if (st().help) yield* press('south', 12);
    R.help = st().help;
    R.done = true;
    return;
  }
  if (R.wait) { const w = R.wait; R.wait = null; yield* afterMove(R, w.target, w.want, 'pointer', w.before); R.iter++; }
  for (; R.iter < 700 && !R.stop; R.iter++) {
    const s = yield* settle();
    if (s.over) break;
    const seat = s.turn, kinds = s.target_kind, lit = litOf(s);
    if (!note(R, lit.length > 0, `${A.gpu}: the table lights a choice for seat ${seat} (phase ${s.phase})`)) break;
    for (const kd of new Set(lit.map((i) => kinds[i]))) R.offered[kd]++;
    /* one undo through the pad's back: choose a die, take it back */
    if (!R.undone && s.phase === P.DIE && R.iter > 2) {
      const before = s;
      yield* press('south', 8);
      const mid = yield* settle();
      yield* press('east', 8);
      const after = yield* settle();
      R.undone = note(R, mid.phase === P.CAR && after.phase === P.DIE && after.undos === before.undos + 1 && after.decisions === before.decisions + 1,
        `${A.gpu}: back takes the chosen die back (undos ${before.undos} to ${after.undos})`);
      continue;
    }
    const used = R.used;
    let want = PREFER.find((kd) => lit.some((i) => kinds[i] === kd) && (!used.pad[kd] || !used.pointer[kd]));
    const dawdle = seat === 2;
    let target;
    if (want) target = lit.find((i) => kinds[i] === want);
    if (dawdle && s.phase === P.DIE) target = lit.reduce((m, i) => (i > m ? i : m), lit[0]); /* the dice sit biggest first: the last is the smallest */
    if (dawdle && s.phase === P.PATH && (want === undefined || (used.pad[K.veer] && used.pointer[K.veer]))) target = lit.find((i) => kinds[i] === K.veer) ?? target;
    if (s.phase === P.ATTACK && !dawdle && lit.some((i) => kinds[i] === K.fire) && (used.pad[K.hold] && used.pointer[K.hold])) target = lit.find((i) => kinds[i] === K.fire);
    if (target === undefined) target = s.cursor >= 0 && kinds[s.cursor] ? s.cursor : lit[0];
    want = kinds[target];
    /* a kind both inputs have played goes by the pad */
    const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer') { tapPlay(R, target, want, s); return; }
    yield* playMove(R, target, want, via, s);
  }
  R.done = true;
}

function* newcomerMain(R) {
  const used = R.used;
  let s = st();
  note(R, s.help === 1, `${A.gpu}: the newcomer sees the how-to card first`);
  yield* press('south', 12);
  for (let iter = 0; iter < 900; iter++) {
    s = yield* settle(20000, (x) => x.turn === 0);
    if (s.over) break;
    const kinds = s.target_kind, lit = litOf(s);
    if (!note(R, lit.length > 0, `${A.gpu}: the table lights a choice for the newcomer (phase ${s.phase})`)) break;
    const want = PREFER.find((kd) => !used[kd] && lit.some((i) => kinds[i] === kd));
    let target = want ? lit.find((i) => kinds[i] === want) : s.cursor >= 0 && kinds[s.cursor] ? s.cursor : lit[0];
    /* once every driving kind is tried, the newcomer takes it easy: the smallest die (the last on the dash), the way whose
     * mark sits furthest back on screen, no shooting; the road leaves its cars behind and it watches from the ridge */
    if (!want && [K.die, K.car, K.straight, K.veer, K.fire, K.hold].every((kd) => used[kd])) {
      if (s.phase === P.DIE) target = lit[lit.length - 1];
      else if (s.phase === P.PATH) target = lit.reduce((m, i) => (s.target_px[2 * i] < s.target_px[2 * m] ? i : m), lit[0]);
      else if (s.phase === P.ATTACK) target = lit.find((i) => kinds[i] === K.hold) ?? target;
    }
    if (!note(R, yield* walk(target), `${A.gpu}: the newcomer's pad reaches a ${KIND[kinds[target]]} target`)) break;
    yield* press('south', 6);
    const a = st();
    if (!note(R, a.decisions > s.decisions && a.last_kind === kinds[target], `${A.gpu}: the newcomer's ${KIND[kinds[target]]} is played (round ${s.round})`)) break;
    used[kinds[target]]++;
    if (iter === 30) yield* shot(`${A.gpu}-newcomer-midrace`);
  }
  s = yield* settle(20000);
  R.end = { over: s.over, winner: s.winner, teams: s.teams, points: s.points.slice(0, 3) };
  yield* shot(`${A.gpu}-newcomer-end`);
  R.done = true;
}

function* main(A0, f, R) {
  F = f;
  if (A.bot === 'newcomer') yield* newcomerMain(R);
  else yield* movesMain(R);
}

const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, PREFER = ${JSON.stringify(PREFER)}, P = ${JSON.stringify(P)};`,
  PAD_SRC,
  effect,
  `let F = null; const st = ${st}; ${act} ${press} ${settle} ${shot} ${walk} ${note} const litOf = ${litOf};`,
  tapPlay, playMove, afterMove, movesMain, newcomerMain, main,
].join('\n');

async function session(gpu, tag, sw) {
  const h = await openCart('cinderrun', { gpu, seed: 1, tag });
  await h.command(`env ${sw}`);
  const fields = await fieldNames(h, 'cr.');
  await stepTo(h, 90);
  return { h, fields, k: (h.loaded.fbWidth || 1280) / 1280 };
}

async function moves(gpu, { control = false } = {}) {
  const sw = `CINDERRUN_SEATS=h,h,h CINDERRUN_SEED=${MOVES_SEED} CINDERRUN_FAST=1 CINDERRUN_IDLE=0${control ? ' CINDERRUN_TEST_HIDE=hold' : ''}`;
  const { h, fields, k } = await session(gpu, `${gpu}-moves${control ? '-control' : ''}`, sw);
  const args = { bot: 'moves', gpu, control, k };
  let used = { pad: new Array(9).fill(0), pointer: new Array(9).fill(0) };
  try {
    const start = (await runBot(h, { src: BOT_SRC, args: { ...args, part: 'start' }, fields, maxFrames: 100 })).result;
    check(start.help === 0, `${gpu}: the how-to card closes on confirm`);
    if (!control) await tipHover(h, check, `${gpu}: the middle crew's panel`, 0.5, 0.061);
    const R0 = { used, offered: new Array(9).fill(0), undone: false, shots: 0, iter: 0, checks: [], tap: null, wait: null, stop: false };
    const { R } = await runTapLegs(h, { src: BOT_SRC, args, fields, R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    used = R.used;
    const offered = R.offered;
    const missing = [];
    for (let kd = 1; kd <= 8; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) {
      check(!used.pad[K.hold] && !used.pointer[K.hold] && offered[K.hold] === 0 && used.pad[K.fire] + used.pointer[K.fire] + used.pad[K.die] > 0,
        `CONTROL ${gpu}: with holding fire left off the table it is never played (pad ${used.pad[K.hold]}, pointer ${used.pointer[K.hold]}, offered ${offered[K.hold]}): caught`);
    } else {
      check(missing.length === 0, `${gpu}: every kind of move played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
      check(R.undone, `${gpu}: a choice was taken back with back`);
      /* the match so far, replayed from its own recording: settle, then one step that stops when the replay is done */
      await runBot(h, { src: `function* main(A, f, R) { let s = f; for (let n = 0; n < 6000 && !s['cr.over'] && (s['cr.busy'] || s['cr.turn'] < 0); n += 20) s = yield { steps: [{ frames: 20 }] }; }`, fields: ['cr.over', 'cr.busy', 'cr.turn'], maxFrames: 7000 });
      const r = await h.command('replay');
      const s2 = (await stepTo(h, 200 * 300, { fields: ['cr.replay_done', 'cr.replay_match', 'cr.replay_hash_match'], stopWhen: { field: 'cr.replay_done', equals: 1 } })).fields;
      check(s2['cr.replay_done'] === 1 && s2['cr.replay_match'] === 1 && s2['cr.replay_hash_match'] === 1,
        `${gpu}: the match replayed from its recording (${r && r.bytes} bytes) reaches the same state and input hash (state ${s2['cr.replay_match']}, input ${s2['cr.replay_hash_match']})`);
    }
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

async function newcomer(gpu) {
  const { h, fields, k } = await session(gpu, `${gpu}-newcomer`, `CINDERRUN_SEATS=${NEWCOMER_SEATS} CINDERRUN_SEED=${NEWCOMER_SEED} CINDERRUN_FAST=1 CINDERRUN_IDLE=0`);
  try {
    const R0 = { used: new Array(9).fill(0), checks: [] };
    const r = await runBot(h, { src: BOT_SRC, args: { bot: 'newcomer', gpu, k, R: R0 }, fields, maxFrames: 1500000, shotDir: OUT });
    const R = r.result;
    if (!R.done) check(false, `${gpu}: the newcomer's run ended early (${JSON.stringify(r.stopped)})`);
    for (const [ok, msg] of R.checks || R0.checks) check(ok, msg);
    const used = R.used || R0.used, e = R.end || {};
    check(e.over === 1 && (e.winner === 9 || (e.winner >= 0 && e.winner < e.teams)), `${gpu}: the newcomer's race ends with a legal winner (winner ${e.winner}, points ${e.points})`);
    const missing = KIND.slice(1).filter((_, i) => !used[i + 1]);
    check(missing.length === 0, `${gpu}: the newcomer played every kind of move (${KIND.slice(1).map((n, i) => `${n} ${used[i + 1]}`).join(', ')})${missing.length ? `; missing ${missing.join(', ')}` : ''}`);
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) {
  if (PART === 'all' || PART === 'moves') await moves(gpu);
  if (PART === 'all' || PART === 'newcomer') await newcomer(gpu);
}
if (PART === 'all' || PART === 'moves') await moves(gpusArg(process.argv)[0], { control: true });
console.log(failed ? `${failed} failed` : 'cinderrun play: all passed');
process.exit(failed ? 1 : 0);
