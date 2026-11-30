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
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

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

export async function driver(h) {
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('lampline.')) o[k.slice(9)] = v; return o; };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + frames); };
  /* step until a person may choose (nothing animating; with only = a seat, until that seat is to move) */
  const settle = async (limit = 6000, only = -1) => {
    let s = await st();
    for (let n = 0; n < limit && (s.busy || s.help || s.seat < 0 || s.targets === 0 || (only >= 0 && s.seat !== only)) && !s.over; n += 30) { await h.step(30); s = await st(); }
    return s;
  };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).target_px;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  /* the pad: walk the cursor to target i with the direction actions, as a person would: the way nearest the target's
   * direction (a diagonal is two directions held together, as on a d-pad); when a hop does not bring the cursor
   * nearer, the next nearest way */
  const WAYS = [[1, 0, ['right']], [1, 1, ['right', 'down']], [0, 1, ['down']], [-1, 1, ['left', 'down']], [-1, 0, ['left']], [-1, -1, ['left', 'up']], [0, -1, ['up']], [1, -1, ['right', 'up']]];
  const hold = async (buttons) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons, until: at + 5 }], at + 8); };
  const walk = async (i) => {
    for (let n = 0; n < 60; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      const px = s.target_px, c = s.cursor;
      const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1], d0 = Math.hypot(dx, dy);
      const ways = WAYS.map(([wx, wy, bt]) => ({ bt, cos: (wx * dx + wy * dy) / (Math.hypot(wx, wy) * d0) })).sort((p, q) => q.cos - p.cos);
      let moved = false;
      for (const w of ways.slice(0, 4)) {
        await hold(w.bt);
        const t = await st();
        if (t.cursor === i) return true;
        const d1 = Math.hypot(px[2 * i] - t.target_px[2 * t.cursor], px[2 * i + 1] - t.target_px[2 * t.cursor + 1]);
        if (t.cursor !== c && d1 < d0) { moved = true; break; }
        if (t.cursor !== c) { await hold(WAYS[(WAYS.findIndex((x) => x[2] === w.bt) + 4) % 8][2]); } /* back where it was */
      }
      if (!moved) return false;
    }
    return (await st()).cursor === i;
  };
  return { st, press, settle, tapAt, walk };
}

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

async function drive(gpu, OUT, { control = false, maxTurns = 160 } = {}) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const { st, press, settle, tapAt, walk } = await driver(h);
  let failed = 0;
  const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
  const used = { pad: new Array(16).fill(0), pointer: new Array(16).fill(0) };
  const offered = new Array(16).fill(0);
  try {
    await h.command(`env LAMPLINE_SEATS=h,h LAMPLINE_SEED=5 LAMPLINE_FAST=1 LAMPLINE_MAP=2${control ? ' LAMPLINE_TEST_HIDE=10' : ''}`);
    await h.step(120);
    let s = await st();
    if (s.help) { await press('south', 20); s = await st(); }
    check(s.help === 0 && s.map === 2, `${gpu}: the match is open on The Alps, the card closed (map ${s.map})`);
    let shots = 0;
    for (let iter = 0; iter < 900; iter++) {
      s = await settle();
      if (s.over || s.turns > maxTurns) break;
      const kinds = s.target_kind.slice(0, s.targets);
      for (const kd of new Set(kinds)) offered[kd]++;
      const lacks = (kd) => !used.pad[kd] || !used.pointer[kd];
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
      /* the tunnel: pay when the cards are there, else give up (the table offers only what is legal) */
      const via = !used.pad[kind] ? 'pad' : !used.pointer[kind] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const before = s, seat = s.seat;
      if (process.argv.includes('--debug') && s.mode === UI.tunnel) console.log(`tunnel step: offered ${kinds.map((x) => KIND[x])} hand ${s.hand_colours.slice(seat * 9, seat * 9 + 9)}`);
      if (process.argv.includes('--debug') && kind === K.route) console.log(`claim ${s.target_value[target]} colour ${MAPS[s.map].routes[s.target_value[target]].colour} len ${MAPS[s.map].routes[s.target_value[target]].len} handc ${s.hand_colours.slice(s.seat * 9, s.seat * 9 + 9)} kind ${MAPS[s.map].routes[s.target_value[target]].kind} hand ${s.hand[seat]} want ${JSON.stringify(want)} tunnels offered ${kinds.filter((kd, i) => kd === K.route && MAPS[s.map].routes[s.target_value[i]].kind === 1).length}`);
      if (via === 'pad') {
        if (!check(await walk(target), `${gpu}: the pad walks the cursor to a ${KIND[kind]} target`)) break;
        await press('south', 8);
      } else {
        if (s.cursor !== target) await tapAt(target);
        await tapAt(target, 8);
      }
      const after = await settle();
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
      const fresh = !used[via][kind];
      used[via][kind] = cnt;
      if (!check(after.last_kind === kind && cnt >= 1 && effect,
        `${gpu}: ${KIND[kind]} by ${via} for seat ${seat} (turn ${before.turns}): decisions ${before.decisions} to ${after.decisions}, mode ${before.mode} to ${after.mode}, last ${KIND[after.last_kind]}, rules ${effect ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (fresh && shots < 24 && OUT) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${KIND[kind]}-${via}.png`)); }
      if (NEEDED.every((kd) => used.pad[kd] && used.pointer[kd])) break;
    }
    const missing = [];
    for (const kd of NEEDED) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.return] && !used.pointer[K.return] && offered[K.return] === 0 && used.pad[K.keep] + used.pointer[K.keep] > 0,
      `CONTROL ${gpu}: with send back left off the table it is never played (pad ${used.pad[K.return]}, pointer ${used.pointer[K.return]}, offered ${offered[K.return]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${NEEDED.map((kd) => `${KIND[kd]} ${used.pad[kd]}`).join(', ')}; pointer ${NEEDED.map((kd) => `${KIND[kd]} ${used.pointer[kd]}`).join(', ')}`);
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
