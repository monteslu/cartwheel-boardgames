// Worsted: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/worsted-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/worsted-moves]
//
// Three hot seats (all people, the free pad drives whoever is to move; no pauses; three players give the markets
// enough tiles that a sale can have a choice of market). At each choice the driver looks at
// what the table lights (wo.tkind) and picks a kind of move that still lacks a pad or a pointer play: build, a canal or
// railway, sell, develop, a loan, scout, pass, a card, done, a free develop. Among targets of that kind it takes the one
// the table rates best (wo.tval). The pad walks the cursor there with the direction actions and confirms; the pointer
// taps the target (the cursor goes there), then taps it again. After each move the rules state must show it (the card
// choice up after an action, a link more, a tile flipped, money 30 more, a card spent, the action closed). Every kind must be
// played through each input.
// CONTROL that must fail: WORSTED_TEST_HIDE=scout (the rules allow scouting but the table never offers it): scout is
// never played, by either input.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { K, PH, fields } from './worsted-play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER && process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/worsted-moves.mjs')) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'worsted-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/worsted-moves');
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
export const KIND = ['', 'build', 'link', 'sell', 'develop', 'loan', 'scout', 'pass', 'card', 'stop', 'freedev', 'market'];
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const SEEDS = (process.env.WORSTED_MOVES_SEED || '21').split(',');
const PREFER = [K.freedev, K.market, K.sell, K.stop, K.scout, K.develop, K.loan, K.link, K.build, K.pass, K.card];

export async function driver(h) {
  const st = () => fields(h);
  const k = (h.loaded.fbWidth || 1280) / 1280; /* canvas px (1280 wide) to the cart's pixels */
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + frames); };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).tpx;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  /* the pad: walk the cursor to target i with the direction actions, the way a person reads the screen: the way (of
   * eight: a diagonal is two directions held together) that points nearest the target first, the next nearest when that
   * one does not move the cursor */
  const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
  const pressWay = async (buttons, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons, until: at + 5 }], at + frames); };
  const walk = async (i) => {
    for (let n = 0; n < 80; n++) {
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

/* The places the bots read off the board (data/map.json: the same names the board shows). Until it has had a free
 * develop, a bot heads for Manchester, whose label says its barrel pays one: it lays the lines into Manchester and its
 * neighbours and builds there first, sells whenever it can, and sells to Manchester when the choice comes up. */
const MAP = JSON.parse(readFileSync(join(ROOT, 'games/worsted/data/map.json'), 'utf8'));
const PLACE = Object.fromEntries(MAP.places.map((p, i) => [p.name, i]));
const NEAR = new Set(['Manchester', 'Todmorden', 'Huddersfield', 'Halifax', 'Brighouse'].map((n) => PLACE[n]));
export function towardDevelop(s, want) {
  const near = (t) => NEAR.has(s.tplace[2 * t]) || NEAR.has(s.tplace[2 * t + 1]);
  if (want === K.market) { const dv = s.tbonus.findIndex((b, t) => b === 1 && s.tkind[t] === K.market); return dv; }
  if (want === K.link || want === K.build) {
    let best = -1;
    for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && near(t) && (best < 0 || s.tval[t] > s.tval[best])) best = t;
    return best;
  }
  return -1;
}
/* which target of a kind to take: the best rated */
export function pick(s, want) {
  let best = -1;
  for (let t = 0; t < s.tkind.length; t++) if (s.tkind[t] === want && (best < 0 || s.tval[t] > s.tval[best])) best = t;
  return best;
}
/* did the rules do what the kind says? */
export function effect(want, b, a, seat) {
  switch (want) {
  case K.build: return a.phase === PH.card && a.tiles[seat] >= b.tiles[seat];
  case K.link: return a.links[seat] === b.links[seat] + 1;
  case K.sell: return a.flipped[seat] > b.flipped[seat] || a.phase === PH.sellm || a.era !== b.era; /* (its beer may flip a brewery of yours too) */
  case K.market: return a.flipped[seat] > b.flipped[seat] || a.era !== b.era;
  case K.develop: return b.phase === PH.act ? a.phase === PH.card : a.phase !== PH.dev2 || a.turn !== seat;
  case K.loan: return a.money[seat] === b.money[seat] + 30 && a.phase === PH.card;
  case K.scout:
  case K.pass: return a.phase === PH.card;
  case K.card: return a.hand[seat] < b.hand[seat] || a.turn !== seat || a.phase !== PH.card;
  case K.stop: return a.phase !== b.phase || a.turn !== seat;
  case K.freedev: return a.phase !== PH.bonus;
  default: return false;
  }
}

async function drive(gpu, { control = false, seed = SEEDS[0] } = {}) {
  const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const { st, press, tapAt, walk } = await driver(h);
  const used = { pad: new Array(12).fill(0), pointer: new Array(12).fill(0) };
  const offered = new Array(12).fill(0);
  let shots = 0;
  if (!control) mkdirSync(OUT, { recursive: true });
  try {
    await h.command(`env WORSTED_SEATS=h,h,h WORSTED_SEED=${seed} WORSTED_FAST=1${control ? ' WORSTED_TEST_HIDE=scout' : ''}`);
    await h.step(90);
    let s = await st();
    if (s.help) { await press('south', 20); s = await st(); }
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    for (let iter = 0; iter < 1400; iter++) {
      s = await st();
      if (s.winner >= 0 || s.turn < 0) break;
      if (control && s.era > 0) break;
      const seat = s.turn, kinds = s.tkind;
      for (const kd of new Set(kinds)) if (kd) offered[kd]++;
      let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]));
      /* a loan or a pass only now and then: the table's suggestion otherwise */
      if (!want || ((want === K.loan || want === K.pass) && iter % 5)) want = kinds[s.cursor] || kinds.find((x) => x);
      let target = want === kinds[s.cursor] ? s.cursor : pick(s, want);
      if (!used.pad[K.freedev] || !used.pointer[K.freedev]) { const tw = towardDevelop(s, want); if (tw >= 0) target = tw; }
      const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const before = s;
      if (via === 'pad') {
        if (!check(await walk(target), `${gpu}: the pad walks the cursor to a ${KIND[want]} target (${target})`)) break;
        await press('south', 6);
      } else {
        if (s.cursor !== target) await tapAt(target, 4);
        await tapAt(target, 6);
      }
      const after = await st();
      const cnt = after[`${via}_kinds`][want];
      const fx = effect(want, before, after, seat);
      const fresh = !used[via][want];
      used[via][want] = cnt;
      if (!check(after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && fx,
        `${gpu}: ${KIND[want]} by ${via} for seat ${seat} (era ${before.era} round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (fresh && !control && shots < 24) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${KIND[want]}-${via}.png`)); }
      if (KIND.slice(1).every((_, i) => used.pad[i + 1] && used.pointer[i + 1])) break;
    }
    const missing = [];
    for (let kd = 1; kd <= 11; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.scout] && !used.pointer[K.scout] && offered[K.scout] === 0 && used.pad[K.build] + used.pointer[K.build] > 0,
      `CONTROL ${gpu}: with scout left off the table it is never played (pad ${used.pad[K.scout]}, pointer ${used.pointer[K.scout]}, offered ${offered[K.scout]}): caught`);
    else check(missing.length === 0, `${gpu} seed ${seed}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/worsted-moves.mjs')) {
  if (SEEDS.length > 1) { for (const seed of SEEDS) await drive(gpusArg(process.argv)[0], { seed }); process.exit(0); } /* (a seed search) */
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true });
  console.log(failed ? `${failed} failed` : 'worsted moves: all passed');
  process.exit(failed ? 1 : 0);
}
