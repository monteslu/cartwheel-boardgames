// Vinewright: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of that seat's
// moves of that kind, by that input, went up by one).
//
//   node tests/vinewright-moves.mjs [--gpu gl|webgpu] [--out out/vinewright]
//
// Seats: a person on pad 1 and an Easy computer, short waits, and the test deal (VINEWRIGHT_RICH=1: seat 1 starts
// with coins, grapes, wines, two orders, vine cards, a planted vine, the stone cellar and seven visitors, every card
// taken from its deck), so every kind of move comes up in a year or two. The test plays seat 1 as a player who wants
// to try everything: it takes the choice of a kind it still needs, or the action, dawn row or visitor whose panel leads
// to one, and otherwise the first choice. Each needed kind is entered with the input it still lacks: the pad (the d-pad
// toward the choice's point on screen, then confirm) or the pointer (a tap to point at it, a tap again to choose).
// Planting is two picks (the vine card, then its field), entered both with the same input. Up to three matches.
// CONTROLS that must fail: a tap on the table's edge away from every choice, and confirm on the pad while the
// how-to-play card is up, each run through the same "a move was played" check, which must find none.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs runLegs: input({op:'policy'}), one request a stretch of pad
// moves and computer turns); the policy op takes pads only, so each pointer move is played here (one input sequence a
// tap, its look in the same call). The opening and the controls are one sequence an action (tests/lib/play.mjs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { runLegs, PAD_SRC } from './lib/bot.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'vinewright-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/vinewright');
mkdirSync(OUT, { recursive: true });
const gi = argv.indexOf('--gpu');
const GPU = gi >= 0 ? argv[gi + 1] : 'webgpu';
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h: the move kinds a person makes (M_DRAW is chance), actions, phases
const KIND = ['dawn row', 'place a worker', 'pass', 'done', 'plant', 'build', 'harvest', 'make wine', 'fill an order', 'sell a grape', 'sell or buy a field',
  'play a visitor', 'visitor option', 'uproot', 'pour or sell a wine', 'give up a card', 'draw a visitor'];
const M = { WAKE: 0, PLACE: 1, PASS: 2, DONE: 3, PLANT: 4, BUILD: 5, HARVEST: 6, MAKE: 7, FILL: 8, SELLGRAPE: 9, FIELD: 10, VISIT: 11, OPTION: 12, UPROOT: 13, WINE: 14, DISCARD: 15, DECK: 16 };
const ACT = { VINE: 0, TOUR: 1, BUILD: 2, SVISIT: 3, SELL: 4, PLANT: 5, ORDER: 6, HARVEST: 7, TRAIN: 8, WVISIT: 9, MAKE: 10, FILL: 11, JOBS: 12, PLOUGH: 13 };
const S_PLOUGH = 2;
const PH_WAKE = 1, PH_PLACE = 2;
const LEADS = { [ACT.SELL]: [M.SELLGRAPE, M.FIELD, M.DONE], [ACT.PLANT]: [M.PLANT], [ACT.BUILD]: [M.BUILD], [ACT.SVISIT]: [M.VISIT, M.OPTION, M.UPROOT, M.DISCARD],
  [ACT.WVISIT]: [M.VISIT, M.OPTION, M.WINE, M.DISCARD], [ACT.HARVEST]: [M.HARVEST], [ACT.MAKE]: [M.MAKE], [ACT.FILL]: [M.FILL], [ACT.PLOUGH]: [M.UPROOT, M.HARVEST] };
const VIS_GIVES = { 8: [M.UPROOT, M.OPTION], 15: [M.DISCARD, M.OPTION], 28: [M.WINE], 36: [M.WINE], 30: [M.DISCARD, M.OPTION], 1: [M.OPTION], 24: [M.OPTION] };
// target_code (main.c): a move type * 10000 + a * 100 + b; a vine card to plant: 200000 + kind; put back: 210000
const decode = (c) => c >= 200000 ? { vine: c < 210000 ? c - 200000 : -1 } : { type: Math.floor(c / 10000), a: Math.floor((c % 10000) / 100), b: c % 100 };

/* THE DRIVER, as a bot (tests/lib/bot.mjs runLegs): its state in R (R.got: the kinds each input has played), F the
 * latest look. A.policy: a pad stretch inside romdev, which returns before a pointer move; A.once: that one move here. */
let F = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('game.')) o[n.slice(5)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, after = 8) { yield* act([{ frames: 2 }, { ports: [pad(button)], frames: 3 }, { frames: after - 3 }]); }
function* point(x, y, after = 10) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), after)); }
const mine = (s) => s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0;
function* settle(limit = 6000) { let s = st(); for (let n = 0; !mine(s) && !s.over && n < limit; n += 20) { yield* act([{ frames: 20 }]); s = st(); } return s; }
function* padTo(i) {
  let s = st();
  for (let n = 0; s.cursor !== i && n < 30; n++) {
    const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * i], ty = s.target_px[2 * i + 1];
    const dx = tx - cx, dy = ty - cy;
    let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
    if (n >= 15) dir = ['right', 'down', 'left', 'up'][n % 4]; /* a hop that went nowhere: walk the table */
    yield* press(dir, 6);
    s = st();
  }
  return s.cursor === i;
}
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
let last = null;
function* enter(i, how) {
  const before = st();
  if (how === 'pad') {
    if (!(yield* padTo(i))) return { ok: false, before, after: st() };
    yield* press('south', 12);
  } else {
    const x = before.target_px[2 * i], y = before.target_px[2 * i + 1];
    if (before.cursor !== i) yield* point(x, y);
    yield* point(x, y, 12);
  }
  return { ok: true, before, after: st() };
}
/* choose target i with `how`; a vine card first, then its field; true when a move of that type landed with that input */
function* choose(i, how, type, vine) {
  const first = st();
  if (vine) {
    const r = yield* enter(i, how);
    if (!r.ok || r.after.mode !== 1) return false;
    const ts = Array.from({ length: r.after.ntargets }, (_, j) => ({ j, ...decode(r.after.target_code[j]) }));
    const field = ts.find((x) => x.type === M.PLANT);
    if (!field) return false;
    yield* enter(field.j, how);
  } else yield* enter(i, how);
  const after = st();
  const counts = how === 'pad' ? 'pad_types' : 'pointer_types';
  last = { before: first, after, counts, type };
  return after.state_hash !== first.state_hash && after[counts][type] === first[counts][type] + 1;
}
function* main(A0, f, R) {
  F = f;
  const GPU = A.gpu, seed = A.seed;
  const need = (type) => (!R.got.pad.includes(type) ? 'pad' : !R.got.pointer.includes(type) ? 'pointer' : null);
  const allDone = () => KIND.every((_, t) => !need(t));
  for (; R.guard < 700; R.guard++) {
    let s = st();
    if (s.over || allDone()) break;
    if (!mine(s)) { if (A.once) return; yield* settle(); continue; }
    const t = Array.from({ length: s.ntargets }, (_, i) => ({ i, ...decode(s.target_code[i]) }));
    const moves = t.filter((x) => x.type !== undefined);
    let pick = null;
    // a needed kind on the table now (pass and done last: they end a turn or a step)
    pick = moves.find((x) => x.type !== M.PASS && x.type !== M.DONE && need(x.type));
    if (!pick && need(M.PLANT)) pick = t.find((x) => x.vine >= 0);
    // a visitor whose panel leads to a needed kind
    if (!pick) pick = moves.find((x) => x.type === M.VISIT && (VIS_GIVES[x.a] || []).some((y) => need(y)));
    // an action whose panel leads to a needed kind
    if (!pick && s.phase === PH_PLACE) {
      pick = moves.find((x) => x.type === M.PLACE && x.a === ACT.PLOUGH && need(M.UPROOT));
      pick ??= moves.find((x) => x.type === M.PLACE && (LEADS[x.a] || []).some((y) => need(y)) && !(x.a === ACT.SELL && !need(M.SELLGRAPE) && !need(M.FIELD) && !need(M.DONE)));
      if (!pick && need(M.UPROOT)) pick = moves.find((x) => x.type === M.PLACE && x.a === ACT.BUILD);
    }
    if (!pick && s.phase === PH_WAKE && need(M.DECK)) pick = moves.find((x) => x.type === M.WAKE && x.a === 4);
    if (!pick && moves.some((x) => x.type === M.BUILD) && need(M.UPROOT)) pick = moves.find((x) => x.type === M.BUILD && x.a === S_PLOUGH);
    if (!pick && need(M.DONE)) pick = moves.find((x) => x.type === M.DONE);
    if (!pick && need(M.PASS)) pick = moves.find((x) => x.type === M.PASS);
    /* still needing wine made or an order filled: winter work. In summer pass early (workers kept for winter); in
     * winter harvest so there are grapes */
    if (!pick && s.phase === PH_PLACE && (need(M.MAKE) || need(M.FILL))) {
      if (s.season === 1) pick = moves.find((x) => x.type === M.PASS);
      else pick = moves.find((x) => x.type === M.PLACE && x.a === ACT.HARVEST) ?? moves.find((x) => x.type === M.PLACE && x.a === ACT.ORDER);
    }
    pick ??= moves.find((x) => x.type !== M.PASS) ?? moves[0] ?? t[0];
    const type = pick.vine >= 0 ? M.PLANT : pick.type;
    const how = need(type) ?? 'pad';
    if (how === 'pointer' && A.policy) return;
    const ok = yield* choose(pick.i, how, type, pick.vine >= 0);
    if (need(type) === how) {
      note(R, ok, `${GPU} seed ${seed}: ${KIND[type]} with the ${how} changed the rules state and counted once`);
      if (ok && !R.got[how].includes(type)) R.got[how].push(type);
      if (ok && !need(type)) yield { shot: `${GPU}-move-${String(type).padStart(2, '0')}-${KIND[type].replace(/ /g, '-')}` };
    } else if (!ok) {
      const d = last && last.after[last.counts].map((v, ty) => v - last.before[last.counts][ty]).map((v, ty) => v ? `${KIND[ty]} +${v}` : '').filter(Boolean).join(', ');
      note(R, false, `${GPU} seed ${seed}: ${KIND[type]} (choice ${pick.i}) with the ${how} did not land (cursor ${last?.before.cursor} -> ${last?.after.cursor}, counted: ${d || 'nothing'}, phase ${last?.before.phase} -> ${last?.after.phase})`);
    }
    if (A.once) { R.guard++; return; }
  }
  R.done = true;
}
const BOT_SRC = [PAD_SRC, `const KIND = ${JSON.stringify(KIND)}, M = ${JSON.stringify(M)}, ACT = ${JSON.stringify(ACT)}, S_PLOUGH = ${S_PLOUGH}, PH_WAKE = ${PH_WAKE}, PH_PLACE = ${PH_PLACE};`,
  `const LEADS = ${JSON.stringify(LEADS)}, VIS_GIVES = ${JSON.stringify(VIS_GIVES)}; const decode = ${decode};`,
  `let F = null; const st = ${st}; ${act} ${press} ${point} const mine = ${mine}; ${settle} ${padTo} ${note} let last = null; ${enter} ${choose} ${main}`].join('\n');

const got = { pad: [], pointer: [] };
const allDone = () => KIND.every((_, t) => got.pad.includes(t) && got.pointer.includes(t));

async function match(seed) {
  const h = await openCart('vinewright', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  try {
    await h.command(`env VINEWRIGHT_SEATS=p,c0 VINEWRIGHT_SEED=${seed} VINEWRIGHT_FAST=1 VINEWRIGHT_RICH=1`);
    const P = await player(h, { prefixes: ['game.'] });
    const press = (button, after = 8) => P.press(button, after + 2, { lead: 2 });
    const settle = () => P.wait('(s) => (s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0) || s.over', {}, { every: 20, maxFrames: 6000 });
    let s = await settle();
    if (seed === 21) {
      /* CONTROL: a tap on the table's edge, away from every choice */
      const b = s;
      await P.click(8, 700, 10);
      s = await P.click(8, 700, 12);
      const played = s.state_hash !== b.state_hash || s.pointer_types.some((v, t) => v !== b.pointer_types[t]);
      check(!played, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm on the pad under the how-to-play card */
      s = await press('north', 12);
      const helpUp = s.help === 1;
      const b2 = s;
      s = await press('south', 6);
      check(helpUp && s.state_hash === b2.state_hash && s.pad_types.every((v, t) => v === b2.pad_types[t]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${helpUp}): caught`);
      if (s.help) s = await press('south', 12);
      s = await settle();
    }
    const R0 = { got, guard: 0, checks: [] };
    const { R, fields } = await runLegs(h, { src: BOT_SRC, args: { gpu: GPU, seed, k: P.k }, fields: P.fields, R: R0, shotDir: OUT, maxFrames: 400000 });
    for (const [ok, msg] of R.checks) check(ok, msg);
    got.pad = R.got.pad, got.pointer = R.got.pointer;
    s = P.map(fields);
    console.log(`match ${seed} ended: over ${s.over}, year ${s.year}, phase ${s.phase}, turn ${s.turn}, busy ${s.busy}, targets ${s.ntargets}`);
  } finally {
    await h.close();
  }
}

for (let seed = 21; seed <= 23 && !allDone(); seed++) await match(seed);
for (let t = 0; t < KIND.length; t++) check(got.pad.includes(t) && got.pointer.includes(t), `${GPU}: ${KIND[t]} played on the pad (${got.pad.includes(t)}) and with the pointer (${got.pointer.includes(t)})`);
console.log(failed ? `${failed} failed` : 'vinewright moves: all passed');
process.exit(failed ? 1 : 0);
