// Ochre Row: every kind of move a person can make, played through the real input on romdev, on the pad AND the pointer.
//
//   node tests/ochrerow-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/ochrerow-moves]
//
// Two hot seats (both people; the free pad drives whoever is to move; seed 5). At each decision the driver reads what
// the table lights (or.active, or.kind: the kind of move choosing a target starts) and picks a kind that still lacks a
// pad or a pointer play: gather, refine, swap, take the free card, take a card further along (paying cubes), claim a
// commission, rest, put a cube back past ten, and take a put-back back. The pad walks the cursor there with the
// direction buttons and accepts; the pointer taps the target (the cursor goes there) and taps it again. A refine then
// raises a cube and finishes on Refine, a swap asks for Once more when it can and finishes on Swap, a paid take picks
// cubes in the chest until Take card. After each move the rules state must show it (pigments added, raised or
// swapped, a card more in hand, a commission more, the played pile back in hand, a cube fewer). Every kind must be
// played through each input.
// CONTROL that must fail: OCHREROW_TEST_HIDE=refine (the rules allow refining but the table never offers it): refine
// is never played, by either input.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

export const TG = { COMM: 0, ROW: 5, HAND: 11, GOOD: 35, REST: 39, OK: 40, ALT: 41, ALT2: 42 };
export const MV = { gather: 1, refine: 2, swap: 3, take: 4, claim: 5, rest: 6, drop: 7 };
/* the kinds this test counts: take split into the free card and a paid one; undo a put-back taken back */
export const KINDS = ['gather', 'refine', 'swap', 'free', 'paid', 'claim', 'rest', 'drop', 'undo'];
const tap = (frame, buttons, len = 3) => ({ frame, buttons, until: frame + len });

export async function driver(h) {
  const st = async () => {
    const s = await h.state();
    const o = {};
    for (const [k, v] of Object.entries(s)) if (k.startsWith('or.')) o[k.slice(3)] = v;
    o.list = o.active.slice(0, o.active_n);
    return o;
  };
  const k = (h.loaded.fbWidth || 1280) / 1280; /* canvas units (1280 wide) to the cart's pixels */
  const pressWay = async (buttons, frames = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, buttons)], at + frames); };
  const press = (button, frames = 8) => pressWay([button], frames);
  const xy = (s, target) => { const i = s.list.indexOf(target); return i < 0 ? null : [s.active_xy[2 * i], s.active_xy[2 * i + 1]]; };
  const tapAt = async (s, target, frames = 8) => {
    const p = xy(s, target);
    if (!p) return false;
    const x = Math.round(p[0] * k), y = Math.round(p[1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
    return true;
  };
  /* the pad: walk the cursor to a target with the direction buttons as a person reading the screen would: the way (of
   * eight) pointing nearest the target first, the next nearest when that one does not move the cursor */
  const WAYS = [['right'], ['right', 'down'], ['down'], ['left', 'down'], ['left'], ['left', 'up'], ['up'], ['right', 'up']];
  const walk = async (target) => {
    const seen = new Set();
    for (let n = 0; n < 60; n++) {
      const s = await st();
      if (s.cursor === target) return true;
      const to = xy(s, target), from = xy(s, s.cursor);
      if (!to || !from) return false;
      seen.add(s.cursor);
      const ang = Math.atan2(to[1] - from[1], to[0] - from[0]);
      const order = WAYS.map((w, i) => ({ w, d: Math.abs(((ang - (i * Math.PI) / 4 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
      let moved = false;
      for (const { w, d } of order) {
        if (d > Math.PI / 2 + 0.01) break;
        await pressWay(w);
        const now = (await st()).cursor;
        if (now !== s.cursor) { moved = true; break; }
      }
      if (!moved) return false;
    }
    return (await st()).cursor === target;
  };
  /* choose a target: the pad walks there and accepts; the pointer taps it (and again, when the first tap only moved the cursor) */
  const choose = async (via, target) => {
    let s = await st();
    if (via === 'pad') {
      if (!(await walk(target))) return false;
      await press('south', 6);
      return true;
    }
    if (s.cursor !== target) {
      if (!(await tapAt(s, target, 4))) return false;
      s = await st();
    }
    return tapAt(s, target, 6);
  };
  return { st, press, choose, walk };
}

const sum = (a, seat) => a.goods.slice(seat * 4, seat * 4 + 4).reduce((x, y) => x + y, 0);
const grade = (a, seat) => a.goods.slice(seat * 4, seat * 4 + 4).reduce((x, y, i) => x + y * (i + 1), 0);
export function effect(kind, b, a, seat) {
  switch (kind) {
  case 'gather': return sum(a, seat) > sum(b, seat);
  case 'refine': return grade(a, seat) > grade(b, seat) && sum(a, seat) === sum(b, seat);
  case 'swap': return a.goods.slice(seat * 4, seat * 4 + 4).join() !== b.goods.slice(seat * 4, seat * 4 + 4).join();
  case 'free': case 'paid': return a.hands[seat] === b.hands[seat] + 1;
  case 'claim': return a.ncomm[seat] === b.ncomm[seat] + 1;
  case 'rest': return a.played[seat] === 0 && a.hands[seat] === b.hands[seat] + b.played[seat];
  case 'drop': return sum(a, seat) === sum(b, seat) - 1;
  case 'undo': return sum(a, seat) === sum(b, seat) + 1 && a.undos === b.undos + 1;
  default: return false;
  }
}

/* the kinds the table offers now: kind name -> target ids */
export function offered(s) {
  const out = {};
  const add = (n, t) => { (out[n] ||= []).push(t); };
  s.list.forEach((t, i) => {
    const kd = s.kind[i];
    if (kd === MV.gather) add('gather', t);
    else if (kd === MV.refine) add('refine', t);
    else if (kd === MV.swap) add('swap', t);
    else if (kd === MV.take) add(t === TG.ROW ? 'free' : 'paid', t);
    else if (kd === MV.claim) add('claim', t);
    else if (kd === MV.rest) add('rest', t);
    else if (kd === MV.drop) add('drop', t);
  });
  return out;
}

/* finish a choice that needs more steps (refine, swap, a paid take) the way a person would, through the same input */
export async function finish(d, via, check, dec0) {
  for (let n = 0; n < 20; n++) {
    const s = await d.st();
    if (s.ui_mode === 0 || s.decisions > dec0) return true; /* done (the next seat's choices are not ours) */
    let t = null;
    if (s.ui_mode === 1) { /* refine: raise the first cube offered, then Refine */
      const comp = s.list.find((x) => x >= TG.GOOD && x < TG.GOOD + 3);
      t = s.list.includes(TG.OK) && (n > 0 || comp === undefined) ? TG.OK : comp;
    } else if (s.ui_mode === 2) { /* swap: Once more when it can, then Once fewer, then Swap */
      t = n === 0 && s.list.includes(TG.ALT) ? TG.ALT : n === 1 && s.list.includes(TG.ALT2) ? TG.ALT2 : TG.OK;
    } else if (s.ui_mode === 3) { /* a paid take: the cheapest cube offered, until Take card */
      t = s.list.includes(TG.OK) ? TG.OK : s.list.find((x) => x >= TG.GOOD && x < TG.REST);
    }
    if (t === null || t === undefined) return check(false, `no next step in mode ${s.ui_mode} (${s.list})`);
    if (!(await d.choose(via, t))) return check(false, `${via} could not reach target ${t} in mode ${s.ui_mode}`);
  }
  return check(false, 'a choice that never finished');
}

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = ['undo', 'drop', 'claim', 'rest', 'refine', 'swap', 'paid', 'free', 'gather'];

async function drive(gpu, OUT, { control = false, maxDecisions = 220 } = {}) {
  const h = await openCart('ochrerow', { gpu, seed: 1, tag: `${gpu}-moves${control ? '-control' : ''}` });
  const d = await driver(h);
  const used = { pad: {}, pointer: {} };
  const offeredN = {};
  let shots = 0;
  try {
    await h.command(`env OCHREROW_SEATS=h,h OCHREROW_SEED=5${control ? ' OCHREROW_TEST_HIDE=refine' : ''}`);
    await h.step(90);
    let s = await d.st();
    if (s.flow === 0) { await d.press('south', 20); s = await d.st(); }
    check(s.flow === 1 && s.in_match === 1, `${gpu}: the match is open, the card closed (flow ${s.flow}, in match ${s.in_match}, players ${s.players})`);
    if (!control) {
      /* the tooltip follows the pointer at rest: on an empty corner nothing (the control: the pad cursor's box would show if
       * the pointer were ignored), on a thing of the table its words, at once */
      const k = (h.loaded.fbWidth || 1280) / 1280;
      const rest = async (x, y) => { await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: false }, h.session); await h.step(6); };
      await rest(1279, 1);
      let t = await d.st();
      const tf = async () => { const x = await h.state(); return [x['bk.tip_focus'], x['bk.tip_pointer'], x['bk.tip_shown']]; };
      let [f0] = await tf();
      check(f0 === -1, `CONTROL ${gpu}: the pointer resting on an empty corner shows no tooltip (focus ${f0}): caught`);
      const i = t.list.findIndex((x) => x !== t.cursor);
      const [, , shown0] = await tf();
      await rest(t.active_xy[2 * i], t.active_xy[2 * i + 1]);
      const [f1, p1, shown1] = await tf();
      check(f1 >= 0 && p1 === 1 && shown1 > shown0, `${gpu}: the pointer resting on target ${t.list[i]} shows its tooltip (focus ${f1}, by the pointer ${p1}, shown frames ${shown0} to ${shown1})`);
      await rest(1279, 1);
    }
    let undoPending = false;
    for (let iter = 0; iter < maxDecisions; iter++) {
      s = await d.st();
      if (s.over || s.flow !== 1) break;
      const seat = s.seat, off = offered(s);
      for (const n of Object.keys(off)) offeredN[n] = (offeredN[n] || 0) + 1;
      const lacks = (n) => !used.pad[n] || !used.pointer[n];
      let want;
      if (s.phase === 1) want = undoPending && lacks('undo') ? 'undo' : 'drop';
      else {
        want = PREFER.find((n) => n !== 'drop' && n !== 'undo' && off[n] && lacks(n));
        /* to see a put-back, fill the chest past ten with a gather */
        const chest = sum(s, seat);
        if ((lacks('drop') || lacks('undo')) && chest >= 8 && off.gather && !(want === 'claim')) want = 'gather';
        if (!want) want = off.claim ? 'claim' : off.refine ? 'refine' : off.swap ? 'swap' : off.rest && s.hands[seat] < 2 ? 'rest' : off.gather ? 'gather' : off.free ? 'free' : Object.keys(off)[0];
      }
      const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const before = s;
      if (want === 'undo') {
        if (via === 'pad') await d.press('east', 8);
        else {
          await call('input', { op: 'pointer', x: 20, y: 20, right: true }, h.session);
          await h.step(2);
          await call('input', { op: 'pointer', x: 20, y: 20, right: false }, h.session);
          await h.step(6);
        }
        const after = await d.st();
        undoPending = false;
        if (!check(effect('undo', before, after, seat), `${gpu}: undo by ${via} for seat ${seat}: a put-back taken back (cubes ${sum(before, seat)} to ${sum(after, seat)})`)) break;
        used[via].undo = (used[via].undo || 0) + 1;
        continue;
      }
      const targets = off[want];
      if (!targets) { check(false, `${gpu}: nothing of kind ${want} offered`); break; }
      const target = want === 'paid' ? targets[targets.length > 1 ? 1 : 0] : targets[0];
      if (!check(await d.choose(via, target), `${gpu}: ${via} chooses a ${want} target (${target})`)) break;
      if (!(await finish(d, via, (ok, m) => check(ok, `${gpu}: ${want}: ${m}`), before.decisions))) break;
      const after = await d.st();
      const fx = effect(want, before, after, seat);
      const ok = after.decisions === before.decisions + 1 && after.last_via === (via === 'pad' ? 0 : 1) && fx;
      if (!check(ok, `${gpu}: ${want} by ${via} for seat ${seat}: decisions ${before.decisions} to ${after.decisions}, rules ${fx ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      const fresh = !used[via][want];
      used[via][want] = (used[via][want] || 0) + 1;
      if (want === 'drop' && after.phase === 1 && after.seat === seat) undoPending = true;
      if (fresh && !control && shots < 24) { shots++; await h.shot(join(OUT, `${gpu}-${String(shots).padStart(2, '0')}-${want}-${via}.png`)); }
      if (KINDS.every((n) => used.pad[n] && used.pointer[n])) break;
    }
    const missing = [];
    for (const n of KINDS) for (const via of ['pad', 'pointer']) if (!used[via][n]) missing.push(`${n} by ${via}`);
    if (control) check(!used.pad.refine && !used.pointer.refine && !offeredN.refine && (used.pad.gather || 0) + (used.pointer.gather || 0) > 0,
      `CONTROL ${gpu}: with refine left off the table it is never played (pad ${used.pad.refine || 0}, pointer ${used.pointer.refine || 0}, offered ${offeredN.refine || 0}): caught`);
    else check(missing.length === 0, `${gpu}: every move kind played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KINDS.map((n) => `${n} ${used.pad[n] || 0}`).join(', ')}; pointer ${KINDS.map((n) => `${n} ${used.pointer[n] || 0}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/ochrerow-moves.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ochrerow-moves', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2);
  const oi = argv.indexOf('--out');
  const OUT = resolve(ROOT, oi >= 0 ? argv[oi + 1] : 'out/ochrerow-moves');
  mkdirSync(OUT, { recursive: true });
  for (const gpu of gpusArg(process.argv)) await drive(gpu, OUT);
  await drive(gpusArg(process.argv)[0], OUT, { control: true, maxDecisions: 40 });
  console.log(failed ? `${failed} failed` : 'ochrerow moves: all passed');
  process.exit(failed ? 1 : 0);
}
