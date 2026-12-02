// Smalti: every kind of move through the real input, on the pad AND the pointer, in the cart through romdev.
//
//   node tests/smalti-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/smalti-moves]
//
// A turn is two choices: a group (from a tray or from the centre) and where it goes (a staging row or straight to
// the breakage strip), so there are four kinds of move. Seats: a person on pad 1 and an Easy computer, bag seed 5.
// On each of the person's turns the test takes a kind it has not yet driven with that input and enters it:
//   - the pad: reads where the cursor and the wanted target sit on the screen, hops the d-pad toward it (one hop a
//     call, as a player looks after each hop), then presses choose;
//   - the pointer: taps the target (the cursor goes there), taps it again (chosen).
// After each move the rules' count of that kind (game.person_kinds) must have gone up by one and no other.
// CONTROL that must fail: the pad confirms the ghost's own row while the check asks for the breakage strip; the
// strip's count does not move, so the check must report it.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), a hop and its look each a step of
// it, not a request); the policy op takes pads only, so each pointer move is played here (one input sequence a tap,
// its look in the same call) between policy legs (runLegs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'smalti-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/smalti-moves');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

const CENTRE = 9, FLOOR = 5;
const KINDS = ['tray to a row', 'tray to the strip', 'centre to a row', 'centre to the strip'];
const kindOf = (centre, floor) => (centre ? 2 : 0) + (floor ? 1 : 0);
// a move of kind k was made: its count went up by one and no other count moved
const drove = (before, after, k) => after.every((v, i) => v === before[i] + (i === k ? 1 : 0));

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run in romdev's sandbox (a policy leg) or here (a
 * pointer move: the policy op takes pads only). F is the latest look; the run's state lives in R (JSON). */
let F = null, RR = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('game.')) o[n.slice(5)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
/* the old press: the button at +2 for 3 frames, the run to +frames */
function* press(button, frames = 14) { yield* act(pressSteps(button, frames)); }
function* pt(x, y, frames = 16) { yield* act(tapSteps(Math.round(x * A.k), Math.round(y * A.k), frames)); }
function note(ok, msg) { RR.checks.push([ok ? 1 : 0, msg]); return ok; }
function* untilMine(limit = 4000) {
  let s = st();
  for (let n = 0; (s.players !== 2 || s.ntargets === 0 || s.turn !== 0 || s.busy || s.over || s.mode !== 0) && n < limit; n += 30) { yield* act([{ frames: 30 }]); s = st(); }
  return s;
}
/* the pad: hop toward target i by what the screen shows (a look after each hop), then choose */
function* padTo(i) {
  let s = st();
  for (let hop = 0; hop < 30 && s.cursor !== i; hop++) {
    const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * i], ty = s.target_px[2 * i + 1];
    const dx = tx - cx, dy = ty - cy;
    const ways = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const was = s.cursor;
    yield* press(ways[0]);
    s = st();
    if (s.cursor === was) { yield* press(ways[1]); s = st(); }
    if (s.cursor === was) break;
  }
  if (s.cursor !== i) return false;
  yield* press('south', 24);
  return true;
}
function* enter(how, i) {
  if (how === 'pad') return yield* padTo(i);
  /* a first tap points the cursor there (or chooses at once when it already stood there), a second chooses */
  const s = st();
  yield* pt(s.target_px[2 * i], s.target_px[2 * i + 1], 30);
  const t = st();
  if (t.mode === s.mode && t.moves === s.moves) yield* pt(s.target_px[2 * i], s.target_px[2 * i + 1], 30);
  return true;
}
/* todo item ti: the group, then where it goes, by its input; false when it did not land */
function* move(ti) {
  const R = RR;
  let s = st();
  const { how, kd } = R.todo[ti];
  const centre = kd >= 2, floor = kd % 2 === 1;
  const g = s.target_code.findIndex((c, i) => i < s.ntargets && c >= 0 && (Math.floor(c / 16) === CENTRE) === centre);
  const before = [...s.person_kinds];
  const okPick = yield* enter(how, g);
  s = st();
  note(okPick && s.mode === 1, `${A.gpu} ${how}: took a group from ${centre ? 'the centre' : 'a tray'} (mode ${s.mode})`);
  const dest = s.target_code.findIndex((c, i) => i < s.ntargets && (floor ? c === 1000 + FLOOR : c >= 1000 && c < 1000 + FLOOR));
  const okPlace = dest >= 0 && (yield* enter(how, dest));
  s = st();
  const ok = okPlace && drove(before, s.person_kinds, kd);
  note(ok, `${A.gpu} ${how}: ${KINDS[kd]} (kinds ${before} -> ${s.person_kinds})`);
  if (ok) {
    if (how === 'pointer' && kd === 3) yield { shot: `${A.gpu}-pointer-strip` };
    R.todo.splice(ti, 1);
  }
  return ok;
}
function* turns() {
  const R = RR;
  if (A.once) { const ti = R.pending; R.pending = null; if (!(yield* move(ti))) R.done = true; return; }
  for (; R.turn < 30 && R.todo.length; R.turn++) {
    let s = yield* untilMine();
    if (s.turn !== 0 || s.mode !== 0 || s.over) { note(false, `${A.gpu}: seat 1's turn came (turn ${s.turn}, mode ${s.mode}, over ${s.over})`); break; }
    /* the control first, once: a pad move onto the ghost's row, checked as if it were the strip */
    if (!R.controlDone) {
      const g = s.target_code.findIndex((c, i) => i < s.ntargets && c >= 0 && Math.floor(c / 16) !== CENTRE);
      const before = [...s.person_kinds];
      yield* enter('pad', g);
      s = st();
      const row = s.target_code.findIndex((c, i) => i < s.ntargets && c >= 1000 && c < 1000 + FLOOR);
      if (s.cursor !== row) yield* padTo(row); else yield* press('south', 24);
      s = st();
      note(drove(before, s.person_kinds, kindOf(false, false)), `${A.gpu}: the control's move went onto a row (${before} -> ${s.person_kinds})`);
      note(!drove(before, s.person_kinds, kindOf(false, true)), `${A.gpu} CONTROL: a row move checked as the strip is reported: caught`);
      R.controlDone = true;
      continue;
    }
    const centreHas = s.target_code.some((c, i) => i < s.ntargets && c >= 0 && Math.floor(c / 16) === CENTRE);
    const ti = R.todo.findIndex((t) => t.kd < 2 || centreHas);
    if (ti < 0) { /* only centre kinds left and the centre is empty: take any tray group onto a row */
      yield* enter('pad', s.target_code.findIndex((c, i) => i < s.ntargets && c >= 0));
      yield* press('south', 24);
      continue;
    }
    if (R.todo[ti].how === 'pointer' && A.policy) { R.pending = ti; R.turn++; return; }
    if (!(yield* move(ti))) break;
  }
  R.done = true;
}
function* main(A0, f, R) { F = f; RR = R; yield* turns(); }

const BOT_SRC = [
  `const CENTRE = ${CENTRE}, FLOOR = ${FLOOR}, KINDS = ${JSON.stringify(KINDS)}; const kindOf = ${kindOf}; const drove = ${drove};`,
  PAD_SRC,
  `let F = null, RR = null; const st = ${st};`,
  act, press, pt, note, untilMine, padTo, enter, move, turns, main,
].join('\n');

async function run(gpu) {
  const h = await openCart('smalti', { gpu, seed: 1, tag: `${gpu}-moves` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  try {
    await h.command('env SMALTI_SEATS=p,c0 SMALTI_SEED=5 SMALTI_FAST=1');
    const todo = [];
    for (const how of ['pad', 'pointer']) for (let kd = 0; kd < 4; kd++) todo.push({ how, kd });
    const R0 = { todo, controlDone: false, turn: 0, checks: [], pending: null };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu, k }, fields: await fieldNames(h, 'game.'), R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    check(R.todo.length === 0, `${gpu}: every kind of move entered with the pad and with the pointer (${R.todo.length} left: ${R.todo.map((t) => `${t.how} ${KINDS[t.kd]}`).join(', ')})`);
    await h.shot(join(OUT, `${gpu}-end.png`));
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) await run(gpu);
console.log(failed ? `${failed} failed` : 'smalti moves: all passed');
process.exit(failed ? 1 : 0);
