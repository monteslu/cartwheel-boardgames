// Bolt Haulers through romdev: a newcomer plays a whole game against an Easy crew with the pad alone, and again with
// the pointer alone, using only what the table offers (the targets it lights, the cursor's suggested start, the option
// plaques and their labels). Every kind of move goes through each input at least once: take a tile, bolt it on, scrap
// it, lock the hull, charge twin modules, yes, no, land on a moon; and the pad turns a tile and puts one back.
// After each move the rules state must show it (bh.kinds_pad / bh.kinds_pointer, the move count). The game must end
// with a legal winner.
//
//   node tests/bolthaulers-play.mjs [--gpu gl|webgpu|gl,webgpu] [--input pad|pointer|pad,pointer] [--out out/bolthaulers-play]
//
// CONTROL that must fail: BOLTHAULERS_TEST_HIDE=scrap (the rules allow scrapping but the table never offers it to a
// person): the newcomer never scraps, so the every-kind check fails. The control runs on the pad until the end of the
// first round.
// The newcomer runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'})): the pad game is one request; the
// pointer game stops for each pointer play and plays its taps here as one input sequence with its look
// (tests/lib/tapleg.mjs; the policy op takes pads only in romdev 0.159.0). The two taps of a choice (the cursor there,
// then choose) go in one sequence; a tap that did not move the cursor shows as a choice that played nothing.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC } from './lib/bot.mjs';
import { runTapLegs } from './lib/tapleg.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'bolthaulers-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/bolthaulers-play'));
const INPUTS = opt('--input', 'pad,pointer').split(',');
const SEED = opt('--seed', '3');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

// targets (game.h)
const YARD = 8, CELLS = 35, TG_YARD = 0, TG_CELL = 8, TG_LOCK = TG_CELL + 4 * CELLS, TG_SCRAP = TG_LOCK + 1, TG_TURN = TG_LOCK + 2, TG_OPT = TG_LOCK + 3;
// move kinds (rules.h)
const K = { pick: 1, pass: 2, place: 3, scrap: 4, charge: 5, yes: 6, no: 7, moon: 8 };
const ALL = Object.values(K).reduce((m, k) => m | (1 << k), 0);
// tile kinds
const KIND = { engine2: 3, cannon2: 5, battery: 7 };
const P_PICK = 0, P_PLACE = 1, P_DECIDE = 4;

/* THE NEWCOMER, as a bot (tests/lib/bot.mjs, tests/lib/tapleg.mjs): F is the latest look; state in R. A pointer play
 * sets R.tap and returns, with R.wait saying where to go on from on the look after the taps. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('bh.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
const on = (s, t) => ((s.enabled[t >> 5] >>> (t & 31)) & 1) === 1;
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
function* shot(R, name) { if (!A.control && R.shots < 6) { R.shots++; F = yield { shot: `${A.tag}-${name}`, steps: [{ frames: 1 }] }; } }
/* a pointer play on target t: one tap, or two (the cursor there, then choose); the very first is preceded by the hovers:
 * the pointer resting on an empty corner (no tooltip, the control) and on the target (its tooltip) */
function tapPlay(R, t, twice, wait) {
  const s = st();
  const x = Math.round(s.target_px[2 * t] * A.k), y = Math.round(s.target_px[2 * t + 1] * A.k);
  R.tap = { steps: twice ? [...tapSteps(x, y, 6), ...tapSteps(x, y, 6)] : tapSteps(x, y, 6) };
  if (!R.hoverAsked) {
    R.hoverAsked = true;
    R.hoverTarget = t;
    R.tap.hovers = [[Math.round(1278 * A.k), Math.round(718 * A.k)], [x, y]];
    R.tap.hoverFields = ['bk.tip_focus', 'bk.tip_pointer'];
  }
  R.wait = wait;
}
function* walk(t) {
  for (let n = 0; n < 24; n++) {
    const s = st();
    if (s.cursor === t) return true;
    const px = s.target_px, c = s.cursor;
    const dx = px[2 * t] - px[2 * c], dy = px[2 * t + 1] - px[2 * c + 1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    yield* press(order[0]);
    if (st().cursor === c) yield* press(order[1]);
  }
  return st().cursor === t;
}
/* choose target t: the pad walks there and confirms ('done'); the pointer asks for its taps ('tap') */
function* choose(R, t, w) {
  if (A.input === 'pad') {
    if (!(yield* walk(t))) { R.err = `${A.tag}: the cursor cannot reach target ${t}`; return 'err'; }
    yield* press('south');
    return 'done';
  }
  tapPlay(R, t, st().cursor !== t, { kind: 'choose', before: w.before, phase: w.phase });
  return 'tap';
}
function finish(R, before, phase) {
  const a = st();
  if (a.moves > before) R.moves++;
  else if (!(phase === P_PLACE && !R.undid)) R.err = `${A.tag}: the choice in phase ${phase} played nothing (moves ${before})`;
}
/* the tile in hand: on the cell the cursor shows, else the first lit cell, else scrap, else put it back */
function* placeRest(R, before, phase) {
  const a2 = st();
  let c2 = a2.cursor;
  if (!(on(a2, c2) && c2 >= TG_CELL && c2 < TG_LOCK)) { c2 = -1; for (let t = TG_CELL; t < TG_LOCK && c2 < 0; t++) if (on(a2, t)) c2 = t; }
  if (c2 < 0) c2 = on(a2, TG_SCRAP) ? TG_SCRAP : -1;
  if (c2 < 0) { if (A.control && ++R.stuck > 3) { R.brk = true; return 'continue'; } yield* press('east'); return 'continue'; } /* it fits nowhere and cannot be scrapped here: put it back */
  return yield* choose(R, c2, { before, phase });
}
function* main(A0, f, R) {
  F = f;
  if (!R.started) { R.started = true; yield* act([{ frames: 60 }]); } /* the 60 frames before the first look */
  if (R.hovered) {
    const [a, b] = R.hovered;
    note(R, a['bk.tip_focus'] === -1 && a['bk.tip_pointer'] === 0, `${A.tag} CONTROL: the pointer on an empty corner shows no tooltip (focus ${a['bk.tip_focus']}): caught`);
    note(R, b['bk.tip_focus'] >= 0 && b['bk.tip_pointer'] === 1, `${A.tag}: the pointer resting on target ${R.hoverTarget} shows its tooltip (focus ${b['bk.tip_focus']}, pointer ${b['bk.tip_pointer']})`);
    R.hovered = null;
  }
  if (R.wait) { /* on from a pointer play */
    const w = R.wait;
    R.wait = null;
    if (w.kind === 'turn') {
      const a = st();
      if (a.turns_pressed === w.t0 && w.try === 1) { tapPlay(R, TG_TURN, false, { ...w, try: 2 }); return; }
      R.turned = note(R, a.turns_pressed > w.t0, `${A.tag}: the tile turns (${w.t0} -> ${a.turns_pressed})`);
      if (R.shots < 6) yield* shot(R, 'ghost');
      const r = yield* placeRest(R, w.before, w.phase);
      if (r === 'tap') return;
      if (r === 'done') finish(R, w.before, w.phase);
    } else finish(R, w.before, w.phase);
    R.guard++;
  }
  for (; R.guard < 3000 && !R.err && !R.brk; R.guard++) {
    let s = st();
    for (let n = 0; n < 400 && !s.finished && (s.busy || s.turn !== 0); n++) { yield* act([{ frames: 20 }]); s = st(); }
    if (s.finished) break;
    if (A.control && s.round >= 1) break;
    const used = A.input === 'pad' ? s.kinds_pad : s.kinds_pointer;
    const need = (kind) => !(used & (1 << kind));
    const before = s.moves, phase = s.phase, w = { before, phase };
    let r;
    if (s.phase === P_PICK) {
      let t = -1;
      const tiles = s.tiles[0];
      const chargeReady = (s.hull_kinds & (1 << KIND.battery)) && (s.hull_kinds & ((1 << KIND.engine2) | (1 << KIND.cannon2)));
      if (on(s, TG_LOCK) && need(K.pass) && tiles >= 6 && (!need(K.charge) || chargeReady || s.round >= 2)) t = TG_LOCK;
      const fits = (i) => (s.yard_fits >> i) & 1;
      if (t < 0 && need(K.charge)) { /* a newcomer who has not charged anything yet looks for a battery and a twin module */
        const want = !(s.hull_kinds & (1 << KIND.battery)) ? [KIND.battery] : [KIND.engine2, KIND.cannon2];
        for (let i = 0; i < YARD && t < 0; i++) if (on(s, TG_YARD + i) && fits(i) && want.includes(s.yard_kind[i])) t = TG_YARD + i;
      }
      if (t < 0 && on(s, s.cursor) && (s.cursor >= TG_YARD + YARD || fits(s.cursor - TG_YARD))) t = s.cursor; /* the suggestion the cursor starts on */
      for (let i = 0; i < YARD && t < 0; i++) if (on(s, TG_YARD + i) && fits(i)) t = TG_YARD + i;
      if (t < 0 && on(s, TG_LOCK)) t = TG_LOCK;
      for (let i = 0; i < YARD && t < 0; i++) if (on(s, TG_YARD + i)) t = TG_YARD + i;
      if (t === TG_LOCK && R.moves > 30 && R.shots < 6) yield* shot(R, 'lock');
      r = yield* choose(R, t, w);
    } else if (s.phase === P_PLACE) {
      if (!R.undid && A.input === 'pad') { /* put the first tile back, then take it again */
        yield* press('east');
        const a = st();
        R.undid = note(R, a.phase === P_PICK && a.undos >= 1, `${A.tag}: back puts the tile back in the yard (undos ${a.undos})`);
        continue;
      }
      if (need(K.scrap) && on(s, TG_SCRAP) && R.moves > 6 && ![KIND.battery, KIND.engine2, KIND.cannon2].includes(s.held_kind)) r = yield* choose(R, TG_SCRAP, w);
      else {
        if (!R.turned && on(s, TG_TURN)) {
          const t0 = s.turns_pressed;
          if (A.input !== 'pad') { tapPlay(R, TG_TURN, false, { kind: 'turn', t0, try: 1, before, phase }); return; }
          yield* press('west');
          const a = st();
          R.turned = note(R, a.turns_pressed > t0, `${A.tag}: the tile turns (${t0} -> ${a.turns_pressed})`);
          if (R.shots < 6) yield* shot(R, 'ghost');
        }
        r = yield* placeRest(R, before, phase);
        if (r === 'continue') continue;
      }
    } else if (s.phase === P_DECIDE) {
      let t = -1;
      for (let i = 0; i < s.nopts && t < 0; i++) if (need(s.opt_kind[i])) t = TG_OPT + i;
      if (t < 0) t = on(s, s.cursor) ? s.cursor : TG_OPT;
      if (R.shots < 6) yield* shot(R, `decide-${s.ask}`);
      r = yield* choose(R, t, w);
    } else { yield* act([{ frames: 10 }]); continue; }
    if (r === 'tap') return;
    if (r === 'done') finish(R, before, phase);
  }
  R.done = true;
}

const BOT_SRC = [
  `const YARD = ${YARD}, TG_YARD = ${TG_YARD}, TG_CELL = ${TG_CELL}, TG_LOCK = ${TG_LOCK}, TG_SCRAP = ${TG_SCRAP}, TG_TURN = ${TG_TURN}, TG_OPT = ${TG_OPT};`,
  `const K = ${JSON.stringify(K)}, KIND = ${JSON.stringify(KIND)}, P_PICK = ${P_PICK}, P_PLACE = ${P_PLACE}, P_DECIDE = ${P_DECIDE};`,
  PAD_SRC,
  `let F = null; const st = ${st}; ${act} ${press} const on = ${on};`,
  note, shot, tapPlay, walk, choose, finish, placeRest, main,
].join('\n');

async function play(gpu, input, { control = false } = {}) {
  const tag = `${gpu}-${input}${control ? '-control' : ''}`;
  const h = await openCart('bolthaulers', { gpu, seed: 1, tag: `bh-${tag}` });
  try {
    await h.command(`env BOLTHAULERS_SEATS=p:c0 BOLTHAULERS_FAST=1 BOLTHAULERS_SEED=${SEED}${control ? ' BOLTHAULERS_TEST_HIDE=scrap' : ''}`);
    const fields = await fieldNames(h, 'bh.');
    const R0 = { guard: 0, moves: 0, undid: false, turned: false, shots: 0, stuck: 0, checks: [], tap: null, wait: null };
    const { R, fields: last } = await runTapLegs(h, { src: BOT_SRC, args: { input, tag, control, k: (h.loaded.fbWidth || 1280) / 1280 }, fields, R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    if (R.err) check(false, R.err);
    if (!control) await h.shot(join(OUT, `${tag}-end.png`));
    const s = Object.fromEntries(Object.entries(last).map(([key, v]) => [key.slice(3), v]));
    const used = input === 'pad' ? s.kinds_pad : s.kinds_pointer;
    const missing = Object.entries(K).filter(([, v]) => !(used & (1 << v))).map(([n]) => n);
    return { finished: s.finished, winners: s.winners, used, missing, moves: R.moves, undid: R.undid, turned: R.turned, other: input === 'pad' ? s.pointer_moves : s.pad_moves };
  } finally { await h.close(); }
}

for (const gpu of gpusArg(process.argv)) {
  for (const input of INPUTS) {
    const r = await play(gpu, input);
    check(r.finished === 1 && r.winners > 0 && r.winners < 4, `${gpu} ${input}: a whole game against an Easy crew ends with a legal winner (winners ${r.winners}, ${r.moves} moves)`);
    check((r.used & ALL) === ALL, `${gpu} ${input}: every kind of move went through this input${r.missing.length ? ` (missing ${r.missing.join(', ')})` : ''}`);
    check(r.other === 0, `${gpu} ${input}: nothing went through the other input (${r.other})`);
    if (input === 'pad') check(r.undid && r.turned, `${gpu} pad: a tile was turned and one was put back`);
    if (input === 'pointer') check(r.turned, `${gpu} pointer: the Turn plaque turned a tile`);
  }
  const c = await play(gpu, 'pad', { control: true });
  check(c.missing.includes('scrap'), `${gpu} CONTROL: with Scrap never offered the newcomer cannot scrap (missing ${c.missing.join(', ') || 'nothing'}): ${c.missing.includes('scrap') ? 'caught' : 'NOT caught'}`);
}
console.log(failed ? `${failed} failed` : 'bolthaulers play: all passed');
process.exit(failed ? 1 : 0);
