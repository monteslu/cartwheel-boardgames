// Tideholm: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of people's moves of
// that kind, by that input, went up by one).
//
//   node tests/tideholm-moves.mjs [--gpu gl|webgpu] [--out out/tideholm] [--seeds 11,12,13,14] [--map wild|outer|cross|...]
//
// On a sea map (--map outer, cross, saltwaste or scattered) the kinds add a ship, a sail and the pirate; a sail goes
// through its two steps with the one input (the ship to sail, then where it goes, which the cursor starts on).
//
// Seats: a person on pad 1 and two Easy computers, short waits, the newcomer switch on (the cursor starts on a kind of
// move the person has not made yet). The test plays seat 1: when the cursor's choice is a kind that still lacks an input
// it enters it with that input; otherwise it looks for any lit choice of a kind that still lacks one (the pad: the
// d-pad toward the choice's point on screen, then confirm; the pointer: a tap to point at it, a tap again to choose),
// and otherwise confirms what the cursor offers. A trade (with the bank, or an offer to a player) goes through the trade
// table: the Trade plaque, then each step the cursor is walked to (what is given, what is wanted, where it goes), all with
// the one input. Up to eight matches until every kind has both.
// CONTROLS that must fail: a tap away from every choice, and confirm on the pad while the how-to-play card is up, each
// run through the same "a move was played" check, which must find none.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs runLegs: input({op:'policy'}), one request a stretch of pad
// plays and computer turns); the policy op takes pads only, so each pointer play is played here (one input sequence a
// tap, its look in the same call). The opening and the controls are one sequence an action (tests/lib/play.mjs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { runLegs, PAD_SRC } from './lib/bot.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'tideholm-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (name, dflt) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1] : dflt; };
const OUT = resolve(ROOT, arg('--out', 'out/tideholm'));
mkdirSync(OUT, { recursive: true });
const GPU = arg('--gpu', 'webgpu');
const SEEDS = arg('--seeds', '11,12,13,14,15,16,17,18').split(',').map(Number);
const MAP = arg('--map', 'wild');
const SEA = ['outer', 'cross', 'saltwaste', 'scattered'].includes(MAP);
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h TH_MV_*: kind 1..18 (16..18 only on a sea map)
const KIND = [null, 'hamlet', 'path', 'town', 'roll', 'end turn', 'draw a chart', 'play a chart', 'bank trade', 'offer',
  'accept', 'decline', 'give back', 'corsair', 'take from', 'pick', 'ship', 'sail', 'pirate'];
const TRADE = 100, END = 5, SAIL = 17, UI_SAIL = 106;
const KINDS = KIND.map((_, k) => k).filter((k) => k > 0 && (SEA || k < 16));

/* THE DRIVER, as a bot (tests/lib/bot.mjs runLegs): its state in R (R.got: the kinds each input has played), F the
 * latest look. A.policy: a pad stretch inside romdev, which returns before a pointer play; A.once: that one play here. */
let F = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('th.')) o[n.slice(3)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
/* the old press: 2 frames released, 3 held, then released to `after` frames past the press's start + 2 */
function* press(button, after = 8) { yield* act([{ frames: 2 }, { ports: [pad(button)], frames: 3 }, { frames: after - 3 }]); }
function* point(x, y, after = 10) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), after)); }
const mine = (s) => s.turn === 0 && !s.over && !s.help && s.ntargets > 0;
function* settle(limit = 6000) { let s = st(); for (let n = 0; !mine(s) && !s.over && n < limit; n += 30) { yield* act([{ frames: 30 }]); s = st(); } return s; }
const lit = (s) => s.target_code.map((c, i) => ({ i, kind: c >= 0 ? Math.floor(c / 1000) : -1, a: c % 1000 })).filter((t) => t.kind > 0);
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
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
const needOf = (R) => (k) => (!R.got.pad.includes(k) ? 'pad' : !R.got.pointer.includes(k) ? 'pointer' : null);
let last = null;
function* choose(R, t, how) {
  const before = st();
  if (how === 'pad') {
    if (!(yield* padTo(t.i))) { note(R, false, `${A.gpu}: the pad reached choice ${t.i} (${A.KIND[t.kind]})`); return false; }
    yield* press('south', 12);
  } else {
    const x = before.tpx[2 * t.i], y = before.tpx[2 * t.i + 1];
    if (before.target !== t.i) yield* point(x, y); /* the first tap points at it, the second chooses */
    yield* point(x, y, 12);
  }
  const after = st();
  const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
  last = { before, after, counts };
  return after.hash !== before.hash && after[counts][t.kind] === before[counts][t.kind] + 1;
}
const shotName = (kd) => `${A.gpu}-move-${String(kd).padStart(2, '0')}-${A.KIND[kd].replace(/ /g, '-')}`;
function* main(A0, f, R) {
  F = f;
  const need = needOf(R), KIND = A.KIND, seed = A.seed, GPU = A.gpu;
  const allDone = () => A.KINDS.every((k) => !need(k));
  const got = (how, kd) => { if (!R.got[how].includes(kd)) R.got[how].push(kd); };
  for (; R.guard < 900; R.guard++) {
    let s = st();
    if (s.over || allDone()) break;
    if (!mine(s)) { if (A.once) return; yield* settle(); continue; }
    const t = lit(s);
    const cur = t.find((x) => x.i === s.target);
    const tradeHow = need(8) ?? need(9);
    if (s.trade_open || (tradeHow && R.tradedOn !== s.turns && t.some((x) => x.kind === TRADE) && !(cur && cur.kind < 100 && need(cur.kind)))) {
      /* a trade through the trade table: open it, then confirm each step the cursor is walked to, with one input */
      const how = tradeHow ?? 'pad', before = s;
      if (how === 'pointer' && A.policy) return;
      R.tradedOn = s.turns;
      if (!s.trade_open) {
        const door = t.find((x) => x.kind === TRADE);
        if (how === 'pad') { yield* padTo(door.i); yield* press('south', 12); }
        else { if (s.target !== door.i) yield* point(s.tpx[2 * door.i], s.tpx[2 * door.i + 1]); yield* point(s.tpx[2 * door.i], s.tpx[2 * door.i + 1], 12); }
        s = st();
      }
      for (let n = 0; s.trade_open && n < 14; n++) {
        if (how === 'pad') yield* press('south', 10);
        else yield* point(s.tpx[2 * s.target], s.tpx[2 * s.target + 1], 10);
        s = st();
      }
      if (s.trade_open) { yield* press('east', 10); s = st(); } /* nothing to trade: close the table */
      const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
      for (const kd of [8, 9])
        if (s[counts][kd] === before[counts][kd] + 1 && need(kd) === how) {
          note(R, s.hash !== before.hash && s.ui_presses > before.ui_presses, `${GPU} seed ${seed}: ${KIND[kd]} through the trade table with the ${how} changed the rules state and counted once`);
          got(how, kd);
          if (!need(kd)) yield { shot: shotName(kd) };
        }
      if (A.once) { R.guard++; return; }
      continue;
    }
    /* a sail: the ship (a step of the UI, the rules state unchanged), then where it goes, both with one input */
    const sailHow = need(SAIL);
    const inSail = t.some((x) => x.kind === SAIL) && !t.some((x) => x.kind !== SAIL && x.kind < 100);
    if (sailHow && (inSail || t.some((x) => x.kind === UI_SAIL)) && !(cur && cur.kind < 100 && cur.kind !== SAIL && need(cur.kind))) {
      if (sailHow === 'pointer' && A.policy) return;
      const before = s;
      if (!inSail) {
        const ship = t.find((x) => x.kind === UI_SAIL);
        if (sailHow === 'pad') { yield* padTo(ship.i); yield* press('south', 12); }
        else { if (s.target !== ship.i) yield* point(s.tpx[2 * ship.i], s.tpx[2 * ship.i + 1]); yield* point(s.tpx[2 * ship.i], s.tpx[2 * ship.i + 1], 12); }
        s = st();
        note(R, s.hash === before.hash && s.ui_presses === before.ui_presses + 1, `${GPU} seed ${seed}: picking a ship to sail with the ${sailHow} is a step of the UI (the rules state unchanged)`);
      }
      const dest = lit(s).find((x) => x.i === s.target && x.kind === SAIL) ?? lit(s).find((x) => x.kind === SAIL);
      if (!dest) { note(R, false, `${GPU} seed ${seed}: a picked ship shows where it may sail`); yield* press('east', 10); if (A.once) { R.guard++; return; } continue; }
      const ok = yield* choose(R, dest, sailHow);
      note(R, ok, `${GPU} seed ${seed}: sail with the ${sailHow} changed the rules state and counted once`);
      if (ok) got(sailHow, SAIL);
      if (ok && !need(SAIL)) yield { shot: `${GPU}-move-17-sail` };
      if (A.once) { R.guard++; return; }
      continue;
    }
    const moves = t.filter((x) => x.kind < 100);
    const pick = cur && cur.kind < 100 && need(cur.kind) ? cur : moves.find((x) => need(x.kind) && x.kind !== END) ?? (cur && cur.kind < 100 && cur.kind !== END ? cur : null) ?? moves.find((x) => x.kind === END) ?? moves[0];
    if (!pick) { yield* press('east', 10); continue; }
    const how = need(pick.kind) ?? 'pad';
    if (how === 'pointer' && A.policy) return;
    const ok = yield* choose(R, pick, how);
    if (need(pick.kind) === how) {
      note(R, ok, `${GPU} seed ${seed}: ${KIND[pick.kind]} with the ${how} changed the rules state and counted once`);
      if (ok) got(how, pick.kind);
      if (ok && !need(pick.kind)) yield { shot: shotName(pick.kind) };
    } else if (!ok) {
      note(R, false, `${GPU} seed ${seed}: ${KIND[pick.kind]} (choice ${pick.i}) with the ${how} did not land (cursor ${last?.before.target} -> ${last?.after.target}, phase ${last?.before.phase} -> ${last?.after.phase})`);
    }
    if (A.once) { R.guard++; return; }
  }
  R.done = true;
}
const BOT_SRC = [PAD_SRC, `let F = null; const st = ${st}; ${act} ${press} ${point} const mine = ${mine}; ${settle} const lit = ${lit}; ${padTo}`,
  `${note} const needOf = ${needOf}; let last = null; ${choose} const SAIL = ${SAIL}, UI_SAIL = ${UI_SAIL}, TRADE = ${TRADE}, END = ${END}; const shotName = ${shotName}; ${main}`].join('\n');

const got = { pad: [], pointer: [] };
const allDone = () => KINDS.every((k) => got.pad.includes(k) && got.pointer.includes(k));

async function match(seed) {
  const h = await openCart('tideholm', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  try {
    await h.command(`env TIDEHOLM_SEATS=p,c0,c0 TIDEHOLM_SEED=${seed} TIDEHOLM_FAST=1 TIDEHOLM_NEWCOMER=1 TIDEHOLM_MAP=${MAP}`);
    const P = await player(h, { prefixes: ['th.'] });
    const press = (button, after = 8) => P.press(button, after + 2, { lead: 2 });
    const mine = '(s) => s.turn === 0 && !s.over && !s.help && s.ntargets > 0';
    const settle = () => P.wait(`(s) => (${mine})(s) || s.over`, {}, { every: 30, maxFrames: 6000 });
    let s = await P.wait('(s) => s.help || s.turn === 0', {}, { every: 20, maxFrames: 600 });
    if (s.help) s = await press('south', 12);
    s = await settle();
    if (seed === SEEDS[0]) {
      /* CONTROL: a tap far from every choice (the empty table at the bottom left corner) */
      const b = s;
      await P.click(8, 712, 10);
      s = await P.click(8, 712, 12);
      const played = s.hash !== b.hash || s.pointer_kinds.some((v, i) => v !== b.pointer_kinds[i]);
      check(!played && s.pointer_picks === b.pointer_picks, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm under the how-to-play card */
      s = await press('north', 12);
      const up = s.help === 1, b2 = s;
      s = await press('south', 8);
      check(up && s.hash === b2.hash && s.pad_kinds.every((v, i) => v === b2.pad_kinds[i]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${up}): caught`);
      if (s.help) s = await press('south', 12);
      s = await settle();
    }
    const R0 = { got, guard: 0, tradedOn: -1, checks: [] };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu: GPU, seed, k: P.k, KIND, KINDS }, fields: P.fields, R: R0, shotDir: OUT, maxFrames: 400000 });
    for (const [ok, msg] of R.checks) check(ok, msg);
    got.pad = R.got.pad, got.pointer = R.got.pointer;
  } finally {
    await h.close();
  }
}

for (const seed of SEEDS) { if (allDone()) break; await match(seed); }
for (const kd of KINDS) check(got.pad.includes(kd) && got.pointer.includes(kd), `${GPU}: ${KIND[kd]} played on the pad (${got.pad.includes(kd)}) and with the pointer (${got.pointer.includes(kd)})`);
console.log(failed ? `${failed} failed` : 'tideholm moves: all passed');
process.exit(failed ? 1 : 0);
