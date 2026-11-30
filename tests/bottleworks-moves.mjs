// Bottleworks: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/bottleworks-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/bottleworks-moves]
//
// Three hot seats (all people, the free pad drives whoever is to move; seed 5, no pauses). At each choice the driver
// looks at what the table lights (bw.tkind) and picks a kind of move that still lacks a pad or a pointer play: pick an
// order tile, bid, drop out, leave crew on the last tile, bring a column's tile to market, add no more, buy, set a tile
// in a bay, keep it for later, set a kept tile, tear one down, done building, hire temps, choose a shift. Among targets
// of that kind it takes the one the table rates best (bw.tval). The pad walks the cursor there with the direction
// actions and confirms; the pointer taps the target (the cursor goes there), then taps it again. After each move the
// rules state must show it (the phase moved on, a tile more in the market, a tile more in a bay or kept, one fewer,
// the turn passed). Every kind must be played through each input. CONTROL that must fail:
// BOTTLEWORKS_TEST_HIDE=keep (the rules allow keeping a tile but the table never offers it): keep is never played.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { tipHover } from './lib/tiphover.mjs';

export const KIND = ['', 'pick', 'bid', 'pass', 'pledge', 'column', 'enough', 'buy', 'place', 'keep', 'setkept', 'tear', 'done', 'hire', 'run'];
export const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
export const PH = { setup: 0, draw: 1, pick: 2, bid: 3, pledge: 4, market: 5, extra: 6, build: 7, place: 8, hire: 9, run: 10, power: 11, over: 12 };
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
export const PREFER = [K.setkept, K.keep, K.enough, K.pledge, K.tear, K.pass, K.bid, K.hire, K.pick, K.run, K.done, K.place, K.buy, K.column];

export async function driver(h) {
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('bw.')) o[k.slice(3)] = v; return o; };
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
  /* the pad: walk the cursor to target i the way a person reads the screen: the way (of eight) that points nearest the
   * target first, the next nearest when that one does not move the cursor */
  const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
  const pressWay = async (buttons, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons, until: at + 5 }], at + frames); };
  const walk = async (i) => {
    for (let n = 0; n < 60; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      const px = s.tpx, c = s.cursor;
      const ang = Math.atan2(px[2 * i + 1] - px[2 * c + 1], px[2 * i] - px[2 * c]);
      const order = WAYS.map((w, j) => ({ w, d: Math.abs(((ang - (j * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
      let moved = false;
      for (const { w, d } of order) {
        if (d > Math.PI / 2 + 0.01) break;
        await pressWay(w);
        if ((await st()).cursor !== c) { moved = true; break; }
      }
      if (!moved) return false;
    }
    return (await st()).cursor === i;
  };
  return { st, press, tapAt, walk };
}

/* which target of a kind to take: the best rated */
export function pick(s, want) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  const moved = a.turn !== seat || a.phase !== b.phase || a.round !== b.round;
  switch (want) {
  case K.pick: return a.phase !== PH.pick || a.turn !== seat; /* (a forced opening bid and a computer reply may follow at once) */
  case K.bid:
  case K.pass: return a.turn !== seat || a.phase !== PH.bid || a.decisions >= b.decisions + 2; /* (a raise may come straight back) */
  case K.pledge: return a.phase !== PH.pledge;
  case K.column: return a.nmarket > b.nmarket || a.phase !== b.phase; /* (a computer player may bring more right after) */
  case K.enough: return a.phase !== PH.extra || a.round !== b.round; /* (a computer player may build right after) */
  case K.buy: return a.cash[seat] <= b.cash[seat] && (a.phase === PH.place || a.placed[seat] === b.placed[seat] + 1 || a.kept[seat] === b.kept[seat] + 1); /* (one bay and no room to keep: it goes in by itself) */
  case K.place: return a.placed[seat] === b.placed[seat] + 1;
  case K.keep: return a.kept[seat] === b.kept[seat] + 1;
  case K.setkept: return a.kept[seat] === b.kept[seat] - 1 && (a.phase === PH.place || a.placed[seat] === b.placed[seat] + 1);
  case K.tear: return a.placed[seat] === b.placed[seat] - 1;
  case K.done:
  case K.hire:
  case K.run: return moved;
  default: return false;
  }
}

/* one move of kind `want` through `via`: returns [ok, after] */
export async function playKind(d, s, want, via, chosen = -1) {
  const target = chosen >= 0 ? chosen : want === s.tkind[s.cursor] ? s.cursor : pick(s, want);
  if (via === 'pad') {
    if (!(await d.walk(target))) return [false, s, `the pad could not walk to target ${target}`];
    await d.press('south', 6);
  } else {
    if (s.cursor !== target) await d.tapAt(target, 4);
    await d.tapAt(target, 6);
  }
  return [true, await d.st(), ''];
}

async function drive(gpu, OUT, check, { control = false, maxRounds = 5 } = {}) {
  const h = await openCart('bottleworks', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const d = await driver(h);
  const used = { pad: new Array(KIND.length).fill(0), pointer: new Array(KIND.length).fill(0) };
  const offered = new Array(KIND.length).fill(0);
  let shots = 0;
  try {
    await h.command(`env BOTTLEWORKS_SEATS=h,h,h BOTTLEWORKS_SEED=5 BOTTLEWORKS_FAST=1${control ? ' BOTTLEWORKS_TEST_HIDE=keep' : ''}`);
    await h.step(90);
    let s = await d.st();
    if (s.help) { await d.press('south', 20); s = await d.st(); }
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    await tipHover(h, check, `${gpu}: the middle seat's panel`, 0.5, 0.079);
    for (let iter = 0; iter < 1500; iter++) {
      s = await d.st();
      if (s.winner >= 0 || s.round > maxRounds || s.turn < 0) break;
      const seat = s.turn, kinds = s.tkind;
      for (const kd of new Set(kinds)) if (kd) offered[kd]++;
      let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]));
      /* building: buy and place what the table suggests before ending, so the works grow and tiles are kept */
      if (!want || (want === K.done && kinds.includes(K.buy) && s.round < 3)) want = kinds[s.cursor] || kinds.find((x) => x);
      if (want === K.tear && s.placed[seat] <= 4) want = kinds[s.cursor] || want; /* (never strip a works bare) */
      const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const [walked, after, why] = await playKind(d, s, want, via);
      if (!check(walked, `${gpu}: ${KIND[want]} by ${via}: ${why || 'reached'}`)) break;
      const cnt = after[`${via}_kinds`][want];
      const fx = effect(want, s, after, seat);
      const fresh = !used[via][want];
      used[via][want] = cnt;
      if (!check(after.decisions === s.decisions + 1 && after.last_kind === want && cnt >= 1 && fx,
        `${gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${s.round}): decisions ${s.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (fresh && !control && shots < 30 && OUT) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${KIND[want]}-${via}.png`)); }
      if (KIND.slice(1).every((_, i) => used.pad[i + 1] && used.pointer[i + 1])) break;
    }
    const missing = [];
    for (let kd = 1; kd < KIND.length; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.keep] && !used.pointer[K.keep] && offered[K.keep] === 0 && used.pad[K.place] + used.pointer[K.place] > 0,
      `CONTROL ${gpu}: with keep left off the table it is never played (pad ${used.pad[K.keep]}, pointer ${used.pointer[K.keep]}, offered ${offered[K.keep]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/bottleworks-moves.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'bottleworks-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2);
  const outIdx = argv.indexOf('--out');
  const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/bottleworks-moves');
  mkdirSync(OUT, { recursive: true });
  let failed = 0;
  const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
  for (const gpu of gpusArg(process.argv)) await drive(gpu, OUT, check);
  await drive(gpusArg(process.argv)[0], null, check, { control: true, maxRounds: 2 });
  console.log(failed ? `${failed} failed` : 'bottleworks moves: all passed');
  process.exit(failed ? 1 : 0);
}
