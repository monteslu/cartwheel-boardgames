// Saltmark: every move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/saltmark-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/saltmark-moves]
//
// Two hot seats (both people, the free pad drives whoever is to move; seed 5, no pauses). At each choice the driver
// looks at what the table lights (sm.tkind) and picks a kind of move that still lacks a pad or a pointer play: end the
// turn, bring traders, place, push, pick up, set down, stop moving, claim, open an office, learn an ability, take a
// point, set a pushed trader down. Among targets of that kind it takes the one the table rates best (sm.tval). The pad
// walks the cursor there with the direction actions and confirms; the pointer taps the target (the cursor goes there),
// then taps it again. After each move the rules state must show it (a trader more on the board, the supply up, a
// phase begun or ended, an office or an ability more, a point more). Every kind must be played through each input.
// CONTROL that must fail: SALTMARK_TEST_HIDE=push (the rules allow pushing but the table never offers it): push is
// never played, by either input.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'saltmark-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/saltmark-moves');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
export const KIND = ['', 'end', 'income', 'place', 'push', 'lift', 'drop', 'stop', 'claim', 'office', 'learn', 'point', 'bump'];
const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = [K.learn, K.point, K.office, K.bump, K.claim, K.push, K.stop, K.drop, K.lift, K.end, K.income, K.place];
const PH = { act: 0, drop: 1, moveon: 2, reward: 3, bump: 4, over: 5 };

export async function driver(h) {
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('sm.')) o[k.slice(3)] = v; return o; };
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
  /* the pad: walk the cursor to target i with the direction actions, the way a person reads the screen: the way
   * (of eight: a diagonal is two directions held together) that points nearest the target first, the next nearest when
   * that one does not move the cursor or leads back to a target already passed */
  const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
  const pressWay = async (buttons, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons, until: at + 5 }], at + frames); };
  const walk = async (i) => {
    const seen = new Set();
    for (let n = 0; n < 60; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      seen.add(s.cursor);
      const px = s.tpx, c = s.cursor;
      const ang = Math.atan2(px[2 * i + 1] - px[2 * c + 1], px[2 * i] - px[2 * c]);
      const order = WAYS.map((w, k) => ({ w, d: Math.abs(((ang - (k * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
      let moved = false;
      for (const { w, d } of order) {
        if (d > Math.PI / 2 + 0.01) break;
        await pressWay(w);
        const now = (await st()).cursor;
        if (now !== c && (!seen.has(now) || now === i)) { moved = true; break; }
        if (now !== c) { moved = true; break; } /* (back over ground already crossed: still a move) */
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
  const ab = (s) => s.ab.slice(seat * 5, seat * 5 + 5).reduce((x, y) => x + y, 0);
  switch (want) {
  case K.end: return a.turn !== seat || a.round !== b.round;
  case K.income: return a.supply[seat] > b.supply[seat];
  case K.place: return a.board[seat] === b.board[seat] + 1 && a.supply[seat] === b.supply[seat] - 1;
  case K.push: return a.board[seat] === b.board[seat] + 1 && a.supply[seat] === b.supply[seat] - 2 && a.phase === PH.bump;
  case K.lift: return a.phase === PH.drop && a.board[seat] === b.board[seat] - 1;
  case K.drop: return a.board[seat] === b.board[seat] + 1 && a.phase !== PH.drop;
  case K.stop: return a.phase === PH.act || a.turn !== seat || a.round !== b.round;
  case K.claim: return a.phase === PH.reward;
  case K.office: return a.offices[seat] === b.offices[seat] + 1;
  case K.learn: return ab(a) === ab(b) + 1;
  case K.point: return a.points[seat] >= b.points[seat] + 1;
  case K.bump: return a.board[seat] === b.board[seat] + 1;
  default: return false;
  }
}

async function drive(gpu, { control = false, maxRound = 15 } = {}) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const { st, press, tapAt, walk } = await driver(h);
  const used = { pad: new Array(13).fill(0), pointer: new Array(13).fill(0) };
  const offered = new Array(13).fill(0);
  let shots = 0;
  try {
    await h.command(`env SALTMARK_SEATS=h,h SALTMARK_SEED=5 SALTMARK_FAST=1${control ? ' SALTMARK_TEST_HIDE=push' : ''}`);
    await h.step(90);
    let s = await st();
    if (s.help) { await press('south', 20); s = await st(); }
    check(s.help === 0 && s.round === 1, `${gpu}: the match is open, the card closed (round ${s.round})`);
    for (let iter = 0; iter < 900; iter++) {
      s = await st();
      if (s.winner >= 0 || s.round > maxRound || s.turn < 0) break;
      const seat = s.turn, kinds = s.tkind;
      for (const kd of new Set(kinds)) if (kd) offered[kd]++;
      let want = PREFER.find((kd) => kinds.includes(kd) && (!used.pad[kd] || !used.pointer[kd]) && !(kd === K.end && s.round < 3));
      /* placing builds toward claims: take the table's suggestion otherwise */
      if (!want || (want === K.end && kinds.includes(K.place))) want = kinds[s.cursor] || kinds.find((x) => x);
      if (want === K.point && kinds.includes(K.office) && !(used.pad[K.office] && used.pointer[K.office])) want = K.office;
      const target = want === kinds[s.cursor] && ![K.learn, K.office, K.point, K.claim].includes(want) ? s.cursor : pick(s, want);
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
        `${gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (fresh && !control && shots < 24) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${KIND[want]}-${via}.png`)); }
      if (KIND.slice(1).every((_, i) => used.pad[i + 1] && used.pointer[i + 1])) break;
    }
    const missing = [];
    for (let kd = 1; kd <= 12; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) check(!used.pad[K.push] && !used.pointer[K.push] && offered[K.push] === 0 && used.pad[K.place] + used.pointer[K.place] > 0,
      `CONTROL ${gpu}: with push left off the table it is never played (pad ${used.pad[K.push]}, pointer ${used.pointer[K.push]}, offered ${offered[K.push]}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/saltmark-moves.mjs')) {
  for (const gpu of gpusArg(process.argv)) await drive(gpu);
  await drive(gpusArg(process.argv)[0], { control: true, maxRound: 4 });
  console.log(failed ? `${failed} failed` : 'saltmark moves: all passed');
  process.exit(failed ? 1 : 0);
}
