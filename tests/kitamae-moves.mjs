// Kitamae: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/kitamae-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/kitamae-moves]
//
// Two hot seats (both people, the free pad drives whoever is to move; seed 5, no pauses). At each choice the driver
// looks at what the table lights (ki.tkind) and picks a kind of move that still lacks a pad or a pointer play: play a
// card, pick up a traveller, move it, start building, build, end the turn, a province's goods, take coins, buy a good,
// sell a good, copy a pile, buy a card, hire. When a card must be played it picks one whose action reaches a kind still
// missing (ki.ttype names each hand card's kind). Among targets of a kind it takes the one the table rates best
// (ki.tval). The pad walks the cursor there with the direction actions and confirms; the pointer taps the target (the
// cursor goes there), then taps it again. After each move the rules state must show it (a hand card gone, a traveller
// lifted or moved, a house more, the turn passed, goods or coins changed, a card more in the hand, a traveller more on
// the map). Every kind must be played through each input.
// CONTROL that must fail: KITAMAE_TEST_HIDE=copy (the rules allow an Envoy's copy but the table never offers it): copy
// is never played, by either input.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const MAIN = process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/kitamae-moves.mjs');
if (MAIN && !process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'kitamae-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/kitamae-moves');
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
export const KIND = ['', 'play', 'lift', 'drop', 'buildnow', 'build', 'done', 'prod', 'coins', 'buy', 'sell', 'copy', 'card', 'hire'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const PH = { setup: 0, play: 1, move: 2, drop: 3, build: 4, steward: 5, trade: 6, envoy: 7, buycard: 8, hire: 9, settler: 10, over: 11 };
/* card kinds (rules.h) and the moves their actions offer */
export const CT = { builder: 0, steward: 1, merchant: 2, envoy: 3, broker: 4, agent: 5, magistrate: 6, settler: 7 };
export const LEADS = { 0: [K.lift, K.drop, K.buildnow, K.build], 1: [K.prod, K.coins], 2: [K.buy, K.sell], 3: [K.copy], 4: [K.card], 5: [K.card], 6: [K.hire], 7: [K.hire, K.coins] };

export async function driver(h) {
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('ki.')) o[k.slice(3)] = v; return o; };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + frames); };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).tpx;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  /* the pad: walk the cursor to target i, the way (of eight) pointing nearest the target first */
  const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
  const pressWay = async (buttons, frames = 7) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons, until: at + 5 }], at + frames); };
  const walk = async (i) => {
    const seen = new Set();
    for (let n = 0; n < 80; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      seen.add(s.cursor);
      const px = s.tpx, c = s.cursor;
      const ang = Math.atan2(px[2 * i + 1] - px[2 * c + 1], px[2 * i] - px[2 * c]);
      const order = WAYS.map((w, j) => ({ w, d: Math.abs(((ang - (j * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
      let moved = false;
      for (const { w, d } of order) {
        if (d > Math.PI / 2 + 0.01) break;
        await pressWay(w);
        const now = (await st()).cursor;
        if (now !== c) { moved = true; break; }
      }
      if (!moved) return false;
    }
    return (await st()).cursor === i;
  };
  return { st, press, tapAt, walk };
}

export function pick(s, want, filter = () => true) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && filter(t) && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
const sum = (a) => a.reduce((x, y) => x + y, 0);
const goodsOf = (s, seat) => sum(s.goods.slice(seat * 5, seat * 5 + 5));
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  const passed = a.turn !== seat;
  switch (want) {
  case K.play: return a.decisions === b.decisions + 1 && (a.hand[seat] !== b.hand[seat] || passed || a.phase !== PH.play);
  case K.lift: return a.phase === PH.drop && a.lifted >= 0;
  case K.drop: return a.lifted < 0 && (a.mp < b.mp || passed || a.phase !== PH.move);
  case K.buildnow: return a.phase !== PH.move;
  case K.build: return a.houses[seat] === b.houses[seat] + 1;
  case K.done: return passed;
  case K.prod: return passed && goodsOf(a, seat) >= goodsOf(b, seat);
  case K.coins: return passed && a.money[seat] >= b.money[seat];
  case K.buy: return a.money[seat] < b.money[seat] && goodsOf(a, seat) === goodsOf(b, seat) + 1;
  case K.sell: return a.money[seat] > b.money[seat] && goodsOf(a, seat) === goodsOf(b, seat) - 1;
  case K.copy: return b.phase === PH.envoy && a.phase !== PH.envoy;
  case K.card: return a.hand[seat] === b.hand[seat] + 1;
  case K.hire: return a.board[seat] === b.board[seat] + 1;
  default: return false;
  }
}

/* the kind to play now: the rarest still missing on `need` (a Set), else the table's suggestion */
const RARE = [K.copy, K.build, K.hire, K.card, K.sell, K.buy, K.coins, K.prod, K.drop, K.lift, K.buildnow, K.done, K.play];
export function choose(s, need) {
  const kinds = s.tkind;
  if (s.phase === PH.play) {
    /* a card whose action reaches a missing kind, the rarest first */
    for (const kd of RARE) {
      if (!need.has(kd) || kd === K.play) continue;
      const t = pick(s, K.play, (i) => (LEADS[s.ttype[i]] || []).includes(kd));
      if (t >= 0) return { want: K.play, target: t };
    }
    return { want: K.play, target: kinds[s.cursor] === K.play ? s.cursor : pick(s, K.play) };
  }
  /* still to build: use every step first, so the travellers stand next to as many towns as they can */
  if (need.has(K.build) && s.phase === PH.move && kinds.includes(K.lift)) return { want: K.lift, target: pick(s, K.lift) };
  for (const kd of RARE) if (kinds.includes(kd) && need.has(kd) && !(kd === K.done && kinds.some((x) => x && x !== K.done && need.has(x)))) return { want: kd, target: pick(s, kd) };
  return { want: kinds[s.cursor], target: s.cursor };
}

async function drive(gpu, { control = false, maxTurns = 160 } = {}) {
  const h = await openCart('kitamae', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const { st, press, tapAt, walk } = await driver(h);
  const used = { pad: new Array(KIND.length).fill(0), pointer: new Array(KIND.length).fill(0) };
  const offered = new Array(KIND.length).fill(0);
  let shots = 0;
  if (!control) mkdirSync(OUT, { recursive: true });
  try {
    await h.command(`env KITAMAE_SEATS=h,h KITAMAE_SEED=5 KITAMAE_FAST=1${control ? ' KITAMAE_TEST_HIDE=copy' : ''}`);
    await h.step(120);
    let s = await st();
    if (s.help) { await press('south', 20); s = await st(); }
    check(s.help === 0 && s.phase === PH.play, `${gpu}: the match is open, the card closed (phase ${s.phase})`);
    for (let iter = 0; iter < 2500; iter++) {
      s = await st();
      if (s.winner >= 0 || s.turns > maxTurns || s.turn < 0) break;
      const seat = s.turn;
      for (const kd of new Set(s.tkind)) if (kd) offered[kd]++;
      const need = new Set(KIND.map((_, i) => i).filter((i) => i && (!used.pad[i] || !used.pointer[i])));
      const { want, target } = choose(s, need);
      if (target < 0) { if (!control) check(false, `${gpu}: no target for ${KIND[want]}`); break; } /* (the control's Envoy can be left with nothing lit) */
      const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const before = s;
      if (via === 'pad') {
        if (!check(await walk(target), `${gpu}: the pad walks the cursor to a ${KIND[want]} target (${target})`)) break;
        await press('south', 8);
      } else {
        if (s.cursor !== target) await tapAt(target, 4);
        await tapAt(target, 8);
      }
      const after = await st();
      const cnt = after[`${via}_kinds`][want];
      const fx = effect(want, before, after, seat);
      const fresh = !used[via][want];
      used[via][want] = cnt;
      if (!check(after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && fx,
        `${gpu}: ${KIND[want]} by ${via} for seat ${seat} (turn ${before.turns}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (fresh && !control && shots < 26) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${KIND[want]}-${via}.png`)); }
      if (KIND.slice(1).every((_, i) => used.pad[i + 1] && used.pointer[i + 1])) break;
    }
    const missing = [];
    for (let kd = 1; kd < KIND.length; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.copy] && !used.pointer[K.copy] && offered[K.copy] === 0 && used.pad[K.play] + used.pointer[K.play] > 0,
      `CONTROL ${gpu}: with copy left off the table it is never played (pad ${used.pad[K.copy]}, pointer ${used.pointer[K.copy]}, offered ${offered[K.copy]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

if (MAIN) {
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true, maxTurns: 30 });
  console.log(failed ? `${failed} failed` : 'kitamae moves: all passed');
  process.exit(failed ? 1 : 0);
}
