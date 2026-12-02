// Lampline: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/lampline-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/lampline-moves]
//
// Two hot seats (both people, the free pad drives whoever is to move; seed 5, short beats) on The Alps (many tunnels).
// At each choice the driver looks at what the table offers (lampline.target_kind) and picks a kind that still lacks a pad
// or a pointer play: take a market card, draw from the deck, claim a route (a tunnel or a grey route first, so the
// payment and tunnel steps come up), draw tickets, keep a ticket, send one back, open the station stand, pick a city,
// pay, step back, pay a tunnel's extra, give a tunnel up. The pad walks the cursor there with the direction actions
// and confirms; the pointer taps the target (the cursor goes there), then taps it again. After each move the rules state
// must show it: a card more in hand, a route or a station more, the payment or ticket step open, a ticket kept or one
// fewer on offer, the turn passed.
// Every kind must be played through each input.
// CONTROL that must fail: LAMPLINE_TEST_HIDE=10 (the table never offers "send back", though the rules allow it):
// send back is never played, by either input.
// The driver runs inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch). The policy
// op takes pads only (romdev 0.159.0), so the run stops for each pointer play, plays its taps here (one input sequence
// a tap, its look in the same call) and the next stretch judges it; a kind both inputs have played goes by the pad.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runLegs } from './lib/bot.mjs';

/* TG_* in games/lampline/src/game.h */
export const KIND = ['none', 'route', 'market', 'deck', 'tickets', 'stand', 'city', 'pay', 'back', 'keep', 'return', 'tunnel_pay', 'tunnel_drop', 'pass'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const NEEDED = [K.route, K.market, K.deck, K.tickets, K.stand, K.city, K.pay, K.back, K.keep, K.return, K.tunnel_pay, K.tunnel_drop];
/* a tunnel the open hand pays with three cards to spare (so its extra can be paid) */
export const goodTunnel = (s, i) => {
  const r = MAPS[s.map].routes[s.target_value[i]], hc = s.hand_colours.slice(s.seat * 9, s.seat * 9 + 9);
  return s.target_kind[i] === 1 && r.kind === 1 && (r.colour ? hc[r.colour] : Math.max(...hc.slice(1))) + hc[0] - r.len >= 3;
};
export const MAPS = JSON.parse(readFileSync(join(ROOT, 'games/lampline/data/maps.json'), 'utf8'));
const UI = { setup: 0, main: 1, station: 2, pay: 3, keep: 4, tunnel: 5, draw2: 6 };

/* the target to aim at for a kind: a tunnel or a grey route first for a claim (they open the payment and tunnel steps) */
export function pick(s, kind, map, want) {
  const kinds = s.target_kind.slice(0, s.targets), vals = s.target_value.slice(0, s.targets);
  const idx = kinds.map((kd, i) => (kd === kind ? i : -1)).filter((i) => i >= 0);
  if (!idx.length) return -1;
  const hc = s.hand_colours.slice(s.seat * 9, s.seat * 9 + 9);
  if (kind === K.route) {
    const R = MAPS[map].routes;
    /* a tunnel the open hand can pay with room to spare (its extra cards too) */
    const spare = (r) => (r.colour ? hc[r.colour] : Math.max(...hc.slice(1))) + hc[0] - r.len;
    const score = (i) => (want.tunnel && R[vals[i]].kind === 1 && spare(R[vals[i]]) >= 3 ? 4 : 0) + (want.pay && R[vals[i]].colour === 0 ? 1 : 0);
    idx.sort((a, b) => score(b) - score(a) || a - b);
  }
  if (kind === K.pay) idx.sort((a, b) => hc[vals[b]] - hc[vals[a]] || a - b); /* the colour held most */
  return idx[0];
}

/* THE DRIVER, as a bot (tests/lib/bot.mjs): generator functions that run inside romdev's sandbox (input({op:'policy'}),
 * one request for a whole stretch) or here (a pointer play: the policy op takes pads only). F is the latest look;
 * every action yields its input steps and gets the look after them. */
let F = null;
const st = () => { const o = {}; for (const key in F) if (key.startsWith('lampline.')) o[key.slice(9)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 8) { yield* act(pressSteps(button, frames)); }
/* step until a person may choose (nothing animating; with only = a seat, until that seat is to move) */
function* settle(limit = 6000, only = -1) {
  let s = st();
  for (let n = 0; n < limit && (s.busy || s.help || s.seat < 0 || s.targets === 0 || (only >= 0 && s.seat !== only)) && !s.over; n += 30) { yield* act([{ frames: 30 }]); s = st(); }
  return s;
}
function* tapAt(i, frames = 8) {
  const px = st().target_px;
  yield* act(tapSteps(Math.round(px[2 * i] * A.k), Math.round(px[2 * i + 1] * A.k), frames));
}
/* the pad: walk the cursor to target i with the direction actions, as a person would: the way nearest the target's
 * direction (a diagonal is two directions held together, as on a d-pad); when a hop does not bring the cursor
 * nearer, the next nearest way */
const WAYS = [[1, 0, ['right']], [1, 1, ['right', 'down']], [0, 1, ['down']], [-1, 1, ['left', 'down']], [-1, 0, ['left']], [-1, -1, ['left', 'up']], [0, -1, ['up']], [1, -1, ['right', 'up']]];
function* hold(buttons) { yield* act(pressSteps(buttons, 8)); }
function* walk(i) {
  for (let n = 0; n < 60; n++) {
    const s = st();
    if (s.cursor === i) return true;
    const px = s.target_px, c = s.cursor;
    const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1], d0 = Math.hypot(dx, dy);
    const ways = WAYS.map(([wx, wy, bt]) => ({ bt, cos: (wx * dx + wy * dy) / (Math.hypot(wx, wy) * d0) })).sort((p, q) => q.cos - p.cos);
    let moved = false;
    for (const w of ways.slice(0, 4)) {
      yield* hold(w.bt);
      const t = st();
      if (t.cursor === i) return true;
      const d1 = Math.hypot(px[2 * i] - t.target_px[2 * t.cursor], px[2 * i + 1] - t.target_px[2 * t.cursor + 1]);
      if (t.cursor !== c && d1 < d0) { moved = true; break; }
      if (t.cursor !== c) { yield* hold(WAYS[(WAYS.findIndex((x) => x[2] === w.bt) + 4) % 8][2]); } /* back where it was */
    }
    if (!moved) return false;
  }
  return st().cursor === i;
}
function note(R, ok, msg) { R.checks.push([ok ? 1 : 0, msg]); return ok; }
const lacksIn = (used, kd) => !used.pad[kd] || !used.pointer[kd];

/* a move's check: the table settled after it, its rules effect (P: {kind, via, before, seat}) */
function* judge(R, P) {
  const { kind, via, before, seat } = P;
  const after = yield* settle();
  const cnt = after[`${via}_kinds`][kind];
  const moved = after.decisions === before.decisions + 1;
  const effect = {
    [K.market]: moved && (after.hand[seat] > before.hand[seat] || after.seat !== seat),
    [K.deck]: moved && after.hand[seat] > before.hand[seat],
    /* a claim with one way to pay is paid at once by the table: two decisions */
    [K.route]: after.decisions >= before.decisions + 1 && after.decisions <= before.decisions + 2 && (after.mode === UI.pay || after.mode === UI.tunnel || after.routes[seat] > before.routes[seat] || after.seat !== seat),
    [K.tickets]: moved && after.mode === UI.keep,
    [K.keep]: moved && after.tickets[seat] === before.tickets[seat] + 1,
    [K.return]: moved && after.tickets[seat] === before.tickets[seat] && (after.targets < before.targets || after.mode !== UI.keep),
    [K.stand]: after.decisions === before.decisions && after.mode === UI.station,
    [K.city]: after.decisions >= before.decisions + 1 && after.decisions <= before.decisions + 2 && (after.mode === UI.pay || after.stations[seat] > before.stations[seat]),
    [K.pay]: moved && (after.routes[seat] > before.routes[seat] || after.stations[seat] > before.stations[seat] || after.mode === UI.tunnel || after.seat !== seat),
    [K.back]: moved && after.mode === UI.main && after.seat === seat,
    [K.tunnel_pay]: moved && after.routes[seat] === before.routes[seat] + 1,
    [K.tunnel_drop]: moved && after.routes[seat] === before.routes[seat] && after.seat !== seat,
    [K.pass]: moved,
  }[kind];
  const fresh = !R.used[via][kind];
  R.used[via][kind] = cnt;
  if (!note(R, after.last_kind === kind && cnt >= 1 && effect,
    `${A.gpu}: ${KIND[kind]} by ${via} for seat ${seat} (turn ${before.turns}): decisions ${before.decisions} to ${after.decisions}, mode ${before.mode} to ${after.mode}, last ${KIND[after.last_kind]}, rules ${effect ? 'changed as expected' : 'NOT changed as expected'}`)) return false;
  if (fresh && R.shots < 24 && A.shots) { R.shots++; yield { shot: `${A.gpu}-${String(R.shots).padStart(2, '0')}-${KIND[kind]}-${via}` }; if (A.policy) yield* act([{ frames: 1 }]); }
  return !NEEDED.every((kd) => R.used.pad[kd] && R.used.pointer[kd]);
}

/* THE MOVES BOT (A.bot 'moves'): state in R (JSON); a pointer play stops the policy leg (R.pending), is tapped here
 * (A.once) and judged at the start of the next leg (R.post) */
function* movesMain(R) {
  if (A.once) {
    const { target, kind } = R.pending, s = st();
    R.pending = null;
    if (s.cursor !== target) yield* tapAt(target);
    yield* tapAt(target, 8);
    R.post = { kind, via: 'pointer', before: s, seat: s.seat };
    return;
  }
  if (R.post) { const P = R.post; R.post = null; if (!(yield* judge(R, P))) { R.done = true; return; } }
  const used = R.used;
  for (; R.iter < 900; R.iter++) {
    const s = yield* settle();
    if (s.over || s.turns > A.maxTurns) break;
    const kinds = s.target_kind.slice(0, s.targets);
    for (const kd of new Set(kinds)) R.offered[kd]++;
    const lacks = (kd) => lacksIn(used, kd);
    const want = { tunnel: lacks(K.tunnel_pay) || lacks(K.tunnel_drop), pay: lacks(K.pay) || lacks(K.back) };
    /* the rarest kinds first; back only from the payment step (the station step's back is the same plate) */
    const order = [K.tunnel_pay, K.tunnel_drop, K.back, K.pay, K.city, K.stand, K.return, K.keep, K.tickets, K.route, K.market, K.deck];
    let kind = order.find((kd) => kinds.includes(kd) && lacks(kd) && !(kd === K.back && s.mode !== UI.pay));
    if (kind === K.tickets && s.trains[s.seat] < 12) kind = undefined;
    /* a tunnel's extra is paid from a big hand: gather cards first while a tunnel step is still to play */
    const tunnelOffered = kinds.some((kd, i) => goodTunnel(s, i));
    if (want.tunnel && s.mode === 1 && !lacks(K.route) && [K.route, K.market, K.deck, K.tickets, undefined].includes(kind))
      kind = tunnelOffered ? K.route : kinds.includes(K.market) ? K.market : kinds.includes(K.deck) ? K.deck : kind; /* no tickets late: keep the game moving */
    if (s.mode === UI.pay && kind === K.back && (used.pad[K.back] + used.pointer[K.back]) % 2 === 1 && !lacks(K.pay)) kind = K.pay;
    let target = kind !== undefined ? pick(s, kind, s.map, want) : -1;
    if (target < 0) { target = s.cursor; kind = kinds[target]; }
    if (kind === K.back && s.mode !== UI.pay) { target = kinds.indexOf(K.pay) >= 0 ? kinds.indexOf(K.pay) : s.cursor; kind = kinds[target]; }
    /* a kind both inputs have played goes by the pad (the pointer's own plays are the ones it still lacks) */
    const via = !used.pad[kind] ? 'pad' : !used.pointer[kind] ? 'pointer' : 'pad';
    if (via === 'pointer') { R.pending = { target, kind }; R.iter++; return; }
    if (!note(R, yield* walk(target), `${A.gpu}: the pad walks the cursor to a ${KIND[kind]} target`)) break;
    yield* press('south', 8);
    if (!(yield* judge(R, { kind, via, before: s, seat: s.seat }))) break;
  }
  R.done = true;
}

/* THE NEWCOMER (A.bot 'newcomer', tests/lampline-newcomer.mjs): one pad against CPU Easy, from what the screen shows */
function* newcomerMain(R) {
  const used = new Array(16).fill(0);
  yield* act([{ frames: 120 }]);
  R.help = st().help;
  yield* press('south', 20);
  R.reached = 0;
  for (let iter = 0; iter < 1500; iter++) {
    const s = yield* settle(20000, 0);
    if (s.over) break;
    const kinds = s.target_kind.slice(0, s.targets);
    const lacks = (kd) => !used[kd];
    const want = { tunnel: lacks(K.tunnel_pay) || lacks(K.tunnel_drop), pay: lacks(K.pay) || lacks(K.back) };
    const order = [K.tunnel_pay, K.tunnel_drop, K.back, K.pay, K.city, K.stand, K.return, K.keep, K.tickets, K.route, K.market, K.deck];
    let kind = order.find((kd) => kinds.includes(kd) && lacks(kd) && !(kd === K.back && s.mode !== UI.pay));
    if (kind === K.tickets && s.trains[s.seat] < 12) kind = undefined;
    /* a tunnel's extra is paid from a big hand: gather cards first while a tunnel step is still to play */
    const tunnelOffered = kinds.some((kd, i) => goodTunnel(s, i));
    if (want.tunnel && s.mode === 1 && !lacks(K.route) && [K.route, K.market, K.deck, K.tickets, undefined].includes(kind))
      kind = tunnelOffered ? K.route : kinds.includes(K.market) ? K.market : kinds.includes(K.deck) ? K.deck : kind;
    let target = kind !== undefined ? pick(s, kind, s.map, want) : -1;
    if (target < 0) target = s.cursor; /* the table's suggestion */
    if (target < 0) { yield* act([{ frames: 30 }]); continue; }
    /* (every reach is judged; a miss is reported, the reaches counted) */
    if (!(yield* walk(target))) { note(R, false, `${A.gpu}: the pad walks the cursor to a ${KIND[kinds[target]]} target`); break; }
    R.reached++;
    yield* press('south', 8);
    const after = st();
    if (after.last_kind) used[after.last_kind] = 1;
  }
  yield* settle(20000);
  R.used = used;
}

function* main(A0, f, R) {
  F = f;
  if (A.bot === 'moves') { yield* movesMain(R); return; }
  yield* newcomerMain(R);
}

/* the maps' routes the bot reads (kind, colour, length) */
const ROUTES = MAPS.map((m) => ({ routes: m.routes.map((r) => ({ kind: r.kind, colour: r.colour, len: r.len })) }));
/* the bot's source: the constants, the rules helpers and the driver above, for romdev's sandbox */
export const BOT_SRC = [
  `const KIND = ${JSON.stringify(KIND)}, K = ${JSON.stringify(K)}, NEEDED = ${JSON.stringify(NEEDED)}, UI = ${JSON.stringify(UI)}, MAPS = ${JSON.stringify(ROUTES)};`,
  PAD_SRC,
  `const goodTunnel = ${goodTunnel};`, pick,
  `let F = null; const st = ${st}; ${act} ${press} ${settle} ${tapAt} const WAYS = ${JSON.stringify(WAYS)}; ${hold} ${walk} ${note} const lacksIn = ${lacksIn};`,
  judge, movesMain, newcomerMain, main,
].join('\n');
export const llFields = (h) => fieldNames(h, 'lampline.');
export const kOf = (h) => (h.loaded.fbWidth || 1280) / 1280;
const asState = (f) => { const o = {}; for (const [key, v] of Object.entries(f)) if (key.startsWith('lampline.')) o[key.slice(9)] = v; return o; };

async function drive(gpu, OUT, { control = false, maxTurns = 160 } = {}) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  let failed = 0;
  const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
  try {
    await h.command(`env LAMPLINE_SEATS=h,h LAMPLINE_SEED=5 LAMPLINE_FAST=1 LAMPLINE_MAP=2${control ? ' LAMPLINE_TEST_HIDE=10' : ''}`);
    const fields = await llFields(h);
    const seq = async (steps) => asState((await call('input', { op: 'sequence', fields, steps: steps.map((x) => ({ input: { ports: x.ports || [{}] }, frames: x.frames })) }, h.session)).fields);
    /* 120 frames, then confirm when the card shows (one sequence each, its look) */
    let s = await seq([{ frames: 120 }]);
    if (s.help) s = await seq([{ frames: 2 }, { ports: [{ south: true }], frames: 3 }, { frames: 15 }]);
    check(s.help === 0 && s.map === 2, `${gpu}: the match is open on The Alps, the card closed (map ${s.map})`);
    const R0 = { used: { pad: new Array(16).fill(0), pointer: new Array(16).fill(0) }, offered: new Array(16).fill(0), shots: 0, iter: 0, checks: [], pending: null, post: null };
    const { R, calls } = await runLegs(h, { src: BOT_SRC, args: { bot: 'moves', gpu, maxTurns, k: kOf(h), shots: !!OUT }, fields, R: R0, shotDir: OUT });
    for (const [ok, msg] of R.checks) check(ok, msg);
    const used = R.used, offered = R.offered;
    const missing = [];
    for (const kd of NEEDED) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.return] && !used.pointer[K.return] && offered[K.return] === 0 && used.pad[K.keep] + used.pointer[K.keep] > 0,
      `CONTROL ${gpu}: with send back left off the table it is never played (pad ${used.pad[K.return]}, pointer ${used.pointer[K.return]}, offered ${offered[K.return]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${NEEDED.map((kd) => `${KIND[kd]} ${used.pad[kd]}`).join(', ')}; pointer ${NEEDED.map((kd) => `${KIND[kd]} ${used.pointer[kd]}`).join(', ')} (${calls} bot requests)`);
  } finally {
    await h.close();
  }
  return failed;
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lampline-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2), oi = argv.indexOf('--out');
  const OUT = resolve(ROOT, oi >= 0 ? argv[oi + 1] : 'out/lampline-moves');
  mkdirSync(OUT, { recursive: true });
  let failed = 0;
  for (const gpu of gpusArg(process.argv)) failed += await drive(gpu, OUT);
  failed += await drive(gpusArg(process.argv)[0], null, { control: true, maxTurns: 12 });
  console.log(failed ? `${failed} failed` : 'lampline moves: all passed');
  process.exit(failed ? 1 : 0);
}
