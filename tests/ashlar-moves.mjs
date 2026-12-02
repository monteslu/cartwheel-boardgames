// Ashlar: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of people's moves of
// that kind, by that input, went up by one). Kinds (game.h AS_KIND_*): pick a card, build with its own goods or coins,
// build free by a chain, build buying goods from a neighbour, raise a wonder stage, sell; and at two players the marker
// holder's pick of the neutral city's card and what the neutral city does with it.
//
//   node tests/ashlar-moves.mjs [--gpu gl|webgpu] [--out out/ashlar] [--seeds 11,12,13]
//
// Seats: a person on pad 1 and two Easy computers, short waits (then a person and one Easy computer for the neutral
// city's two kinds). On its pick the test chooses a card that offers a kind still lacking an input (as.slot_kinds), then
// that kind's plaque (the targets' indices come from the game: as.t_build is the first plaque); the pad walks the d-pad toward the choice's point on
// screen and confirms; the pointer taps to point and taps again to choose. Up to six matches until every kind has both.
// CONTROLS that must fail: a tap away from every choice, confirm while the how-to-play card is up, and a match with
// ASHLAR_TEST_HIDE=sell (the table never lights the sell plaque for a person; with no other play the person is stuck,
// and the control stops there), each run through the same check.
// The match's driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch); the
// policy op takes pads only, so the run stops for each pointer play, plays it here (one input sequence a tap, its look
// in the same call) and goes on (runLegs). The waits and presses before the bot are one request each (tests/lib/look.mjs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { PAD_SRC, runLegs } from './lib/bot.mjs';
import { looker } from './lib/look.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ashlar-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (name, dflt) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1] : dflt; };
const OUT = resolve(ROOT, arg('--out', 'out/ashlar'));
mkdirSync(OUT, { recursive: true });
const GPU = arg('--gpu', 'webgpu');
const SEEDS = arg('--seeds', '11,12,13,14,15,16').split(',').map(Number);
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

const KIND = [null, 'pick', 'build', 'stage', 'sell', 'chain build', 'trade build', 'neutral city pick', 'neutral city play'];
const KINDS = [1, 2, 3, 4, 5, 6, 7, 8];
const TWO = [7, 8]; /* the neutral city's kinds: only at two players */
const done = { pad: new Set(), pointer: new Set() };
const need = (k) => !done.pad.has(k) ? 'pad' : !done.pointer.has(k) ? 'pointer' : null;
const allDone = (ks = KINDS) => ks.every((k) => !need(k));
const PICK = 3, ACT = 4;

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run in romdev's sandbox (a policy leg) or here (a
 * pointer play). F is the latest look; its state lives in R (JSON) between legs. */
let F = null, RR = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('as.')) o[n.slice(3)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
/* the old press: the button at +2 for 3 frames, the run to +2+after */
function* press(button, after = 8) { yield* act(pressSteps(button, after + 2)); }
function* point(x, y, after = 10) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), after)); }
const bneed = (k) => !RR.dn.pad.includes(k) ? 'pad' : !RR.dn.pointer.includes(k) ? 'pointer' : null;
const ballDone = (ks) => ks.every((k) => !bneed(k));
const mine = (s) => s.turn === 0 && s.winner < 0 && !s.help && s.ntargets > 0;
function note(ok, msg) { RR.checks.push([ok ? 1 : 0, msg]); return ok; }
function* settle(limit = 9000) { let s = st(); for (let n = 0; !mine(s) && s.winner < 0 && n < limit; n += 30) { yield* act([{ frames: 30 }]); s = st(); } return s; }
function* padTo(i) {
  let s = st();
  for (let n = 0; s.target !== i && n < 30; n++) {
    const dx = s.tpx[2 * i] - s.tpx[2 * s.target], dy = s.tpx[2 * i + 1] - s.tpx[2 * s.target + 1];
    let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
    if (n >= 20) dir = ['right', 'down', 'left', 'up'][n % 4];
    yield* press(dir, 5);
    s = st();
  }
  return s.target === i;
}
function* choose(i, kind, how) {
  const before = st();
  if (how === 'pad') {
    if (!(yield* padTo(i))) { note(false, `${A.gpu}: the pad reached choice ${i} (${KIND[kind]})`); return false; }
    yield* press('south', 14);
  } else {
    const x = before.tpx[2 * i], y = before.tpx[2 * i + 1];
    if (before.target !== i) yield* point(x, y);
    yield* point(x, y, 14);
  }
  const after = st();
  const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
  RR.last = { before: { target: before.target, phase: before.phase }, after: { target: after.target, phase: after.phase } };
  return after.hash !== before.hash && after[counts][kind] === before[counts][kind] + 1;
}
/* one choice and its checks */
function* play(p) {
  const { pick, kind, how } = p;
  const wasNeed = bneed(kind);
  const ok = yield* choose(pick, kind, how);
  if (!A.hide && wasNeed === how) {
    note(ok, `${A.gpu} seed ${A.seed}: ${KIND[kind]} with the ${how} changed the rules state and counted once`);
    if (ok) RR.dn[how].push(kind);
    if (ok && !bneed(kind)) yield { shot: `${A.gpu}-move-${kind}-${KIND[kind].replace(/ /g, '-')}` };
  } else if (!ok) note(false, `${A.gpu} seed ${A.seed}: ${KIND[kind]} (choice ${pick}) with the ${how} did not land (cursor ${RR.last && RR.last.before.target} -> ${RR.last && RR.last.after.target}, phase ${RR.last && RR.last.before.phase} -> ${RR.last && RR.last.after.phase})`);
}
function* matchMain() {
  const R = RR;
  /* a pointer play (A.once): that one choice here; the settle after it runs in the next policy leg */
  if (A.once) { const p = R.pending; R.pending = null; yield* play(p); return; }
  for (; R.guard < 400; R.guard++) {
    let s = st();
    if (!(s.winner < 0 && (A.hide || !ballDone(A.want)))) break;
    if (!mine(s)) { s = yield* settle(A.hide ? 900 : 9000); if (A.hide && !mine(s)) break; continue; }
    const TB = s.t_build;
    if (s.phase === ACT && s.tkind[TB + 2] === 4) R.sawSell = true;
    if (A.hide && R.guard > 24) break;
    let pick = -1, kind = 0;
    if (s.phase === PICK) {
      for (let i = 0; i < TB && pick < 0; i++) if (s.tkind[i] && KINDS.some((kk) => kk > 1 && kk < 7 && bneed(kk) && (s.slot_kinds[i] >> kk & 1))) pick = i;
      if (pick < 0) pick = s.tkind.findIndex((x, i) => i < TB && x > 0);
      kind = s.tkind[pick]; /* 1, or 7 on the neutral city's pick */
    } else {
      for (let t = TB; t < TB + 3 && pick < 0; t++) if (s.tkind[t] && bneed(s.tkind[t])) pick = t;
      if (pick < 0) for (let t = TB; t < TB + 3 && pick < 0; t++) if (s.tkind[t] && s.tkind[t] !== 4) pick = t;
      if (pick < 0) pick = s.tkind.findIndex((x, i) => i >= TB && x > 0);
      kind = s.tkind[pick];
    }
    const how = bneed(kind) || 'pad';
    if (how === 'pointer' && A.policy) { R.pending = { pick, kind, how }; R.guard++; return; }
    yield* play({ pick, kind, how });
    yield* settle(A.hide ? 900 : 9000);
  }
  R.done = true;
}
function* main(A0, f, R) { F = f; RR = R; yield* matchMain(); }

const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, KINDS = ${JSON.stringify(KINDS)}, PICK = ${PICK}, ACT = ${ACT};`,
  PAD_SRC,
  `let F = null, RR = null; const st = ${st}; ${act} ${press} ${point} const bneed = ${bneed}; const ballDone = ${ballDone}; const mine = ${mine};`,
  note, settle, padTo, choose, play, matchMain, main,
].join('\n');

async function match(seed, hide = '', seats = 'p,c0,c0') {
  const h = await openCart('ashlar', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}${hide}-${seats.length}` });
  const want = seats === 'p,c0' ? TWO : KINDS.filter((k) => !TWO.includes(k));
  const k = (h.loaded.fbWidth || 1280) / 1280;
  let sawSell = false;
  try {
    await h.command(`env ASHLAR_SEATS=${seats} ASHLAR_SEED=${seed} ASHLAR_FAST=1${hide ? ` ASHLAR_TEST_HIDE=${hide}` : ''}`);
    const d = await looker(h, ['as.'], { strip: 'as.' });
    /* the card: a look now and every 20 frames, 600 at most (one request) */
    let s = await d.until('(s) => !!s.help', { every: 20, limit: 600 });
    if (!hide && seed === SEEDS[0]) {
      /* CONTROL: confirm under the how-to-play card closes it and plays nothing */
      const b = s;
      s = await d.press('south', 10, 2);
      check(b.help === 1 && s.hash === b.hash && s.decisions === b.decisions, `${GPU} CONTROL: confirm under the how-to-play card plays no move (card was up ${b.help}): caught`);
    } else if (s.help) s = await d.press('south', 10, 2);
    s = await d.until('(s) => (s.turn === 0 && s.winner < 0 && !s.help && s.ntargets > 0) || s.winner >= 0', { every: 30, limit: 9000 });
    if (!hide && seed === SEEDS[0]) {
      /* CONTROL: a tap far from every choice (the cloth at the left edge) */
      const b = s;
      await d.tap(Math.round(30 * k), Math.round(400 * k), 10);
      s = await d.tap(Math.round(30 * k), Math.round(400 * k), 12);
      check(s.hash === b.hash && s.pointer_picks === b.pointer_picks, `${GPU} CONTROL: a tap away from every choice plays no move: caught`);
      await tipHover(h, check, `${GPU}: the second seat's panel`, 0.1, 0.06);
    }
    const R0 = { dn: { pad: [...done.pad], pointer: [...done.pointer] }, guard: 0, checks: [], pending: null, sawSell: false, last: null };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu: GPU, seed, hide, want, k }, fields: d.names, R: R0, shotDir: hide ? null : OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    for (const how of ['pad', 'pointer']) for (const kd of R.dn[how]) done[how].add(kd);
    sawSell = R.sawSell;
    console.log(`  seed ${seed} seats ${seats}${hide ? ` hide ${hide}` : ""}: the sell plaque lit for the person: ${sawSell}`);
  } finally {
    await h.close();
  }
  return sawSell;
}
for (const seed of SEEDS) { if (allDone(KINDS.filter((k) => !TWO.includes(k)))) break; await match(seed); }
for (const seed of SEEDS) { if (allDone(TWO)) break; await match(seed, '', 'p,c0'); }
for (const kd of KINDS) check(done.pad.has(kd) && done.pointer.has(kd), `${GPU}: ${KIND[kd]} played on the pad (${done.pad.has(kd)}) and with the pointer (${done.pointer.has(kd)})`);
const lit = await match(SEEDS[0], 'sell');
check(!lit, `${GPU} CONTROL: with ASHLAR_TEST_HIDE=sell the sell plaque is never lit for the person, so this test could not find it: caught`);
console.log(failed ? `${failed} failed` : 'ashlar moves: all passed');
process.exit(failed ? 1 : 0);
