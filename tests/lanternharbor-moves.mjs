// Lantern Harbor: every kind of move played through the real UI through romdev, each once on the pad and once with
// the pointer, and each checked against the rules (the match's state hash moved, and the game's count of that seat's
// moves of that kind, by that input, went up by one).
//
//   node tests/lanternharbor-moves.mjs [--gpu gl|webgpu] [--out out/lanternharbor]
//
// Seats: a person on pad 1 and an Easy computer, short waits. The test plays seat 1 as a player who wants to try
// everything: it takes the job whose phase offers a kind of move it still needs, buys and staffs the seed shed and the
// private jetty (their moves come only with them), and otherwise picks the first choice. Each needed kind is entered
// with the input it still lacks: the pad (the d-pad toward the choice's point on screen, then confirm) or the pointer
// (a tap to point at it, a tap again to choose). Up to four matches (seeds 11..14) until every kind has both.
// CONTROLS that must fail: a tap on open water away from every choice, and confirm on the pad while the
// how-to-play card is up, each run through the same "a move was played" check, which must find none.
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
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lanternharbor-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/lanternharbor');
mkdirSync(OUT, { recursive: true });
const gi = argv.indexOf('--gpu');
const GPU = gi >= 0 ? argv[gi + 1] : 'webgpu';
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h: move kinds, jobs, the two buildings that bring a kind of move with them
const KIND = ['pass', 'job', 'take plot', 'stone pit', 'hidden plot', 'call back', 'staff plot', 'staff building', 'build', 'extra good', 'sell', 'load', 'jetty'];
const M = { PASS: 0, ROLE: 1, TAKE: 2, STONE: 3, SEED: 4, REARRANGE: 5, PLACE_PLOT: 6, PLACE_BLD: 7, BUILD: 8, EXTRA: 9, SELL: 10, LOAD: 11, JETTY: 12 };
const B_SEED_SHED = 7, B_JETTY = 17;
const ROLE_FOR = { [M.TAKE]: 0, [M.STONE]: 0, [M.SEED]: 0, [M.REARRANGE]: 1, [M.PLACE_PLOT]: 1, [M.PLACE_BLD]: 1, [M.BUILD]: 2, [M.EXTRA]: 3, [M.SELL]: 4, [M.LOAD]: 5, [M.JETTY]: 5 };
const PH_PICK = 0, PH_BUILD = 3;
// target_code (main.c): a move type * 100 + a * 4 + b; a good to load 2000 + good; put back 2100
const decode = (c) => c >= 2000 ? { good: c < 2100 ? c - 2000 : -1 } : { type: Math.floor(c / 100), a: Math.floor((c % 100) / 4), b: c % 4 };

const done = { pad: new Set(), pointer: new Set() };
const need = (type) => !done.pad.has(type) ? 'pad' : !done.pointer.has(type) ? 'pointer' : null;
const allDone = () => KIND.every((_, t) => !need(t));

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run in romdev's sandbox (a policy leg) or here (a
 * pointer play: the policy op takes pads only). F is the latest look; the match's state lives in R (JSON). */
let F = null, RR = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('game.')) o[n.slice(5)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
/* the old press: the button at +2 for 3 frames, the run to +2+after */
function* press(button, after = 8) { yield* act(pressSteps(button, after + 2)); }
function* point(x, y, after = 10) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), after)); }
const bneed = (type) => !RR.dn.pad.includes(type) ? 'pad' : !RR.dn.pointer.includes(type) ? 'pointer' : null;
const ballDone = () => KIND.every((_, t) => !bneed(t));
const mine = (s) => s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0;
function note(ok, msg) { RR.checks.push([ok ? 1 : 0, msg]); return ok; }
function* settle(limit = 3000) { let s = st(); for (let n = 0; !mine(s) && !s.over && n < limit; n += 20) { yield* act([{ frames: 20 }]); s = st(); } return s; }
/* the pad: the d-pad toward target i's point until the cursor is on it */
function* padTo(i) {
  let s = st();
  for (let n = 0; s.cursor !== i && n < 24; n++) {
    const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * i], ty = s.target_px[2 * i + 1];
    const dx = tx - cx, dy = ty - cy;
    let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
    if (n >= 12) dir = ['right', 'down', 'left', 'up'][n % 4]; /* a hop that went nowhere: walk the table */
    yield* press(dir, 6);
    s = st();
  }
  return s.cursor === i;
}
/* choose target i with how ('pad' | 'pointer'); returns whether a move of that type landed with that input */
function* choose(i, how, type) {
  const before = st();
  if (how === 'pad') {
    if (!(yield* padTo(i))) { note(false, `${A.gpu}: the pad reached choice ${i} (${KIND[type] ?? 'a good'})`); return false; }
    yield* press('south', 12);
  } else {
    const x = before.target_px[2 * i], y = before.target_px[2 * i + 1];
    /* a tap on the choice the cursor already holds plays it at once; on another, it points there first */
    if (before.cursor !== i) yield* point(x, y);
    yield* point(x, y, 12);
  }
  const after = st();
  if (type === undefined) return after.mode === 1; /* a good picked to load: the boats are offered next */
  const counts = how === 'pad' ? 'pad_types' : 'pointer_types';
  RR.last = { before: { cursor: before.cursor, phase: before.phase, c: before[counts] }, after: { cursor: after.cursor, phase: after.phase, c: after[counts] } };
  return after.state_hash !== before.state_hash && after[counts][type] === before[counts][type] + 1;
}
function* play(pick, how) {
  const wasNeed = pick.type !== undefined ? bneed(pick.type) : null;
  const ok = yield* choose(pick.i, how, pick.type);
  if (ok && pick.type === M.BUILD && pick.a === B_JETTY) RR.jetty = true;
  if (pick.type !== undefined && wasNeed === how) {
    note(ok, `${A.gpu} seed ${A.seed}: ${KIND[pick.type]} with the ${how} changed the rules state and counted once`);
    if (ok) RR.dn[how].push(pick.type);
    if (ok && !bneed(pick.type)) yield { shot: `${A.gpu}-move-${String(pick.type).padStart(2, '0')}-${KIND[pick.type].replace(/ /g, '-')}` };
  } else if (!ok && pick.type !== undefined) {
    const L = RR.last;
    const d = L && L.after.c.map((v, ty) => v - L.before.c[ty]).map((v, ty) => v ? `${KIND[ty]} +${v}` : '').filter(Boolean).join(', ');
    note(false, `${A.gpu} seed ${A.seed}: ${KIND[pick.type]} (choice ${pick.i}) with the ${how} did not land (cursor ${L && L.before.cursor} -> ${L && L.after.cursor}, counted: ${d || 'nothing'}, phase ${L && L.before.phase} -> ${L && L.after.phase})`);
  }
}
function* matchMain() {
  const R = RR;
  /* a pointer play (A.once): that one choice here; the settle after it runs in the next policy leg */
  if (A.once) { const p = R.pending; R.pending = null; yield* play(p.pick, p.how); return; }
  for (; R.guard < 400; R.guard++) {
    const s = st();
    if (s.over || ballDone()) break;
    if (!mine(s)) { yield* settle(); continue; }
    const need = bneed;
    const t = Array.from({ length: s.ntargets }, (_, i) => ({ i, ...decode(s.target_code[i]) }));
    const moves = t.filter((x) => x.type !== undefined);
    let pick = null, how = 'pad';
    const want = (x) => x.type !== undefined && need(x.type);
    /* a needed kind on the table now */
    pick = moves.find((x) => x.type !== undefined && x.type !== M.PASS && want(x));
    /* the buildings that bring the hidden plot and the jetty, and a place in them */
    pick ??= moves.find((x) => (x.type === M.BUILD || x.type === M.PLACE_BLD) && ((x.a === B_SEED_SHED && need(M.SEED)) || (x.a === B_JETTY && need(M.JETTY))));
    /* saving for the private jetty: no other building while it is still needed */
    if (!pick && s.phase === PH_BUILD && need(M.JETTY)) pick = moves.find((x) => x.type === M.PASS);
    /* a job whose phase offers a needed kind; with only the jetty left, the jobs that raise, staff and pay for it */
    if (!pick && s.phase === PH_PICK) {
      const others = KIND.some((_, ty) => ty !== M.JETTY && need(ty));
      const order = others ? [...new Set(KIND.map((_, ty) => need(ty) && ROLE_FOR[ty] !== undefined ? ROLE_FOR[ty] : -1))] : R.jetty ? [1, 5, 4, 6, 3, 2, 0] : [2, 4, 6, 1, 5, 3, 0];
      for (const r of order) if (!pick) pick = moves.find((x) => x.type === M.ROLE && x.a === r);
    }
    /* a good to load when a boat or the jetty is needed */
    if (!pick && s.mode === 0 && t.some((x) => x.good >= 0) && (need(M.LOAD) || need(M.JETTY))) pick = t.find((x) => x.good >= 0);
    if (!pick && need(M.PASS)) pick = moves.find((x) => x.type === M.PASS);
    pick ??= moves[0] ?? t.find((x) => x.good >= 0) ?? t[0];
    if (pick.type !== undefined) how = need(pick.type) ?? 'pad';
    else how = s.mode === 0 ? 'pad' : 'pointer';
    if (how === 'pointer' && A.policy) { R.pending = { pick, how }; R.guard++; return; }
    yield* play(pick, how);
    yield* settle();
  }
  R.done = true;
}
function* main(A0, f, R) { F = f; RR = R; yield* matchMain(); }

const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, M = ${JSON.stringify(M)}, B_SEED_SHED = ${B_SEED_SHED}, B_JETTY = ${B_JETTY}, ROLE_FOR = ${JSON.stringify(ROLE_FOR)}, PH_PICK = ${PH_PICK}, PH_BUILD = ${PH_BUILD};`,
  `const decode = ${decode};`,
  PAD_SRC,
  `let F = null, RR = null; const st = ${st}; const bneed = ${bneed}; const ballDone = ${ballDone}; const mine = ${mine};`,
  act, press, point, note, settle, padTo, choose, play, matchMain, main,
].join('\n');

async function match(seed) {
  const h = await openCart('lanternharbor', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const MINE = '(s) => (s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0) || !!s.over';
  try {
    await h.command(`env LANTERNHARBOR_SEATS=p,c0 LANTERNHARBOR_SEED=${seed} LANTERNHARBOR_FAST=1`);
    const d = await looker(h, ['game.'], { strip: 'game.' });
    let s = await d.until(MINE, { every: 20, limit: 3000 });
    if (seed === 11) {
      /* CONTROL: a tap on open water (top left, away from every choice) */
      const b = s;
      await d.tap(Math.round(20 * k), Math.round(20 * k), 10);
      s = await d.tap(Math.round(20 * k), Math.round(20 * k), 12);
      const played = s.state_hash !== b.state_hash || s.pointer_types.some((v, t) => v !== b.pointer_types[t]);
      check(!played && s.pointer_picks === b.pointer_picks, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}, pointer picks ${b.pointer_picks} -> ${s.pointer_picks}): caught`);
      /* CONTROL: confirm on the pad under the how-to-play card */
      s = await d.press('north', 12, 2); /* how_to_play */
      const helpUp = s.help === 1;
      const b2 = s;
      s = await d.press('south', 6, 2);
      check(helpUp && s.state_hash === b2.state_hash && s.pad_types.every((v, t) => v === b2.pad_types[t]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${helpUp}): caught`);
      if (s.help) s = await d.press('south', 12, 2);
      s = await d.until(MINE, { every: 20, limit: 3000 });
    }
    const R0 = { dn: { pad: [...done.pad], pointer: [...done.pointer] }, guard: 0, checks: [], pending: null, last: null, jetty: false };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu: GPU, seed, k }, fields: d.names, R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    for (const how of ['pad', 'pointer']) for (const kd of R.dn[how]) done[how].add(kd);
  } finally {
    await h.close();
  }
}

for (let seed = 11; seed <= 14 && !allDone(); seed++) await match(seed);
for (let t = 0; t < KIND.length; t++) check(done.pad.has(t) && done.pointer.has(t), `${GPU}: ${KIND[t]} played on the pad (${done.pad.has(t)}) and with the pointer (${done.pointer.has(t)})`);
console.log(failed ? `${failed} failed` : 'lanternharbor moves: all passed');
process.exit(failed ? 1 : 0);
