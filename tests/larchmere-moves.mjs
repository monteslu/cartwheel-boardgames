// Larchmere: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of that seat's
// moves of that kind, by that input, went up by one). A move is one to three picks (a die, then what it does, then
// for a build the space); the picks before the last are made with the same input as the last.
//
//   node tests/larchmere-moves.mjs [--gpu gl|webgpu] [--out out/larchmere]
//
// Seats: a person on pad 1 and an Easy computer, short waits. The test plays seat 1 as a player who wants to try
// everything: it builds barges while crates wait at a quay (the quay choice comes only then) and workshops that
// offer a free pick (it may leave it), sells for silver to buy from the market, and ends a turn with silver left
// once. Up to six matches (seeds 21..26) until every kind has both inputs.
// CONTROLS that must fail: a tap on the table away from every choice, and confirm on the pad while the how-to-play
// card is up, each run through the same "a move was played" check, which must find none.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs runLegs: input({op:'policy'}), one request a stretch of pad
// picks and computer turns); the policy op takes pads only, so each pointer pick is played here (one input sequence a
// tap, its look in the same call). The opening and the controls are one sequence an action (tests/lib/play.mjs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { runLegs, PAD_SRC } from './lib/bot.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'larchmere-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/larchmere');
mkdirSync(OUT, { recursive: true });
const gi = argv.indexOf('--gpu');
const GPU = gi >= 0 ? argv[gi + 1] : 'webgpu';
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h: move kinds, phases, tiles
const KIND = ['take', 'build', 'sell', 'hire', 'buy', 'quay', 'leave', 'end turn'];
const M = { TAKE: 0, BUILD: 1, SELL: 2, HIRE: 3, BUY: 4, QUAY: 5, SKIP: 6, DONE: 7 };
const ST_ACT = 3;
const T_CRAFT0 = 1, T_BARGE = 21;
const EFFECT_SHOPS = new Set([0, 1, 2, 3, 7].map((w) => T_CRAFT0 + w)); /* wharf, joinery, chapel, drovers' yard, moot hall */
// target_code (main.c): a move type * 10000 + a * 1000 + b * 100 + c; a die 90000 + die; a stored tile 91000 + slot; put back 92000
const decode = (c) => c >= 92000 ? { back: true } : c >= 91000 ? { store: c - 91000 } : c >= 90000 ? { die: c - 90000 }
  : { type: Math.floor(c / 10000), a: Math.floor((c % 10000) / 1000), b: Math.floor((c % 1000) / 100), c: c % 100 };

/* THE DRIVER, as a bot (tests/lib/bot.mjs runLegs): its state in R (R.got: the kinds each input has played, R.start:
 * the state before a move's first pick), F the latest look. A.policy: a pad stretch inside romdev, which returns before
 * a pointer pick; A.once: that one pick here. */
let F = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('game.')) o[n.slice(5)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, after = 8) { yield* act([{ frames: 2 }, { ports: [pad(button)], frames: 3 }, { frames: after - 3 }]); }
function* point(x, y, after = 10) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), after)); }
const mine = (s) => s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0;
function* settle(limit = 4000) { let s = st(); for (let n = 0; !mine(s) && !s.over && n < limit; n += 20) { yield* act([{ frames: 20 }]); s = st(); } return s; }
function* padTo(i) {
  let s = st();
  for (let n = 0; s.cursor !== i && n < 30; n++) {
    const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * i], ty = s.target_px[2 * i + 1];
    const dx = tx - cx, dy = ty - cy;
    let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
    if (n >= 14) dir = ['right', 'down', 'left', 'up'][n % 4];
    yield* press(dir, 6);
    s = st();
  }
  return s.cursor === i;
}
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
/* one pick: target i with `how`; returns the state after */
function* pickOne(R, i, how) {
  const before = st();
  if (how === 'pad') {
    if (!(yield* padTo(i))) { note(R, false, `${A.gpu}: the pad reached choice ${i}`); return null; }
    yield* press('south', 12);
  } else {
    const x = before.target_px[2 * i], y = before.target_px[2 * i + 1];
    if (before.cursor !== i) yield* point(x, y);
    yield* point(x, y, 12);
  }
  return st();
}
function* main(A0, f, R) {
  F = f;
  const GPU = A.gpu, seed = A.seed;
  const need = (type) => (!R.got.pad.includes(type) ? 'pad' : !R.got.pointer.includes(type) ? 'pointer' : null);
  const allDone = () => KIND.every((_, t) => !need(t));
  for (; R.guard < 900; R.guard++) {
    let s = st();
    if (s.over || allDone()) break;
    if (!mine(s)) { if (A.once) return; yield* settle(); continue; }
    const t = Array.from({ length: s.ntargets }, (_, i) => ({ i, ...decode(s.target_code[i]) }));
    const moves = t.filter((x) => x.type !== undefined);
    const has = (ty) => moves.find((x) => x.type === ty);
    let choice = null;
    if (s.phase !== ST_ACT && s.mode === 0) { /* an effect: a quay, a free pick or leave it */
      choice = (need(M.QUAY) && has(M.QUAY)) || (need(M.SKIP) && has(M.SKIP)) || moves.find((x) => x.type !== M.SKIP) || moves[0];
      if (choice.type === M.SKIP && !need(M.SKIP) && moves.length > 1) choice = moves.find((x) => x.type !== M.SKIP);
    } else if (s.mode === 0) { /* a die, the market, or the end of the turn */
      if (need(M.BUY) && has(M.BUY)) choice = has(M.BUY);
      else if (need(M.DONE) && has(M.DONE)) choice = has(M.DONE);
      else if (has(M.DONE) && !t.some((x) => x.die !== undefined)) choice = has(M.BUY) || has(M.DONE);
      else choice = t.find((x) => x.die !== undefined) || moves[0];
    } else if (s.mode === 1) { /* what the die does */
      const stores = t.filter((x) => x.store !== undefined);
      const goodStore = stores.find((x) => (s.store[x.store] === T_BARGE && s.quays > 0 && need(M.QUAY)) || (EFFECT_SHOPS.includes(s.store[x.store]) && need(M.SKIP)));
      choice = goodStore || (need(M.SELL) && has(M.SELL)) || (need(M.BUILD) && stores[0]) || (need(M.TAKE) && has(M.TAKE)) || (need(M.HIRE) && has(M.HIRE))
        || (need(M.BUY) && has(M.SELL)) || stores[0] || has(M.TAKE) || has(M.SELL) || has(M.HIRE) || t[0];
    } else { /* a space: the one the cursor is on (its ghost and points shown), once pictured */
      choice = moves.find((x) => x.i === s.cursor) || moves[0] || t[0];
      if (!R.spaceShot && !(A.policy && choice.type !== undefined && need(choice.type) === 'pointer')) { yield { shot: `${GPU}-space-preview` }; R.spaceShot = true; }
    }
    const how = choice.type !== undefined ? need(choice.type) ?? 'pad' : 'pad'; /* the last pick decides the input counted */
    if (how === 'pointer' && A.policy) return;
    if (R.start === null) R.start = st();
    const after = yield* pickOne(R, choice.i, how);
    if (!after) { R.start = null; if (A.once) { R.guard++; return; } continue; }
    if (choice.type !== undefined) {
      const start = R.start;
      const counts = how === 'pad' ? 'pad_types' : 'pointer_types';
      const ok = after.state_hash !== start.state_hash && after[counts][choice.type] === start[counts][choice.type] + 1;
      if (need(choice.type) === how) {
        note(R, ok, `${GPU} seed ${seed}: ${KIND[choice.type]} with the ${how} changed the rules state and counted once`);
        if (ok && !R.got[how].includes(choice.type)) R.got[how].push(choice.type);
        if (ok && !need(choice.type)) yield { shot: `${GPU}-move-${choice.type}-${KIND[choice.type].replace(/ /g, '-')}` };
      } else if (!ok) note(R, false, `${GPU} seed ${seed}: ${KIND[choice.type]} with the ${how} did not land (mode ${start.mode} -> ${after.mode})`);
      R.start = null;
    }
    if (A.once) { R.guard++; return; }
  }
  R.done = true;
}
const BOT_SRC = [PAD_SRC, `const KIND = ${JSON.stringify(KIND)}, M = ${JSON.stringify(M)}, ST_ACT = ${ST_ACT}, T_BARGE = ${T_BARGE}, EFFECT_SHOPS = ${JSON.stringify([...EFFECT_SHOPS])}; const decode = ${decode};`,
  `let F = null; const st = ${st}; ${act} ${press} ${point} const mine = ${mine}; ${settle} ${padTo} ${note} ${pickOne} ${main}`].join('\n');

const got = { pad: [], pointer: [] };
const allDone = () => KIND.every((_, t) => got.pad.includes(t) && got.pointer.includes(t));

async function match(seed) {
  const h = await openCart('larchmere', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  try {
    await h.command(`env LARCHMERE_SEATS=p,c0 LARCHMERE_SEED=${seed} LARCHMERE_FAST=1`);
    const P = await player(h, { prefixes: ['game.'] });
    const press = (button, after = 8) => P.press(button, after + 2, { lead: 2 });
    const settle = () => P.wait('(s) => (s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0) || s.over', {}, { every: 20, maxFrames: 4000 });
    let s = await settle();
    if (seed === 21) {
      /* CONTROL: a tap on the table away from every choice (the far left edge of the cloth) */
      const b = s;
      await P.click(6, 360, 10);
      s = await P.click(6, 360, 12);
      const played = s.state_hash !== b.state_hash || s.pointer_types.some((v, t) => v !== b.pointer_types[t]);
      check(!played && s.mode === b.mode, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm on the pad under the how-to-play card */
      s = await press('north', 12);
      const helpUp = s.help === 1, b2 = s;
      s = await press('south', 6);
      check(helpUp && s.state_hash === b2.state_hash && s.pad_types.every((v, t) => v === b2.pad_types[t]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${helpUp}): caught`);
      if (s.help) s = await press('south', 12);
      s = await settle();
    }
    const R0 = { got, guard: 0, start: null, spaceShot: false, checks: [] };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu: GPU, seed, k: P.k }, fields: P.fields, R: R0, shotDir: OUT, maxFrames: 400000 });
    for (const [ok, msg] of R.checks) check(ok, msg);
    got.pad = R.got.pad, got.pointer = R.got.pointer;
  } finally {
    await h.close();
  }
}

for (let seed = 21; seed <= 26 && !allDone(); seed++) await match(seed);
for (let t = 0; t < KIND.length; t++) check(got.pad.includes(t) && got.pointer.includes(t), `${GPU}: ${KIND[t]} played on the pad (${got.pad.includes(t)}) and with the pointer (${got.pointer.includes(t)})`);
console.log(failed ? `${failed} failed` : 'larchmere moves: all passed');
process.exit(failed ? 1 : 0);
