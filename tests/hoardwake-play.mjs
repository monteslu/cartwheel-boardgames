// Hoardwake played through romdev on GL and WebGPU: the title's pages, a newcomer's whole game on a pad alone, every
// kind of move through the pad AND the pointer, and a replay of the match from its own recording.
//
//   node tests/hoardwake-play.mjs [--gpu gl|webgpu|gl,webgpu] [--part title,newcomer,moves] [--out out/hoardwake]
//
// title:    "How to play" and "Credits" open their pages from the title and back returns (no test switch: the title
//           stays); CONTROL: with no seats switch no match starts.
// newcomer: one person on a pad against one Easy CPU (every deck also holds a Smoke Pouch, a Cleanser and a Rope Ladder
//           and every burglar starts with 7 gold: HOARDWAKE_TEST_KIT, so rune steps, removals and shops come up early).
//           The bot reads only what the table offers (hoardwake.target_*: the lit cards, rooms and plates, and where they
//           sit) and the cursor the game placed; it walks the cursor with the d-pad the way it hops and confirms. It
//           plays each kind of move it has not played yet when the table offers it, walks toward a shop while it has not
//           shopped (the rooms on the board), and otherwise takes what the cursor starts on (the table's suggestion).
//           Pass: the match ends with a legal winner, the person played every kind of move (buy, fight, device, reserve,
//           the rat, walk, rune step, take a treasure, shop, remove, done removing, end the turn: hoardwake.kinds, the
//           game's record of what the person played), and each play changed the rules state as it should. CONTROL:
//           HOARDWAKE_TEST_HIDE_SHOP (the rules allow shopping, the table never offers it to a person): shopping is
//           never played.
// moves:    two hot seats with the test kit; each kind of move is played at least once through the pad and once
//           through the pointer (tap a target: the cursor goes there; tap it again: it plays), with the same state
//           checks; then `replay` must reach the same state and input hash. CONTROL: the replay with the pointer left out
//           of the recording (CW_TEST_POINTER_UNRECORDED=1) must differ.
// GL and WebGPU must agree: the newcomer game ends in the same state hash on both.
// d-pad bounce: over every press of the pad parts no way sends the cursor back and forth between two targets, and the
// walk never hops straight back (with a made-up bounce as the control that must be counted).
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the moves run stops for each pointer play, plays its taps here (one input
// sequence, its look in the same call; tests/lib/tapleg.mjs) and goes on; the pointer plays only a kind it still lacks (or a step toward one),
// every other choice goes by the pad.
// Pictures: <out>/<gpu>-<name>.png. Each run takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runBot } from './lib/bot.mjs';
import { runTapLegs } from './lib/tapleg.mjs';
import { seq, stepTo, tapPlan } from './lib/ranges.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'hoardwake-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/hoardwake'));
const PARTS = opt('--part', 'title,newcomer,moves').split(',');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

/* move kinds (rules.h M_*) and the table's targets (game.h TG_*, PL_*, UI_*) */
const M = { BUY: 1, FIGHT: 2, DEVICE: 3, RESERVE: 4, RAT: 5, GO: 6, RUNE: 7, TAKE: 8, SHOP: 9, TRASH: 10, TRASH_DONE: 11, END: 12 };
const NAME = Object.fromEntries(Object.entries(M).map(([k, v]) => [v, k.toLowerCase()]));
const TG = { ROW: 0, RES: 1, ROOM: 2, PLATE: 3, TRASH: 4 };
const UI = { ACT: 1, TRASH: 2 };
const C_SELLSWORD = 4, C_CLATTER = 1, OUTSIDE = 29;
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = [M.SHOP, M.DEVICE, M.RAT, M.RUNE, M.TAKE, M.FIGHT, M.TRASH, M.TRASH_DONE, M.RESERVE, M.BUY];
const ALL = Object.values(M);

/* the warren as the board shows it (the game's own data), for walking toward a shop */
const WARREN = readFileSync(join(ROOT, 'games/hoardwake/src/warren.c'), 'utf8');
const SHOPS = [...WARREN.matchAll(/\[(\d+)\] = \{ "[^"]+", [\d.]+f, [\d.]+f, RM_SHOP/g)].map((m) => +m[1]);
const EDGES = [...WARREN.matchAll(/\{ (\d+|HW_OUTSIDE), (\d+|HW_OUTSIDE), (\d), (\d), (\d), (\d) \}/g)]
  .map((m) => ({ a: m[1] === 'HW_OUTSIDE' ? 29 : +m[1], b: m[2] === 'HW_OUTSIDE' ? 29 : +m[2], cost: +m[3] + +m[4], locked: +m[5], oneway: +m[6] }));
function distTo(goals) {
  const d = new Array(30).fill(999);
  for (const g of goals) d[g] = 0;
  for (let k = 0; k < 40; k++)
    for (const e of EDGES) {
      if (e.locked) continue;
      if (d[e.b] + e.cost < d[e.a]) d[e.a] = d[e.b] + e.cost; /* a to b walked */
      if (!e.oneway && d[e.a] + e.cost < d[e.b]) d[e.b] = d[e.a] + e.cost;
    }
  return d;
}
const TO_SHOP = distTo(SHOPS);
if (SHOPS.length !== 2 || EDGES.length < 40) throw new Error(`hoardwake-play: read ${SHOPS.length} shops, ${EDGES.length} tunnels`);

async function titlePages(gpu) {
  const h = await openCart('hoardwake', { gpu, seed: 1, tag: `${gpu}-title` });
  const fields = ['shell.screen', 'shell.page', 'hoardwake.matches'];
  const sh = (r) => { const s = r.fields; return { screen: s['shell.screen'], page: s['shell.page'], matches: s['hoardwake.matches'] }; };
  try {
    let t = sh(await seq(h, [{ frames: 40 }], { fields }));
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = sh(await seq(h, tapPlan([[5, 'down'], [20, 'south']], 50), { fields }));
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    t = sh(await seq(h, tapPlan([[5, 'east'], [25, 'down'], [40, 'south']], 70), { fields }));
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    t = sh(await seq(h, tapPlan([[5, 'east']], 230), { fields }));
    check(t.screen === 1 && !t.matches, `CONTROL ${gpu}: with no seats switch the title stays and no match starts (screen ${t.screen}, matches ${t.matches}): caught`);
  } finally {
    await h.close();
  }
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions run inside romdev's sandbox (input({op:'policy'})) or
 * here for a pointer play. F is the latest look; every action yields its input steps and gets the look after them. Its
 * state lives in R (JSON), so a run stopped for a pointer play goes on from R in the next call. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('hoardwake.')) o[key.slice(10)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
function* tapAt(i, frames = 8) {
  const px = st().target_px;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
function* settle(limit = 9000) {
  let s = st();
  for (let n = 0; n < limit && !s.ready && !s.over; n += 30) { yield* act([{ frames: 30 }]); s = st(); }
  return s;
}
/* a picture (one frame on, so a run that hands over right after it still takes it) */
function* shot(name) { if (A.shots && !A.control) F = yield { shot: `${A.gpu}-${A.tag}-${name}`, steps: [{ frames: 1 }] }; }
const targets = (s) => Array.from({ length: s.targets }, (_, i) => ({ i, kind: s.target_kind[i], value: s.target_value[i], move: s.target_move[i], on: !!s.target_on[i] }));
/* every d-pad press the walks made: [from, way, to] (the cursor before and after), for the bounce checks */
function* walk(R, i) {
  for (let n = 0; n < 30; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.target_px, c = s.cursor;
    if (c < 0) { yield* press('right'); continue; }
    const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
    const h1 = dx > 0 ? 'right' : 'left', v1 = dy > 0 ? 'down' : 'up';
    const ax = Math.abs(dx), ay = Math.abs(dy), diag = Math.min(ax, ay) > 0.4 * Math.max(ax, ay);
    const order = diag ? [[h1, v1], ax >= ay ? h1 : v1, ax >= ay ? v1 : h1] : ax >= ay ? [h1, [h1, v1], v1] : [v1, [v1, h1], h1];
    const dist = (q) => Math.hypot(q.target_px[2 * i] - q.target_px[2 * q.cursor], q.target_px[2 * i + 1] - q.target_px[2 * q.cursor + 1]);
    const d0 = dist(s);
    let from = c;
    for (const way of order) {
      yield* press(way);
      const q = st();
      R.hops.push([from, [].concat(way).join('+'), q.cursor]);
      from = q.cursor;
      if (q.cursor === i || (q.cursor >= 0 && dist(q) < d0)) break;
    }
  }
  return st().cursor === i;
}
function* pick(R, i, input) {
  if (input === 'pointer') { yield* tapAt(i); if (st().cursor === i) yield* tapAt(i); return true; }
  if (!(yield* walk(R, i))) {
    R.stuck++;
    if (A.debug) { const d = st(); R.notes.push(`  walk to ${i} failed: cursor ${d.cursor}, mode ${d.mode}, targets ${JSON.stringify(Array.from({ length: d.targets }, (_, j) => [d.target_kind[j], d.target_value[j], d.target_move[j], d.target_on[j], d.target_px[2 * j], d.target_px[2 * j + 1]]))}`); }
    return false;
  }
  yield* press('south');
  return true;
}
function verify(R, kind, before, after) {
  const p = before.turn;
  let ok = after.decisions === before.decisions + 1 && (after.kinds & (1 << kind)) !== 0;
  if (kind === M.BUY || kind === M.RESERVE) ok &&= after.owned[p] === before.owned[p] + 1;
  if (kind === M.FIGHT || kind === M.RAT) ok &&= after.gold[p] > before.gold[p];
  if (kind === M.DEVICE) ok &&= after.skill < before.skill || after.turn !== before.turn;
  if (kind === M.GO || kind === M.RUNE) ok &&= after.room[p] !== before.room[p];
  if (kind === M.TAKE) ok &&= after.carried[p] > before.carried[p];
  if (kind === M.SHOP) ok &&= after.goods[p] === before.goods[p] + 1 && after.gold[p] === before.gold[p] - 7;
  if (kind === M.TRASH) ok &&= after.owned[p] === before.owned[p] - 1;
  if (kind === M.END) ok &&= after.turns > before.turns || after.over || !after.ready;
  if (!ok) { R.wrong++; R.notes.push(`  ${NAME[kind]} did not change the state as it should (decisions ${before.decisions} to ${after.decisions}, room ${before.room[p]} to ${after.room[p]}, owned ${before.owned[p]} to ${after.owned[p]}, gold ${before.gold[p]} to ${after.gold[p]}, goods ${before.goods[p]} to ${after.goods[p]})`); }
}
/* what `input` would play now: a kind it has not played yet (full: else the table's suggestion) */
function choose(s, R, input, full) {
  const wanted = (kind) => A.inputs.filter((x) => R.used[x].indexOf(kind) < 0);
  const ts = targets(s), on = ts.filter((t) => t.on);
  const p = s.turn;
  let choice = null, kind = 0;
  for (const want of PREFER) {
    if (!wanted(want).includes(input)) continue;
    const cands = on.filter((x) => x.move === want);
    if (want === M.RESERVE) cands.sort((a, b) => (b.value === C_SELLSWORD) - (a.value === C_SELLSWORD));
    if (want === M.TRASH) cands.sort((a, b) => (b.value === C_CLATTER) - (a.value === C_CLATTER));
    if (want === M.TRASH_DONE && wanted(M.TRASH).includes(input) && on.some((x) => x.move === M.TRASH)) continue;
    if (cands.length) { choice = cands[0]; kind = want; break; }
  }
  /* still to shop: walk toward the nearest shop */
  if (!choice && s.mode === UI.ACT && (full ? wanted(M.SHOP).length : wanted(M.SHOP).includes(input)) && s.gold[p] >= 7) {
    const here = TO_SHOP[s.room[p]];
    const step = on.filter((x) => x.kind === TG.ROOM && TO_SHOP[x.value] < here).sort((a, b) => TO_SHOP[a.value] - TO_SHOP[b.value])[0];
    if (step) choice = step, kind = step.move;
  }
  /* still to fight: swords from the reserve */
  if (!choice && wanted(M.FIGHT).includes(input)) { const r = on.find((x) => x.move === M.RESERVE && x.value === C_SELLSWORD); if (r) choice = r, kind = M.RESERVE; }
  if (!choice && wanted(M.GO).includes(input)) { const g = on.find((x) => x.move === M.GO && x.value !== OUTSIDE); if (g) choice = g, kind = M.GO; }
  /* (the pointer, which takes no suggestion: ending the turn once) */
  if (!choice && !full && wanted(M.END).includes(input)) { const e = on.find((x) => x.move === M.END); if (e) choice = e, kind = M.END; }
  if (!choice && full) { /* the table's suggestion: where the cursor stands */
    choice = ts[s.cursor] && ts[s.cursor].on ? ts[s.cursor] : on[0];
    kind = choice ? choice.move : 0;
    /* not out of the warren (nor loaded with a treasure) while kinds of move are still to be played */
    const left = ALL.filter((kk) => kk !== M.END && kk !== M.TAKE && wanted(kk).includes(input));
    const leaving = (t) => t.move === M.TAKE || (t.kind === TG.ROOM && t.value === OUTSIDE);
    if (choice && left.length && leaving(choice)) {
      choice = on.find((t) => !leaving(t) && t.move === M.END) || on.find((t) => !leaving(t)) || choice;
      kind = choice.move;
    }
  }
  return { choice, kind };
}
/* the pointer plays a kind it still lacks (or a step toward one); everything else goes by the pad */
function decide(s, R) {
  if (A.inputs.length > 1) {
    const c = choose(s, R, 'pointer', false);
    if (c.choice) return { choice: c.choice, kind: c.kind, input: 'pointer' };
    const d = choose(s, R, 'pad', true);
    return { choice: d.choice, kind: d.kind, input: 'pad' };
  }
  const d = choose(s, R, A.inputs[0], true);
  return { choice: d.choice, kind: d.kind, input: A.inputs[0] };
}
/* a pointer play: its taps, run here in one sequence (tests/lib/tapleg.mjs): when the cursor is elsewhere the first tap
 * brings it there and the second plays; when it is already there the first plays (and a second follows, on the next
 * look, only if the cursor is still there, as the old driver did) */
function tapPlay(R, i, kind, before) {
  const s = st(), x = Math.round(s.target_px[2 * i] * A.k), y = Math.round(s.target_px[2 * i + 1] * A.k);
  const twice = s.cursor !== i;
  R.tap = { steps: twice ? [...tapSteps(x, y, 8), ...tapSteps(x, y, 8)] : tapSteps(x, y, 8) };
  R.wait = { i, kind, before, x, y, second: twice };
}
/* the checks after a play (s: the look after it) */
function* after(R, i, kind, input, before) {
  const s = st();
  if (kind && s.decisions === before.decisions + 1) {
    verify(R, kind, before, s);
    if (R.used[input].indexOf(kind) < 0) R.used[input].push(kind);
    R.stuck = 0;
  } else if (kind) {
    R.stuck++;
    if (A.debug) R.notes.push(`  ${NAME[kind]} not played: target ${i}, cursor ${s.cursor}, mode ${s.mode}, ready ${s.ready}`);
    if (R.stuck > 25) { R.checks.push([0, `${A.gpu} ${A.tag}: presses keep failing to play (${NAME[kind]})`]); R.stop = true; }
  }
  if (!R.shotMid && s.turns >= 14 && !A.control) { yield* shot('3-mid'); R.shotMid = true; }
}
function* playPad(R, choice, kind, before) {
  if (!R.shotRoom && choice.kind === TG.ROOM && !A.control) {
    yield* walk(R, choice.i);
    yield* shot('2-room');
    R.shotRoom = true;
  }
  yield* pick(R, choice.i, 'pad');
  yield* after(R, choice.i, kind, 'pad', before);
}
function* main(A0, f, R) {
  F = f;
  if (A.part === 'start') { /* the card: confirm closes it */
    yield* act([{ frames: 120 }]);
    let s = yield* settle();
    if (s.help) { yield* press('south', 20); s = yield* settle(); }
    R.help = s.help; R.mode = s.mode;
    yield* shot('1-start');
    R.done = true;
    return;
  }
  if (R.wait) { /* on from a pointer play */
    const w = R.wait;
    R.wait = null;
    if (!w.second && st().cursor === w.i) { R.tap = { steps: tapSteps(w.x, w.y, 8) }; R.wait = { ...w, second: true }; return; }
    yield* after(R, w.i, w.kind, 'pointer', w.before);
    R.d++;
  }
  for (; R.d < A.maxDecisions && !R.stop; R.d++) {
    const s = yield* settle();
    if (s.over) break;
    const c = decide(s, R);
    if (!c.choice) { R.checks.push([0, `${A.gpu} ${A.tag}: nothing to choose (mode ${s.mode})`]); break; }
    if (c.input === 'pointer') { tapPlay(R, c.choice.i, c.kind, s); return; }
    yield* playPad(R, c.choice, c.kind, s);
  }
  const s = A.checks ? yield* settle(40000) : st();
  R.hash = s.hash;
  R.end = { over: s.over, winner: s.winner, turns: s.turns, score: s.score.slice(0, 2) };
  yield* shot('4-end');
  R.done = true;
}

const BOT_SRC = [
  `const M = ${JSON.stringify(M)}, NAME = ${JSON.stringify(NAME)}, TG = ${JSON.stringify(TG)}, UI = ${JSON.stringify(UI)};`,
  `const C_SELLSWORD = ${C_SELLSWORD}, C_CLATTER = ${C_CLATTER}, OUTSIDE = ${OUTSIDE};`,
  `const PREFER = ${JSON.stringify(PREFER)}, ALL = ${JSON.stringify(ALL)}, TO_SHOP = ${JSON.stringify(TO_SHOP)};`,
  PAD_SRC,
  `let F = null; const st = ${st}; ${act} ${press} ${tapAt} ${settle} ${shot} const targets = ${targets};`,
  walk, pick, verify, choose, decide, tapPlay, after, playPad, main,
].join('\n');

/* one table driven by the bot; inputs: the inputs it may use ('pad', 'pointer') */
async function drive(gpu, { tag, env, inputs, maxDecisions = 1500, shots = true, control = '', keep = false, checks = true }) {
  const h = await openCart('hoardwake', { gpu, seed: 1, tag: `${gpu}-${tag}${control ? '-control' : ''}` });
  try {
    await h.command(`env ${env}${control ? ` ${control}` : ''}`);
    const fields = await fieldNames(h, 'hoardwake.');
    const args = { gpu, tag, inputs, maxDecisions, shots, control: !!control, checks, k: (h.loaded.fbWidth || 1280) / 1280, debug: !!process.env.CW_HW_PLAY_DEBUG };
    const start = (await runBot(h, { src: BOT_SRC, args: { ...args, part: 'start' }, fields, maxFrames: 20000, shotDir: OUT })).result;
    check(start.help === 0 && (start.mode === UI.ACT || start.mode === UI.TRASH), `${gpu} ${tag}: the match is open, the card closed (mode ${start.mode})`);
    if (inputs.includes('pointer') && checks && !control) await tipHover(h, check, `${gpu} ${tag}: the dragon's panel`, 0.13, 0.715);
    const R0 = { used: Object.fromEntries(inputs.map((x) => [x, []])), d: 0, wrong: 0, stuck: 0, shotRoom: false, shotMid: false, hops: [], checks: [], notes: [], tap: null, wait: null, stop: false };
    const { R } = await runTapLegs(h, { src: BOT_SRC, args, fields, R: R0, shotDir: OUT });
    for (const n of R.notes) console.log(n);
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = Object.fromEntries(inputs.map((x) => [x, new Set(R.used[x])]));
    const missing = (x) => ALL.filter((kk) => !used[x].has(kk)).map((kk) => NAME[kk]);
    if (checks && !control && inputs.includes('pad')) hopChecks(gpu, tag, R.hops);
    if (!checks) { /* a short run for a replay control */ } else if (control) {
      check(!used[inputs[0]].has(M.SHOP), `CONTROL ${gpu} ${tag}: with the shops hidden, shopping is never played (played: ${[...used[inputs[0]]].map((x) => NAME[x]).join(' ')}): caught`);
    } else {
      const e = R.end;
      check(e.over === 1 && e.winner >= 0, `${gpu} ${tag}: the match ends with a legal winner (over ${e.over}, winner ${e.winner}, turns ${e.turns}, scores ${e.score.join(' ')})`);
      for (const x of inputs) check(missing(x).length === 0, `${gpu} ${tag}: every kind of move played through the ${x} (missing: ${missing(x).join(' ') || 'none'})`);
      check(R.wrong === 0, `${gpu} ${tag}: every play changed the rules state as it should (${R.wrong} wrong)`);
    }
    return { hash: R.hash, h };
  } finally {
    if (!keep) await h.close();
  }
}

/* the d-pad presses of a game: engine, presses of one way that send the cursor back where it came by the same way (A
 * to B, then the same way from B to A; the engine's hop rule takes only targets ahead along the way, so never); walker,
 * presses that hop straight back to the target the cursor was on before the last press (A to B, then B to A) */
function bounces(hops) {
  const way = new Map();
  let engine = 0, walker = 0;
  for (const [a, w, b] of hops) {
    if (a < 0 || b < 0 || a === b) continue;
    if (way.get(`${b}:${w}`) === a) engine++;
    way.set(`${a}:${w}`, b);
  }
  for (let k = 1; k < hops.length; k++) if (hops[k][0] === hops[k - 1][2] && hops[k][2] === hops[k - 1][0] && hops[k][0] !== hops[k][2]) walker++;
  return { engine, walker };
}
/* the d-pad never bounces: no way sends the cursor back and forth between two targets, and the walk never hops straight
 * back to where it came from; CONTROL: a made-up bounce (3 right to 4, 4 right back to 3) is counted by both */
function hopChecks(gpu, tag, hops) {
  const b = bounces(hops);
  check(b.engine === 0, `${gpu} ${tag}: no way sends the cursor back and forth between two targets (${b.engine} of ${hops.length} presses)`);
  check(b.walker === 0, `${gpu} ${tag}: the walk never hops straight back to where it came from (${b.walker} of ${hops.length} presses)`);
  const fake = bounces([[3, 'right', 4], [4, 'right', 3], [4, 'left', 3]]);
  check(fake.engine === 1 && fake.walker === 1, `CONTROL ${gpu} ${tag}: a made-up bounce (3 right to 4, 4 right back to 3) is counted (back and forth ${fake.engine}, straight back ${fake.walker}): caught`);
}

/* the replay: one step that stops when it is done, its fields read in the same call */
async function replay(gpu, h, { pointerOff = false } = {}) {
  await h.command('replay');
  const f = (await stepTo(h, 90 * 600, { fields: ['hoardwake.replay_done', 'hoardwake.replay_match', 'hoardwake.replay_hash_match'], stopWhen: { field: 'hoardwake.replay_done', equals: 1 } })).fields;
  const r = { done: f['hoardwake.replay_done'], state: f['hoardwake.replay_match'], input: f['hoardwake.replay_hash_match'] };
  if (pointerOff) check(r.done === 1 && !(r.state && r.input), `CONTROL ${gpu}: with the pointer left out of the recording the replay differs (state ${r.state}, input ${r.input}): caught`);
  else check(r.done === 1 && r.state === 1 && r.input === 1, `${gpu}: the match replayed from its recording reaches the same state and input hash (done ${r.done}, state ${r.state}, input ${r.input})`);
}

const gpus = gpusArg(process.argv);
const KIT = 'HOARDWAKE_TEST_KIT=1 HOARDWAKE_FAST=1';
const NEWCOMER = `HOARDWAKE_SEATS=p HOARDWAKE_RIVALS=1 HOARDWAKE_LEVEL=0 HOARDWAKE_SEED=${process.env.CW_HW_PLAY_SEED || 11} ${KIT}`;
const ends = {};
for (const gpu of gpus) {
  if (PARTS.includes('title')) await titlePages(gpu);
  if (PARTS.includes('newcomer')) {
    const r = await drive(gpu, { tag: 'newcomer', env: NEWCOMER, inputs: ['pad'] });
    ends[gpu] = r.hash;
  }
  if (PARTS.includes('moves')) {
    const r = await drive(gpu, { tag: 'moves', env: `HOARDWAKE_SEATS=h:h HOARDWAKE_SEED=${process.env.CW_HW_MOVES_SEED || 5} ${KIT}`, inputs: ['pad', 'pointer'], keep: true });
    try { await replay(gpu, r.h); } finally { await r.h.close(); }
  }
}
if (PARTS.includes('newcomer')) {
  await drive(gpus[0], { tag: 'newcomer', env: NEWCOMER, inputs: ['pad'], control: 'HOARDWAKE_TEST_HIDE_SHOP=1', maxDecisions: 160 });
  if (ends.gl !== undefined && ends.webgpu !== undefined) check(ends.gl === ends.webgpu, `GL and WebGPU end the newcomer game in the same state (${ends.gl}, ${ends.webgpu})`);
}
if (PARTS.includes('moves')) {
  const r = await drive(gpus[0], { tag: 'moves-pointer-off', env: `HOARDWAKE_SEATS=h:h HOARDWAKE_SEED=5 ${KIT} CW_TEST_POINTER_UNRECORDED=1`, inputs: ['pointer'], maxDecisions: 12, shots: false, keep: true, checks: false });
  try { await replay(gpus[0], r.h, { pointerOff: true }); } finally { await r.h.close(); }
}
console.log(failed ? `${failed} failed` : 'hoardwake play: all passed');
process.exit(failed ? 1 : 0);
