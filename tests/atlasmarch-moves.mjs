// Atlas March: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/atlasmarch-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/atlasmarch-moves]
//
// Three hot seats (people all: the free pad drives whoever is to move; seed 5, no pauses). A move of several parts is
// chosen a part at a time on the table (an attack: the region it comes from, the region it goes into, then a roll
// plaque; a count of troops: the region, then a count plaque; a trade: three cards, then the trade plaque), each part
// through the same input. At each choice the driver picks a kind of move that still lacks a pad or a pointer play
// (choose the goal, set a starting troop, name a capital, trade a set, keep the cards, set troops down, attack, roll
// till it falls, stop, move in, fortify, end the turn), walks or taps its parts and checks that the rules state shows it
// (a troop more on the board, a capital named, a set traded, the dice rolled, a region taken and filled, a move made, the
// turn passed). Every kind must be played through each input. The main game conquers the world (chosen by the pad); a
// second load chooses capitals by the pointer and names capitals by the pad and the pointer.
// CONTROL that must fail: ATLASMARCH_TEST_HIDE=blitz (the rules allow rolling till it falls but the table never offers
// it): it is never played, by either input.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

export const KIND = ['', 'mode', 'setup', 'capital', 'trade', 'keep', 'place', 'attack', 'blitz', 'stop', 'occupy', 'fortify', 'end'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const PH = { mode: 0, deal: 1, setup: 2, capital: 3, trade: 4, place: 5, attack: 6, battle: 7, occupy: 8, draw: 9, fortify: 10, over: 11 };
/* step targets (am.tkind 20 + the act type) */
export const STEP = { from: 22, to: 23, card: 24, bonus: 25, back: 26, minus: 27, plus: 28 };
/* plaque roles (am.targ of a plaque) */
export const BR = { world: 1, capitals: 2, trade: 3, keep: 4, stop: 5, end: 6, back: 7, minus: 8, count: 9, plus: 10, half: 11, all: 12, roll1: 13, roll2: 14, roll3: 15, blitz: 16 };
export const NT = 42, CARD0 = 42, BTN0 = 54;

export async function driver(h) {
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('am.')) o[k.slice(3)] = v; return o; };
  const k = (h.loaded.fbWidth || 1280) / 1280; /* canvas px (1280 wide) to the cart's pixels */
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons: [button], until: at + 5 }], at + frames); };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).tpx;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
  const pressWay = async (buttons, frames = 7) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons, until: at + 5 }], at + frames); };
  /* the pad: walk the cursor to target i, the way a person reads the screen (the way nearest the target's direction first) */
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
  /* choose target i through `via`: the pad walks there and confirms; the pointer taps it (the cursor goes there) and
   * taps again */
  const choose = async (i, via) => {
    if (via === 'pad') {
      if (!(await walk(i))) return false;
      await press('south', 7);
    } else {
      if ((await st()).cursor !== i) await tapAt(i, 4);
      await tapAt(i, 7);
    }
    return true;
  };
  return { st, press, tapAt, walk, choose };
}

/* target helpers over a state */
export const lit = (s, kind) => s.tkind.map((x, i) => (x === kind ? i : -1)).filter((i) => i >= 0);
export const plaque = (s, role) => { for (let i = BTN0; i < s.tkind.length; i++) if (s.tkind[i] && s.targ[i] === role) return i; return -1; };
/* the attack with the best odds: the from with the most troops over its weakest lit neighbour (read after the from step) */
export function bestFrom(s) {
  let best = -1;
  for (const t of lit(s, STEP.from)) if (best < 0 || s.tr[t] > s.tr[best]) best = t;
  return best;
}
export function weakestTo(s) {
  let best = -1;
  for (const t of lit(s, STEP.to)) if (best < 0 || s.tr[t] < s.tr[best]) best = t;
  return best;
}

/* play one move of `want` kind through `via`, part by part; returns false when the table offers no way to it now */
export async function playKind(d, want, via, { goal = 'world' } = {}) {
  let s = await d.st();
  const go = async (i) => { const ok = await d.choose(i, via); s = await d.st(); return ok; };
  switch (want) {
  case K.mode: { const p = plaque(s, goal === 'capitals' ? BR.capitals : BR.world); return p >= 0 && go(p); }
  case K.setup:
  case K.capital: { const t = lit(s, want); return t.length > 0 && go(t[t.length - 1]); }
  case K.keep: { const p = plaque(s, BR.keep); return p >= 0 && go(p); }
  case K.stop: { for (let n = 0; n < 3 && s.stage && plaque(s, BR.back) >= 0; n++) await go(plaque(s, BR.back)); const p = plaque(s, BR.stop); return p >= 0 && go(p); }
  case K.end: { for (let n = 0; n < 3 && s.stage && plaque(s, BR.back) >= 0; n++) await go(plaque(s, BR.back)); const p = plaque(s, BR.end); return p >= 0 && go(p); }
  case K.trade: {
    for (let n = 0; n < 4 && plaque(s, BR.trade) < 0; n++) {
      const c = lit(s, STEP.card).find((i) => !s.pick[i - CARD0]);
      if (c === undefined || !(await go(c))) return false;
    }
    const p = plaque(s, BR.trade);
    if (p < 0) return false;
    await go(p);
    if (s.stage === 4) { const r = lit(s, K.trade); return r.length > 0 && go(r[0]); } /* the 2 extra troops: a region */
    return true;
  }
  case K.place: {
    if (s.stage === 0) { const t = lit(s, STEP.from); if (!t.length) return false; await go(t[0]); }
    const p = via === 'pointer' && plaque(s, BR.half) >= 0 ? plaque(s, BR.half) : plaque(s, BR.count);
    return p >= 0 && go(p);
  }
  case K.attack:
  case K.blitz: {
    if (s.stage === 0) { const f = bestFrom(s); if (f < 0) return false; await go(f); }
    if (s.stage === 1) { const t = weakestTo(s); if (t < 0) return false; await go(t); }
    const p = want === K.blitz ? plaque(s, BR.blitz) : [BR.roll3, BR.roll2, BR.roll1].map((r) => plaque(s, r)).find((i) => i >= 0);
    return p !== undefined && p >= 0 && go(p);
  }
  case K.occupy: { const p = plaque(s, via === 'pad' ? BR.all : BR.count); return p >= 0 && go(p); }
  case K.fortify: {
    if (s.phase !== PH.fortify) return false;
    if (s.stage === 0) { const f = lit(s, STEP.from); if (!f.length) return false; await go(f.sort((a, b) => s.tr[b] - s.tr[a])[0]); }
    if (s.stage === 1) { const t = lit(s, STEP.to); if (!t.length) return false; await go(t[0]); }
    const p = plaque(s, via === 'pad' ? BR.count : BR.all) >= 0 ? plaque(s, via === 'pad' ? BR.count : BR.all) : plaque(s, BR.count);
    return p >= 0 && go(p);
  }
  default: return false;
  }
}

/* did the rules do what the kind says? (b before, a after) */
export function effect(want, b, a) {
  const seat = b.turn, sum = (x) => x.reduce((p, q) => p + q, 0);
  switch (want) {
  case K.mode: return a.phase === PH.setup;
  case K.setup: return sum(a.tr) === sum(b.tr) + 1;
  case K.capital: return a.turn !== b.turn || a.phase !== b.phase;
  case K.trade: return a.sets === b.sets + 1 && a.cards[seat] === b.cards[seat] - 3;
  case K.keep: return a.phase === PH.place || a.phase === PH.attack;
  case K.place: return a.pending < b.pending || a.phase !== b.phase;
  case K.attack:
  case K.blitz: return sum(a.tr) < sum(b.tr);
  case K.stop: return a.phase === PH.fortify || a.phase === PH.draw;
  case K.occupy: return a.phase !== PH.occupy;
  case K.fortify:
  case K.end: return a.turn !== seat || a.phase !== PH.fortify;
  default: return false;
  }
}

/* the kinds the table can lead to now (directly or through parts) */
export function offered(s) {
  const o = new Set();
  for (let i = 0; i < s.tkind.length; i++) if (s.tkind[i] > 0 && s.tkind[i] < 20) o.add(s.tkind[i]);
  if (s.phase === PH.place) o.add(K.place);
  if (s.phase === PH.attack && (s.stage === 0 ? lit(s, STEP.from).length : true)) { o.add(K.attack); if (plaque(s, BR.blitz) >= 0 || s.stage < 2) o.add(K.blitz); }
  if (s.phase === PH.fortify && lit(s, STEP.from).length) o.add(K.fortify);
  if (s.phase === PH.trade && lit(s, STEP.card).length) o.add(K.trade);
  if (s.phase === PH.occupy) o.add(K.occupy);
  return o;
}

async function drive(gpu, { control = false, maxMoves = 900 } = {}) {
  const h = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const d = await driver(h);
  const used = { pad: new Array(13).fill(0), pointer: new Array(13).fill(0) };
  let blitzOffered = 0, shots = 0;
  try {
    await h.command(`env ATLASMARCH_SEATS=h,h,h ATLASMARCH_SEED=5 ATLASMARCH_FAST=1${control ? ' ATLASMARCH_TEST_HIDE=blitz' : ''}`);
    await h.step(90);
    let s = await d.st();
    if (s.help) { await d.press('south', 20); s = await d.st(); }
    check(s.help === 0 && s.phase === PH.mode, `${gpu}: the match is open, the card closed (phase ${s.phase})`);
    const PREFER = [K.keep, K.trade, K.occupy, K.blitz, K.fortify, K.mode, K.attack, K.stop, K.end, K.place, K.setup];
    const failedAt = {};
    for (let iter = 0; iter < maxMoves; iter++) {
      s = await d.st();
      if (s.winner >= 0 || s.turn < 0) break;
      if (KIND.slice(1).every((_, i) => i + 1 === K.capital || (used.pad[i + 1] && used.pointer[i + 1]))) break;
      const off = offered(s);
      if (plaque(s, BR.blitz) >= 0) blitzOffered++;
      /* a kind still missing an input, else what keeps the game moving */
      let want = PREFER.find((kd) => off.has(kd) && failedAt[kd] !== s.decisions && (!used.pad[kd] || !used.pointer[kd]) && !(kd === K.stop && s.took === 0 && s.round < 1));
      if (want === K.keep && !(used.pad[K.trade] && used.pointer[K.trade]) && off.has(K.trade) && (used.pad[K.keep] || used.pointer[K.keep])) want = K.trade;
      if (!want || (want === K.end && off.has(K.fortify))) want = s.phase === PH.attack ? (s.took > 1 || s.round > 30 ? K.stop : K.blitz) : [...off][0];
      if (s.phase === PH.attack && want === K.attack && s.stage === 0 && !lit(s, STEP.from).length) want = K.stop;
      if (s.phase === PH.attack && (want === K.attack || want === K.blitz) && s.stage === 0 && !lit(s, STEP.from).length) want = K.stop;
      const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const before = s;
      const okWay = await playKind(d, want, via);
      const after = await d.st();
      if (!okWay) {
        /* no way to that kind from here: take the table's suggestion with the pad to move on */
        failedAt[want] = after.decisions;
        if (after.decisions === before.decisions) await d.press('south', 8);
        continue;
      }
      const cnt = after[`${via}_kinds`][want];
      const fx = effect(want, before, after);
      const fresh = !used[via][want];
      used[via][want] = cnt;
      if (!check(cnt >= 1 && after.last_kind === want && fx,
        `${gpu}: ${KIND[want]} by ${via} for seat ${before.turn} (round ${before.round}): last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (fresh && !control && shots < 26) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${KIND[want]}-${via}.png`)); }
    }
    /* the truth: the cart's own counts of moves by the pad and by the pointer */
    s = await d.st();
    for (let kd = 1; kd <= 12; kd++) used.pad[kd] = Math.max(used.pad[kd], s.pad_kinds[kd] || 0), used.pointer[kd] = Math.max(used.pointer[kd], s.pointer_kinds[kd] || 0);
  } finally {
    await h.close();
  }
  /* the goal by the other input (capitals), on a load of its own; then the starting troops and the capitals, named by
   * the pad and by the pointer */
  if (!control) {
    const h2 = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}-moves-goal` });
    try {
      const d2 = await driver(h2);
      await h2.command('env ATLASMARCH_SEATS=h,h,h ATLASMARCH_SEED=6 ATLASMARCH_FAST=1 ATLASMARCH_HELP=0');
      await h2.step(90);
      let s = await d2.st();
      /* the tooltip: the pointer resting (no press) on a lit plaque shows its box at once, for that plaque */
      {
        const i = s.tkind.findIndex((v, t) => t >= BTN0 && v > 0);
        const k = (h2.loaded.fbWidth || 1280) / 1280, b0 = await h2.state();
        await call('input', { op: 'pointer', x: Math.round(s.tpx[2 * i] * k), y: Math.round(s.tpx[2 * i + 1] * k), left: false }, h2.session);
        await h2.step(6);
        const b1 = await h2.state();
        check(i >= 0 && b1['bk.tip_shown'] > b0['bk.tip_shown'] && b1['bk.tip_focus'] === 1024 + 102 + (i - BTN0) /* the plaque's HUD region (src/tips.c R_BTN0) */ && b1['bk.tip_pointer'] === 1,
          `${gpu}: the pointer resting on plaque ${i} shows its tooltip (shown ${b0['bk.tip_shown']} -> ${b1['bk.tip_shown']}, focus ${b1['bk.tip_focus']}, by the pointer ${b1['bk.tip_pointer']})`);
        s = await d2.st();
      }
      const via = used.pointer[K.mode] ? 'pad' : 'pointer';
      if (await playKind(d2, K.mode, via, { goal: 'capitals' })) {
        const a2 = await d2.st();
        if (check(effect(K.mode, s, a2) && a2.goal === 1, `${gpu}: the goal by ${via}: capitals`)) used[via][K.mode]++;
      }
      for (let n = 0; n < 200; n++) {
        s = await d2.st();
        if (s.phase !== PH.setup) break;
        await d2.press('south', 6); /* (the suggestion: a starting troop) */
      }
      for (const v of ['pad', 'pointer']) {
        s = await d2.st();
        if (s.phase !== PH.capital) break;
        const ok = await playKind(d2, K.capital, v);
        const a2 = await d2.st();
        if (check(ok && effect(K.capital, s, a2) && a2[`${v}_kinds`][K.capital] >= 1, `${gpu}: a capital named by ${v} (seat ${s.turn})`)) used[v][K.capital]++;
      }
    } finally {
      await h2.close();
    }
  }
  const missing = [];
  for (let kd = 1; kd <= 12; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
  if (control) check(!used.pad[K.blitz] && !used.pointer[K.blitz] && blitzOffered === 0 && used.pad[K.attack] + used.pointer[K.attack] > 0,
    `CONTROL ${gpu}: with rolling till it falls left off the table it is never played (pad ${used.pad[K.blitz]}, pointer ${used.pointer[K.blitz]}, offered ${blitzOffered}): caught`);
  else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
  console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
}

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
let OUT = '';
if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/atlasmarch-moves.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'atlasmarch-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2), outIdx = argv.indexOf('--out');
  OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/atlasmarch-moves');
  mkdirSync(OUT, { recursive: true });
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true, maxMoves: 260 });
  console.log(failed ? `${failed} failed` : 'atlasmarch moves: all passed');
  process.exit(failed ? 1 : 0);
}
