// Sevenfold Vale: every kind of move played through the real UI through romdev, each once on the pad and once with
// the pointer, and each checked against the rules (the match's state hash moved, and the game's count of people's
// moves of that kind, by that input, went up by one).
//
//   node tests/sevenfoldvale-moves.mjs [--gpu gl|webgpu] [--out out/sevenfoldvale] [--seeds 11,12,13,14]
//
// Seats: a person on pad 1 and two Easy computers, short waits, the newcomer switch on (the cursor starts on a kind of
// move the person has not made yet). The test plays seat 1: when the cursor's choice is a kind that still lacks an input
// it enters it with that input; otherwise it looks for any lit choice of a kind that still lacks one (the pad: the
// d-pad toward the choice's point on screen, then confirm; the pointer: a tap to point at it, a tap again to choose),
// and otherwise confirms what the cursor offers. Up to eight matches (the keep is built once a match) until every kind
// has both.
// CONTROLS that must fail: a tap away from every choice, and confirm on the pad while the how-to-play card is up, each
// run through the same "a move was played" check, which must find none.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sevenfoldvale-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (name, dflt) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1] : dflt; };
const OUT = resolve(ROOT, arg('--out', 'out/sevenfoldvale'));
mkdirSync(OUT, { recursive: true });
const GPU = arg('--gpu', 'webgpu');
const SEEDS = arg('--seeds', '11,12,13,14,15,16,17,18').split(',').map(Number);
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h SV_MV_*: kind 1..18
const KIND = [null, 'folk', 'place', 'boon', 'settle', 'upgrade', 'path', 'shipping', 'digging', 'power action', 'special step', 'pass',
  'build', 'leave bare', 'shrine', 'keep', 'town', 'take power', 'decline power'];
const KINDS = KIND.map((_, k) => k).filter((k) => k > 0);
const done = { pad: new Set(), pointer: new Set() };
const need = (k) => !done.pad.has(k) ? 'pad' : !done.pointer.has(k) ? 'pointer' : null;
const allDone = () => KINDS.every((k) => !need(k));

async function match(seed) {
  const h = await openCart('sevenfoldvale', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const st = async () => { const s = await h.state(); const o = {}; for (const [n, v] of Object.entries(s)) if (n.startsWith('sv.')) o[n.slice(3)] = v; return o; };
  const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
  const press = async (button, after = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + 2 + after); };
  const point = async (x, y, after = 10) => {
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: false }, h.session);
    await h.step(after);
  };
  const mine = (s) => s.turn === 0 && !s.over && !s.help && s.ntargets > 0;
  const settle = async (s, limit = 6000) => { for (let n = 0; !mine(s) && !s.over && n < limit; n += 30) { await h.step(30); s = await st(); } return s; };
  const lit = (s) => s.target_code.map((c, i) => ({ i, kind: c >= 0 ? Math.floor(c / 1000) : -1, a: c % 1000 })).filter((t) => t.kind > 0);
  const padTo = async (i) => {
    let s = await st();
    for (let n = 0; s.target !== i && n < 40; n++) {
      const cx = s.tpx[2 * s.target], cy = s.tpx[2 * s.target + 1], tx = s.tpx[2 * i], ty = s.tpx[2 * i + 1];
      const dx = tx - cx, dy = ty - cy;
      let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
      if (n >= 24) dir = ['right', 'down', 'left', 'up'][n % 4]; /* a hop that went nowhere: walk the table */
      await press(dir, 5);
      s = await st();
    }
    return s.target === i;
  };
  let last = null;
  const choose = async (t, how) => {
    const before = await st();
    if (how === 'pad') {
      if (!(await padTo(t.i))) { check(false, `${GPU}: the pad reached choice ${t.i} (${KIND[t.kind]})`); return false; }
      await press('south', 12);
    } else {
      const x = before.tpx[2 * t.i], y = before.tpx[2 * t.i + 1];
      if (before.target !== t.i) await point(x, y); /* the first tap points at it, the second chooses */
      await point(x, y, 12);
    }
    const after = await st();
    const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
    last = { before, after, counts };
    return after.hash !== before.hash && after[counts][t.kind] === before[counts][t.kind] + 1;
  };
  try {
    await h.command(`env SEVENFOLDVALE_SEATS=p,c0,c0 SEVENFOLDVALE_SEED=${seed} SEVENFOLDVALE_FAST=1 SEVENFOLDVALE_NEWCOMER=1`);
    let s = await st();
    for (let n = 0; !s.help && n < 600 && s.turn !== 0; n += 20) { await h.step(20); s = await st(); }
    if (s.help) { await press('south', 12); s = await st(); }
    s = await settle(s);
    if (seed === SEEDS[0]) {
      /* CONTROL: a tap far from every choice (the empty table at the bottom left corner) */
      const b = s;
      await point(8, 712);
      await point(8, 712, 12);
      s = await st();
      const played = s.hash !== b.hash || s.pointer_kinds.some((v, i) => v !== b.pointer_kinds[i]);
      check(!played && s.pointer_picks === b.pointer_picks, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm under the how-to-play card */
      await press('north', 12);
      s = await st();
      const up = s.help === 1, b2 = s;
      await press('south', 8);
      s = await st();
      check(up && s.hash === b2.hash && s.pad_kinds.every((v, i) => v === b2.pad_kinds[i]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${up}): caught`);
      if (s.help) { await press('south', 12); s = await st(); }
      s = await settle(s);
    }
    for (let guard = 0; !s.over && guard < 900 && !allDone(); guard++) {
      if (!mine(s)) { s = await settle(s); continue; }
      const t = lit(s);
      const cur = t.find((x) => x.i === s.target);
      let pick = cur && need(cur.kind) ? cur : t.find((x) => need(x.kind) && x.kind !== 11) ?? (cur && cur.kind !== 11 ? cur : null) ?? cur ?? t[0];
      const how = need(pick.kind) ?? 'pad';
      const ok = await choose(pick, how);
      if (need(pick.kind) === how) {
        check(ok, `${GPU} seed ${seed}: ${KIND[pick.kind]} with the ${how} changed the rules state and counted once`);
        if (ok) done[how].add(pick.kind);
        if (ok && !need(pick.kind)) await h.shot(join(OUT, `${GPU}-move-${String(pick.kind).padStart(2, '0')}-${KIND[pick.kind].replace(/ /g, '-')}.png`));
      } else if (!ok) {
        check(false, `${GPU} seed ${seed}: ${KIND[pick.kind]} (choice ${pick.i}) with the ${how} did not land (cursor ${last?.before.target} -> ${last?.after.target}, phase ${last?.before.phase} -> ${last?.after.phase})`);
      }
      s = await settle(await st());
    }
  } finally {
    await h.close();
  }
}

for (const seed of SEEDS) { if (allDone()) break; await match(seed); }
for (const kd of KINDS) check(done.pad.has(kd) && done.pointer.has(kd), `${GPU}: ${KIND[kd]} played on the pad (${done.pad.has(kd)}) and with the pointer (${done.pointer.has(kd)})`);
console.log(failed ? `${failed} failed` : 'sevenfoldvale moves: all passed');
process.exit(failed ? 1 : 0);
