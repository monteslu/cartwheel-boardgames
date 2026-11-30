// Cinder Run through romdev, on GL and WebGPU: every kind of move a person makes, through the pad AND the pointer, and a
// newcomer's whole race on the pad alone from what the screen offers.
//
//   node tests/cinderrun-play.mjs [--gpu gl|webgpu|gl,webgpu] [--part moves|newcomer|all] [--out out/cinderrun-play]
//
// moves: three hot seats (people passing one pad; seed CR_MOVES_SEED, short beats). At each choice the driver reads what
//   the table lights up (cr.target_kind: the kind of move each target makes now, 0 when it is not a choice) and plays a
//   kind that still lacks a pad or a pointer play: choose a die, choose a car, drive straight on, veer, fire, hold fire,
//   roll a boulder from the ridge, pass. The pad walks the cursor there with the direction actions and confirms; the
//   pointer taps the target (the cursor goes there) and taps it again. Sage (the third crew) dawdles (the smallest die,
//   the slowest way) so the road leaves its cars behind and it takes its turns from the ridge. After each move the
//   rules must show it: a die chosen (a car is next), a car chosen (a way is next), the drive by that car that way, a shot
//   fired (the damage die rolled), the turn passed on, a boulder more on the road. Every kind through each input, then
//   the match replayed from its own recording must reach the same state and input hash (cr.replay_match). The pad's back
//   takes a choice back once (an undo).
//   CONTROL that must fail: CINDERRUN_TEST_HIDE=hold (the rules allow holding fire, the table never offers it): hold is
//   never played, by either input.
// newcomer: one person on a pad against two Hard CPUs, from the how-to card to the end of the race, pressing
//   only directions and confirm, always on a lit target: the rarest kind of move on the table first, else whatever the
//   cursor starts on (the table's suggestion); once it has tried every driving kind it takes it easy (the smallest die, the
//   way whose mark is furthest back), so the road leaves its cars behind and it rolls boulders from the ridge. The race must end with a legal winner and the newcomer must have played
//   every kind of move at least once.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/cinderrun-play'));
const PART = opt('--part', 'all');
const MOVES_SEED = process.env.CR_MOVES_SEED || '13', NEWCOMER_SEED = process.env.CR_NEWCOMER_SEED || '5';
const NEWCOMER_SEATS = process.env.CR_NEWCOMER_SEATS || 'p,c2,c2';
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
const KIND = ['', 'die', 'car', 'straight', 'veer', 'fire', 'hold', 'rock', 'pass'];
const K = Object.fromEntries(KIND.map((n, i) => [n, i]));
const PREFER = [K.pass, K.rock, K.hold, K.fire, K.veer, K.straight, K.car, K.die]; /* the rarest first */
const P = { DIE: 2, CAR: 3, PATH: 4, ATTACK: 5, ROCK: 7, OVER: 9 };

async function session(gpu, tag, sw) {
  const h = await openCart('cinderrun', { gpu, seed: 1, tag });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('cr.')) o[k.slice(3)] = v; return o; };
  const k = (h.loaded.fbWidth || 1280) / 1280; /* canvas px (1280 wide) to the cart's pixels */
  const settle = async (limit = 6000, person = () => true) => {
    let s = await st();
    for (let n = 0; n < limit && !s.over && (s.busy || s.turn < 0 || !person(s)); n += 20) { await h.step(20); s = await st(); }
    return s;
  };
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + frames); };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).target_px;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  const walk = async (i) => {
    for (let n = 0; n < 24; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      const px = s.target_px, c = s.cursor;
      if (c < 0) { await press('right'); continue; }
      const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
      const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
      await press(order[0]);
      if ((await st()).cursor === c) await press(order[1]);
    }
    return (await st()).cursor === i;
  };
  await h.command(`env ${sw}`);
  await h.step(90);
  return { h, st, settle, press, tapAt, walk };
}

/* the rules' effect of a move of this kind, from the state before and after */
function effect(want, b, a, target) {
  switch (want) {
    case K.die: return a.phase === P.CAR && a.turn === b.turn;
    case K.car: return a.phase === P.PATH && a.turn === b.turn;
    case K.straight: case K.veer: return a.drive[0] === b.pick && a.drive[1] === target - 15 - 1 && (want === K.straight) === (a.drive[1] === 0);
    case K.fire: return a.shots > b.shots;
    case K.hold: case K.pass: return a.turn !== b.turn || a.over || a.round !== b.round;
    case K.rock: return a.boulders > b.boulders;
    default: return false;
  }
}

async function moves(gpu, { control = false } = {}) {
  const sw = `CINDERRUN_SEATS=h,h,h CINDERRUN_SEED=${MOVES_SEED} CINDERRUN_FAST=1 CINDERRUN_IDLE=0${control ? ' CINDERRUN_TEST_HIDE=hold' : ''}`;
  const S = await session(gpu, `${gpu}-moves${control ? '-control' : ''}`, sw);
  const { h, st, settle, press, tapAt, walk } = S;
  const used = { pad: new Array(9).fill(0), pointer: new Array(9).fill(0) };
  const offered = new Array(9).fill(0);
  let undone = false, shots = 0;
  try {
    let s = await st();
    if (s.help) { await press('south', 12); s = await st(); }
    check(s.help === 0, `${gpu}: the how-to card closes on confirm`);
    if (!control) await tipHover(h, check, `${gpu}: the middle crew's panel`, 0.5, 0.061);
    for (let iter = 0; iter < 700; iter++) {
      s = await settle();
      if (s.over) break;
      const seat = s.turn;
      const kinds = s.target_kind;
      const lit = [];
      kinds.forEach((kd, i) => { if (kd) lit.push(i); });
      if (!check(lit.length > 0, `${gpu}: the table lights a choice for seat ${seat} (phase ${s.phase})`)) break;
      for (const kd of new Set(lit.map((i) => kinds[i]))) offered[kd]++;
      /* one undo through the pad's back: choose a die, take it back */
      if (!undone && s.phase === P.DIE && iter > 2) {
        const before = s;
        await press('south', 8);
        const mid = await settle();
        await press('east', 8);
        const after = await settle();
        undone = check(mid.phase === P.CAR && after.phase === P.DIE && after.undos === before.undos + 1 && after.decisions === before.decisions + 1,
          `${gpu}: back takes the chosen die back (undos ${before.undos} to ${after.undos})`);
        continue;
      }
      let want = PREFER.find((kd) => lit.some((i) => kinds[i] === kd) && (!used.pad[kd] || !used.pointer[kd]));
      const dawdle = seat === 2;
      let target;
      if (want) target = lit.find((i) => kinds[i] === want);
      if (dawdle && s.phase === P.DIE) target = lit.reduce((m, i) => (i > m ? i : m), lit[0]); /* the dice sit biggest first: the last is the smallest */
      if (dawdle && s.phase === P.PATH && (want === undefined || (used.pad[K.veer] && used.pointer[K.veer]))) target = lit.find((i) => kinds[i] === K.veer) ?? target;
      if (s.phase === P.ATTACK && !dawdle && lit.some((i) => kinds[i] === K.fire) && (used.pad[K.hold] && used.pointer[K.hold])) target = lit.find((i) => kinds[i] === K.fire);
      if (target === undefined) target = s.cursor >= 0 && kinds[s.cursor] ? s.cursor : lit[0];
      want = kinds[target];
      const via = !used.pad[want] ? 'pad' : !used.pointer[want] ? 'pointer' : iter % 2 ? 'pad' : 'pointer';
      const before = s;
      if (via === 'pad') {
        if (!check(await walk(target), `${gpu}: the pad walks the cursor to a ${KIND[want]} target`)) break;
        await press('south', 6);
      } else {
        if (s.cursor !== target) await tapAt(target, 4);
        await tapAt(target, 6);
      }
      const after = await settle(6000, () => true);
      const cnt = after[`${via}_kinds`][want];
      const ok = after.decisions === before.decisions + 1 && after.last_kind === want && cnt >= 1 && effect(want, before, after, target);
      if (!check(ok, `${gpu}: ${KIND[want]} by ${via} for seat ${seat} (round ${before.round}): decisions ${before.decisions} to ${after.decisions}, last ${KIND[after.last_kind]}, rules ${effect(want, before, after, target) ? 'changed as expected' : 'NOT changed as expected'}`)) break;
      if (!used[via][want] && shots < 24) { shots++; if (!control) await h.shot(join(OUT, `${gpu}-moves-${String(shots).padStart(2, '0')}-${KIND[want]}-${via}.png`)); }
      used[via][want] = cnt;
      if (KIND.slice(1).every((_, i) => used.pad[i + 1] && used.pointer[i + 1])) break;
      if (control && after.round >= 5) break;
    }
    const missing = [];
    for (let kd = 1; kd <= 8; kd++) for (const via of ['pad', 'pointer']) if (!used[via][kd]) missing.push(`${KIND[kd]} by ${via}`);
    if (control) {
      check(!used.pad[K.hold] && !used.pointer[K.hold] && offered[K.hold] === 0 && used.pad[K.fire] + used.pointer[K.fire] + used.pad[K.die] > 0,
        `CONTROL ${gpu}: with holding fire left off the table it is never played (pad ${used.pad[K.hold]}, pointer ${used.pointer[K.hold]}, offered ${offered[K.hold]}): caught`);
    } else {
      check(missing.length === 0, `${gpu}: every kind of move played through the pad and the pointer${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
      check(undone, `${gpu}: a choice was taken back with back`);
      /* the match so far, replayed from its own recording */
      await settle();
      const r = await h.command('replay');
      let s2 = await st();
      for (let n = 0; n < 200 && !s2.replay_done; n++) { await h.step(300); s2 = await st(); }
      check(s2.replay_done === 1 && s2.replay_match === 1 && s2.replay_hash_match === 1,
        `${gpu}: the match replayed from its recording (${r && r.bytes} bytes) reaches the same state and input hash (state ${s2.replay_match}, input ${s2.replay_hash_match})`);
    }
    console.log(`${gpu}${control ? ' control' : ''}: pad ${KIND.slice(1).map((n, i) => `${n} ${used.pad[i + 1]}`).join(', ')}; pointer ${KIND.slice(1).map((n, i) => `${n} ${used.pointer[i + 1]}`).join(', ')}`);
  } finally {
    await h.close();
  }
}

async function newcomer(gpu) {
  const S = await session(gpu, `${gpu}-newcomer`, `CINDERRUN_SEATS=${NEWCOMER_SEATS} CINDERRUN_SEED=${NEWCOMER_SEED} CINDERRUN_FAST=1 CINDERRUN_IDLE=0`);
  const { h, st, settle, press, walk } = S;
  const used = new Array(9).fill(0);
  let s;
  try {
    s = await st();
    check(s.help === 1, `${gpu}: the newcomer sees the how-to card first`);
    await press('south', 12);
    for (let iter = 0; iter < 900; iter++) {
      s = await settle(20000, (x) => x.turn === 0);
      if (s.over) break;
      const kinds = s.target_kind;
      const lit = [];
      kinds.forEach((kd, i) => { if (kd) lit.push(i); });
      if (!check(lit.length > 0, `${gpu}: the table lights a choice for the newcomer (phase ${s.phase})`)) break;
      const want = PREFER.find((kd) => !used[kd] && lit.some((i) => kinds[i] === kd));
      let target = want ? lit.find((i) => kinds[i] === want) : s.cursor >= 0 && kinds[s.cursor] ? s.cursor : lit[0];
      /* once every driving kind is tried, the newcomer takes it easy: the smallest die (the last on the dash), the way whose
       * mark sits furthest back on screen, no shooting; the road leaves its cars behind and it watches from the ridge */
      if (!want && [K.die, K.car, K.straight, K.veer, K.fire, K.hold].every((kd) => used[kd])) {
        if (s.phase === P.DIE) target = lit[lit.length - 1];
        else if (s.phase === P.PATH) target = lit.reduce((m, i) => (s.target_px[2 * i] < s.target_px[2 * m] ? i : m), lit[0]);
        else if (s.phase === P.ATTACK) target = lit.find((i) => kinds[i] === K.hold) ?? target;
      }
      if (!check(await walk(target), `${gpu}: the newcomer's pad reaches a ${KIND[kinds[target]]} target`)) break;
      await press('south', 6);
      const a = await st();
      if (!check(a.decisions > s.decisions && a.last_kind === kinds[target], `${gpu}: the newcomer's ${KIND[kinds[target]]} is played (round ${s.round})`)) break;
      used[kinds[target]]++;
      if (iter === 30) await h.shot(join(OUT, `${gpu}-newcomer-midrace.png`));
    }
    s = await settle(20000);
    await h.shot(join(OUT, `${gpu}-newcomer-end.png`));
    check(s.over === 1 && (s.winner === 9 || (s.winner >= 0 && s.winner < s.teams)), `${gpu}: the newcomer's race ends with a legal winner (winner ${s.winner}, points ${s.points.slice(0, 3)})`);
    const missing = KIND.slice(1).filter((_, i) => !used[i + 1]);
    check(missing.length === 0, `${gpu}: the newcomer played every kind of move (${KIND.slice(1).map((n, i) => `${n} ${used[i + 1]}`).join(', ')})${missing.length ? `; missing ${missing.join(', ')}` : ''}`);
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) {
  if (PART === 'all' || PART === 'moves') await moves(gpu);
  if (PART === 'all' || PART === 'newcomer') await newcomer(gpu);
}
if (PART === 'all' || PART === 'moves') await moves(gpusArg(process.argv)[0], { control: true });
console.log(failed ? `${failed} failed` : 'cinderrun play: all passed');
process.exit(failed ? 1 : 0);
