// Kilowatt Country: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/kilowattcountry-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/kilowattcountry-moves]
//
// Two hot seats (both people, the free pad drives whoever is to move; seed 5, short beats) on the Central Europe map (the
// setup card skipped: the play test drives it). At each of their choices
// the driver looks at what the table offers (kc.target_kind) and picks a kind of move that still lacks a pad or a
// pointer play: open an auction, pass, raise, drop out, scrap a plant, buy fuel, done, build. The pad walks the
// cursor there with the direction actions and confirms; the pointer taps the target (the cursor goes there), then taps
// it again (a fuel row opens the count, whose chip the cursor starts on, and a tap there buys). After each move the rules state must show it:
//   open: an auction for a plant (or the plant bought outright); pass: the seat's turn ends; raise: the high bid goes
//   up; drop: the seat leaves the auction; scrap: the seat keeps three plants; fuel: the seat holds more fuel and has
//   less money; done: the turn or the phase moves on; build: one more city and less money.
// Every kind must be played at least once through each input before round 10.
// CONTROL that must fail: KILOWATTCOUNTRY_TEST_HIDE=raise (the rules allow raising but the table never offers it):
// raise is never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs runLegs: input({op:'policy'}), one request a stretch of pad
// moves); the policy op takes pads only, so each pointer move is played here (one input sequence a tap, its look in the
// same call), and the next stretch settles and checks it.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { runLegs, PAD_SRC } from './lib/bot.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'kilowattcountry-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/kilowattcountry-moves');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const KIND = ['', 'open', 'pass', 'raise', 'drop', 'discard', 'fuel', 'done', 'build'];
const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = [K.discard, K.raise, K.drop, K.pass, K.build, K.open, K.fuel, K.done];

/* THE DRIVER, as a bot (tests/lib/bot.mjs runLegs): its state in R, F the latest look. A.policy: a pad stretch inside
 * romdev, which returns before a pointer move; A.once: that one move here (R.post: its check, made by the next stretch
 * once the table has settled). */
let F = null;
const st = () => { const o = {}; for (const n in F) if (n.startsWith('kc.')) o[n.slice(3)] = F[n]; return o; };
function* act(steps) { F = yield { steps }; }
/* the old press: 2 frames released, 3 held, the rest of `frames` released */
function* press(button, frames = 10) { yield* act(pressSteps(button, frames)); }
function* tapAt(i, frames = 10) { const px = st().target_px; yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames)); }
/* step in ranges until a person may choose (nothing animating) */
function* settle(limit = 3000) { let s = st(); for (let n = 0; n < limit && (s.busy || s.help || s.turn < 0) && !s.over; n += 30) { yield* act([{ frames: 30 }]); s = st(); } return s; }
/* the pad: walk the cursor to target i with the direction actions */
function* walk(i) {
  for (let n = 0; n < 16; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.target_px, c = s.cursor;
    const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    yield* press(order[0]);
    if (st().cursor === c && (dx && dy)) yield* press(order[1]);
  }
  return st().cursor === i;
}
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
/* the check of a move once the table has settled (b before, after) */
function* judge(R, p, after) {
  const { before, want, via, seat } = p, gpu = A.gpu, used = R.used;
  const cnt = after[`${via}_kinds`][want];
  const b = 1 << seat;
  const effect = {
    [K.open]: after.auc_plant > 0 || after.nplants[seat] > before.nplants[seat] || after.phase !== before.phase,
    [K.pass]: after.turn !== seat || after.phase !== before.phase,
    [K.raise]: after.auc_bid > before.auc_bid || after.nplants[seat] > before.nplants[seat],
    [K.drop]: !(after.auc_in & b),
    [K.discard]: after.nplants[seat] === 3,
    [K.fuel]: after.stored[seat] > before.stored[seat] && after.money[seat] < before.money[seat],
    [K.done]: after.turn !== seat || after.phase !== before.phase,
    /* (a build that ends the round is followed by the round's income: the money can end higher) */
    [K.build]: after.cities[seat] === before.cities[seat] + 1 && (after.money[seat] < before.money[seat] || after.round > before.round),
  }[want];
  const fresh = !used[via][want];
  used[via][want] = cnt;
  if (!note(R, after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && effect,
    `${gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${effect ? 'changed as expected' : `NOT changed (cities ${before.cities[seat]} to ${after.cities[seat]}, money ${before.money[seat]} to ${after.money[seat]}, round ${before.round} to ${after.round})`}`)) return false;
  if (fresh && R.shots < 20 && !A.control) { R.shots++; yield { shot: `${gpu}-${String(R.shots).padStart(2, '0')}-${KIND[want]}-${via}` }; }
  return true;
}
function* main(A0, f, R) {
  F = f;
  const gpu = A.gpu, used = R.used;
  for (; R.iter < 600; R.iter++) {
    let s = yield* settle();
    if (R.post) { const p = R.post; R.post = null; if (!(yield* judge(R, p, s))) break; }
    if (KIND.slice(1).every((_, i) => used.pad[i + 1] && used.pointer[i + 1])) break;
    if (s.over || s.round > A.maxRound) break;
    const seat = s.turn, n = s.ntargets;
    const kinds = s.target_kind.slice(0, n);
    /* the kind to play: the rarest one offered that still lacks an input; else whatever the cursor starts on */
    let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]));
    let target = want ? kinds.indexOf(want) : s.cursor;
    if (want === K.done && s.phase === 3 && kinds.includes(K.build) && (used.pad[K.build] < 3 || used.pointer[K.build] < 3)) target = kinds.indexOf(want = K.build);
    if (!want) want = kinds[target];
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : 'pad';
    if (via === 'pointer' && A.policy) return;
    for (const kd of new Set(kinds)) R.offered[kd]++;
    const before = s;
    if (via === 'pad') {
      if (!note(R, yield* walk(target), `${gpu}: the pad walks the cursor to a ${KIND[want]} target`)) break;
      yield* press('south', 8);
    } else { /* a tap moves the cursor there; a tap on the cursor's target confirms it */
      if (s.cursor !== target) yield* tapAt(target);
      yield* tapAt(target, 8);
    }
    if (want === K.fuel) { /* the count: confirm where it starts (pad) or tap its chip twice (pointer) */
      const c = st();
      if (!note(R, c.mode === 1, `${gpu}: the fuel row opens its count (mode ${c.mode}, by ${via})`)) break;
      if (via === 'pad') yield* press('south', 8);
      else yield* tapAt(c.cursor, 8);
    }
    R.post = { before, want, via, seat };
    if (A.once) { R.iter++; return; }
  }
  R.post = null;
  R.done = true;
}
const BOT_SRC = [PAD_SRC, `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, PREFER = ${JSON.stringify(PREFER)};`,
  `let F = null; const st = ${st}; ${act} ${press} ${tapAt} ${settle} ${walk} ${note} ${judge} ${main}`].join('\n');

async function drive(gpu, { control = false, maxRound = 10 } = {}) {
  const h = await openCart('kilowattcountry', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  try {
    const sw = `env KILOWATTCOUNTRY_SEATS=h,h KILOWATTCOUNTRY_SEED=5 KILOWATTCOUNTRY_FAST=1 KILOWATTCOUNTRY_MAP=central${control ? ' KILOWATTCOUNTRY_TEST_HIDE=raise' : ''}`;
    await h.command(sw);
    const P = await player(h, { prefixes: ['kc.'] });
    let s = await P.idle(90);
    if (s.help) s = await P.press('south', 20, { lead: 2 });
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    const R0 = { used: { pad: new Array(9).fill(0), pointer: new Array(9).fill(0) }, offered: new Array(9).fill(0), shots: 0, iter: 0, post: null, checks: [] };
    const { R } = await runLegs(h, { src: BOT_SRC, args: { gpu, control, maxRound, k: P.k }, fields: P.fields, R: R0, shotDir: OUT, maxFrames: 400000 });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const { used, offered } = R;
    const missing = [];
    for (let kd = 1; kd <= 8; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.raise] && !used.pointer[K.raise] && offered[K.raise] === 0 && used.pad[K.open] + used.pointer[K.open] > 0,
      `CONTROL ${gpu}: with raise left off the table it is never played (pad ${used.pad[K.raise]}, pointer ${used.pointer[K.raise]}, offered ${offered[K.raise]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) await drive(gpu);
await drive(gpusArg(process.argv)[0], { control: true, maxRound: 3 });
console.log(failed ? `${failed} failed` : 'kilowattcountry moves: all passed');
process.exit(failed ? 1 : 0);
