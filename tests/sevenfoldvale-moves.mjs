// Sevenfold Vale: every kind of move played through the real UI through romdev, each once on the pad and once with
// the pointer, and each checked against the rules (the match's state hash moved, and the game's count of people's
// moves of that kind, by that input, went up by one).
//
//   node tests/sevenfoldvale-moves.mjs [--gpu gl|webgpu] [--out out/sevenfoldvale] [--seeds 11,12,13,14]
//
// Seats: a person on pad 1 and two Easy computers, short waits, the newcomer switch on (the cursor starts on a kind of
// move the person has not made yet). The test plays seat 1: when the cursor's choice is a kind that still lacks an input
// it enters it with that input; otherwise it looks for any lit choice of a kind that still lacks one (the pad: the
// d-pad toward the choice's point on screen, then confirm; the pointer: a tap to point at it, a tap again to choose),
// and otherwise confirms what the cursor offers. Up to eight matches (the keep is built once a match) until every kind
// has both.
// CONTROLS that must fail: a tap away from every choice, and confirm on the pad while the how-to-play card is up, each
// run through the same "a move was played" check, which must find none.
// The match's driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch); the
// policy op takes pads only, so the run stops for each pointer play, plays it here (one input sequence a tap, its look
// in the same call) and goes on (runLegs). The waits and presses before the bot are one request each (tests/lib/look.mjs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { PAD_SRC, runLegs } from './lib/bot.mjs';
import { looker } from './lib/look.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sevenfoldvale-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (name, dflt) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1] : dflt; };
const OUT = resolve(ROOT, arg('--out', 'out/sevenfoldvale'));
mkdirSync(OUT, { recursive: true });
const GPU = arg('--gpu', 'webgpu');
const SEEDS = arg('--seeds', '11,12,13,14,15,16,17,18').split(',').map(Number);
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h SV_MV_*: kind 1..18
const KIND = [null, 'folk', 'place', 'boon', 'settle', 'upgrade', 'path', 'shipping', 'digging', 'power action', 'special step', 'pass',
  'build', 'leave bare', 'shrine', 'keep', 'town', 'take power', 'decline power'];
const KINDS = KIND.map((_, k) => k).filter((k) => k > 0);
const done = { pad: new Set(), pointer: new Set() };
const need = (k) => !done.pad.has(k) ? 'pad' : !done.pointer.has(k) ? 'pointer' : null;
const allDone = () => KINDS.every((k) => !need(k));

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run in romdev's sandbox (a policy leg) or here (a
 * pointer play: the policy op takes pads only). F is the latest look; the match's state lives in R (JSON). */
let F = null, RR = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('sv.')) o[n.slice(3)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
/* the old press: the button at +2 for 3 frames, the run to +2+after */
function* press(button, after = 8) { yield* act(pressSteps(button, after + 2)); }
function* point(x, y, after = 10) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), after)); }
const bneed = (k) => !RR.dn.pad.includes(k) ? 'pad' : !RR.dn.pointer.includes(k) ? 'pointer' : null;
const ballDone = () => KINDS.every((k) => !bneed(k));
const mine = (s) => s.turn === 0 && !s.over && !s.help && s.ntargets > 0;
const lit = (s) => s.target_code.map((c, i) => ({ i, kind: c >= 0 ? Math.floor(c / 1000) : -1, a: c % 1000 })).filter((t) => t.kind > 0);
function note(ok, msg) { RR.checks.push([ok ? 1 : 0, msg]); return ok; }
function* settle(limit = 6000) { let s = st(); for (let n = 0; !mine(s) && !s.over && n < limit; n += 30) { yield* act([{ frames: 30 }]); s = st(); } return s; }
function* padTo(i) {
  let s = st();
  for (let n = 0; s.target !== i && n < 40; n++) {
    const cx = s.tpx[2 * s.target], cy = s.tpx[2 * s.target + 1], tx = s.tpx[2 * i], ty = s.tpx[2 * i + 1];
    const dx = tx - cx, dy = ty - cy;
    let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
    if (n >= 24) dir = ['right', 'down', 'left', 'up'][n % 4]; /* a hop that went nowhere: walk the table */
    yield* press(dir, 5);
    s = st();
  }
  return s.target === i;
}
function* choose(t, how) {
  const before = st();
  if (how === 'pad') {
    if (!(yield* padTo(t.i))) { note(false, `${A.gpu}: the pad reached choice ${t.i} (${KIND[t.kind]})`); return false; }
    yield* press('south', 12);
  } else {
    const x = before.tpx[2 * t.i], y = before.tpx[2 * t.i + 1];
    if (before.target !== t.i) yield* point(x, y); /* the first tap points at it, the second chooses */
    yield* point(x, y, 12);
  }
  const after = st();
  const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
  RR.last = { before: { target: before.target, phase: before.phase }, after: { target: after.target, phase: after.phase } };
  return after.hash !== before.hash && after[counts][t.kind] === before[counts][t.kind] + 1;
}
function* play(pick, how) {
  const wasNeed = bneed(pick.kind);
  const ok = yield* choose(pick, how);
  const L = RR.last || { before: {}, after: {} };
  if (wasNeed === how) {
    note(ok, `${A.gpu} seed ${A.seed}: ${KIND[pick.kind]} with the ${how} changed the rules state and counted once`);
    if (ok) RR.dn[how].push(pick.kind);
    if (ok && !bneed(pick.kind)) yield { shot: `${A.gpu}-move-${String(pick.kind).padStart(2, '0')}-${KIND[pick.kind].replace(/ /g, '-')}` };
  } else if (!ok) {
    note(false, `${A.gpu} seed ${A.seed}: ${KIND[pick.kind]} (choice ${pick.i}) with the ${how} did not land (cursor ${L.before.target} -> ${L.after.target}, phase ${L.before.phase} -> ${L.after.phase})`);
  }
}
function* matchMain() {
  const R = RR;
  /* a pointer play (A.once): that one choice here; the settle after it runs in the next policy leg */
  if (A.once) { const p = R.pending; R.pending = null; yield* play(p.pick, p.how); return; }
  for (; R.guard < 900; R.guard++) {
    let s = st();
    if (s.over || ballDone()) break;
    if (!mine(s)) { yield* settle(); continue; }
    const t = lit(s);
    const cur = t.find((x) => x.i === s.target);
    const pick = (cur && bneed(cur.kind) ? cur : t.find((x) => bneed(x.kind) && x.kind !== 11)) || (cur && cur.kind !== 11 ? cur : null) || cur || t[0];
    const how = bneed(pick.kind) || 'pad';
    if (how === 'pointer' && A.policy) { R.pending = { pick, how }; R.guard++; return; }
    yield* play(pick, how);
    yield* settle();
  }
  R.done = true;
}
function* main(A0, f, R) { F = f; RR = R; yield* matchMain(); }

const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, KINDS = ${JSON.stringify(KINDS)};`,
  PAD_SRC,
  `let F = null, RR = null; const st = ${st}; const bneed = ${bneed}; const ballDone = ${ballDone}; const mine = ${mine}; const lit = ${lit};`,
  act, press, point, note, settle, padTo, choose, play, matchMain, main,
].join('\n');

async function match(seed) {
  const h = await openCart('sevenfoldvale', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const MINE = '(s) => (s.turn === 0 && !s.over && !s.help && s.ntargets > 0) || !!s.over';
  try {
    await h.command(`env SEVENFOLDVALE_SEATS=p,c0,c0 SEVENFOLDVALE_SEED=${seed} SEVENFOLDVALE_FAST=1 SEVENFOLDVALE_NEWCOMER=1`);
    const d = await looker(h, ['sv.'], { strip: 'sv.' });
    /* the card or the person's turn: a look now and every 20 frames, 600 at most (one request) */
    let s = await d.until('(s) => !!s.help || s.turn === 0', { every: 20, limit: 600 });
    if (s.help) s = await d.press('south', 12, 2);
    s = await d.until(MINE, { every: 30, limit: 6000 });
    if (seed === SEEDS[0]) {
      /* CONTROL: a tap far from every choice (the empty table at the bottom left corner) */
      const b = s;
      await d.tap(Math.round(8 * k), Math.round(712 * k), 10);
      s = await d.tap(Math.round(8 * k), Math.round(712 * k), 12);
      const played = s.hash !== b.hash || s.pointer_kinds.some((v, i) => v !== b.pointer_kinds[i]);
      check(!played && s.pointer_picks === b.pointer_picks, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm under the how-to-play card */
      s = await d.press('north', 12, 2);
      const up = s.help === 1, b2 = s;
      s = await d.press('south', 8, 2);
      check(up && s.hash === b2.hash && s.pad_kinds.every((v, i) => v === b2.pad_kinds[i]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${up}): caught`);
      if (s.help) s = await d.press('south', 12, 2);
      s = await d.until(MINE, { every: 30, limit: 6000 });
    }
    const R0 = { dn: { pad: [...done.pad], pointer: [...done.pointer] }, guard: 0, checks: [], pending: null, last: null };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu: GPU, seed, k }, fields: d.names, R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    for (const how of ['pad', 'pointer']) for (const kd of R.dn[how]) done[how].add(kd);
  } finally {
    await h.close();
  }
}

for (const seed of SEEDS) { if (allDone()) break; await match(seed); }
for (const kd of KINDS) check(done.pad.has(kd) && done.pointer.has(kd), `${GPU}: ${KIND[kd]} played on the pad (${done.pad.has(kd)}) and with the pointer (${done.pointer.has(kd)})`);
console.log(failed ? `${failed} failed` : 'sevenfoldvale moves: all passed');
process.exit(failed ? 1 : 0);
