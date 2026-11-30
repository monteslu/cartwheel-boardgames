// Ashlar: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of people's moves of
// that kind, by that input, went up by one). Kinds (game.h AS_KIND_*): pick a card, build with its own goods or coins,
// build free by a chain, build buying goods from a neighbour, raise a wonder stage, sell; and at two players the marker
// holder's pick of the neutral city's card and what the neutral city does with it.
//
//   node tests/ashlar-moves.mjs [--gpu gl|webgpu] [--out out/ashlar] [--seeds 11,12,13]
//
// Seats: a person on pad 1 and two Easy computers, short waits (then a person and one Easy computer for the neutral
// city's two kinds). On its pick the test chooses a card that offers a kind still lacking an input (as.slot_kinds), then
// that kind's plaque (the targets' indices come from the game: as.t_build is the first plaque); the pad walks the d-pad toward the choice's point on
// screen and confirms; the pointer taps to point and taps again to choose. Up to six matches until every kind has both.
// CONTROLS that must fail: a tap away from every choice, confirm while the how-to-play card is up, and a match with
// ASHLAR_TEST_HIDE=sell (the table never lights the sell plaque for a person; with no other play the person is stuck,
// and the control stops there), each run through the same check.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ashlar-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (name, dflt) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1] : dflt; };
const OUT = resolve(ROOT, arg('--out', 'out/ashlar'));
mkdirSync(OUT, { recursive: true });
const GPU = arg('--gpu', 'webgpu');
const SEEDS = arg('--seeds', '11,12,13,14,15,16').split(',').map(Number);
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

const KIND = [null, 'pick', 'build', 'stage', 'sell', 'chain build', 'trade build', 'neutral city pick', 'neutral city play'];
const KINDS = [1, 2, 3, 4, 5, 6, 7, 8];
const TWO = [7, 8]; /* the neutral city's kinds: only at two players */
const done = { pad: new Set(), pointer: new Set() };
const need = (k) => !done.pad.has(k) ? 'pad' : !done.pointer.has(k) ? 'pointer' : null;
const allDone = (ks = KINDS) => ks.every((k) => !need(k));
const PICK = 3, ACT = 4;

async function match(seed, hide = '', seats = 'p,c0,c0') {
  const h = await openCart('ashlar', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}${hide}-${seats.length}` });
  const want = seats === 'p,c0' ? TWO : KINDS.filter((k) => !TWO.includes(k));
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const st = async () => { const s = await h.state(); const o = {}; for (const [n, v] of Object.entries(s)) if (n.startsWith('as.')) o[n.slice(3)] = v; return o; };
  const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
  const press = async (button, after = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + 2 + after); };
  const point = async (x, y, after = 10) => {
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: false }, h.session);
    await h.step(after);
  };
  const mine = (s) => s.turn === 0 && s.winner < 0 && !s.help && s.ntargets > 0;
  const settle = async (s, limit = 9000) => { for (let n = 0; !mine(s) && s.winner < 0 && n < limit; n += 30) { await h.step(30); s = await st(); } return s; };
  const padTo = async (i) => {
    let s = await st();
    for (let n = 0; s.target !== i && n < 30; n++) {
      const dx = s.tpx[2 * i] - s.tpx[2 * s.target], dy = s.tpx[2 * i + 1] - s.tpx[2 * s.target + 1];
      let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
      if (n >= 20) dir = ['right', 'down', 'left', 'up'][n % 4];
      await press(dir, 5);
      s = await st();
    }
    return s.target === i;
  };
  let last = null;
  const choose = async (i, kind, how) => {
    const before = await st();
    if (how === 'pad') {
      if (!(await padTo(i))) { check(false, `${GPU}: the pad reached choice ${i} (${KIND[kind]})`); return false; }
      await press('south', 14);
    } else {
      const x = before.tpx[2 * i], y = before.tpx[2 * i + 1];
      if (before.target !== i) await point(x, y);
      await point(x, y, 14);
    }
    const after = await st();
    const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
    last = { before, after };
    return after.hash !== before.hash && after[counts][kind] === before[counts][kind] + 1;
  };
  const sawSell = { lit: false };
  try {
    await h.command(`env ASHLAR_SEATS=${seats} ASHLAR_SEED=${seed} ASHLAR_FAST=1${hide ? ` ASHLAR_TEST_HIDE=${hide}` : ''}`);
    let s = await st();
    for (let n = 0; !s.help && n < 600; n += 20) { await h.step(20); s = await st(); }
    if (!hide && seed === SEEDS[0]) {
      /* CONTROL: confirm under the how-to-play card closes it and plays nothing */
      const b = s;
      await press('south', 10);
      s = await st();
      check(b.help === 1 && s.hash === b.hash && s.decisions === b.decisions, `${GPU} CONTROL: confirm under the how-to-play card plays no move (card was up ${b.help}): caught`);
    } else if (s.help) { await press('south', 10); s = await st(); }
    s = await settle(s);
    if (!hide && seed === SEEDS[0]) {
      /* CONTROL: a tap far from every choice (the cloth at the left edge) */
      const b = s;
      await point(30, 400);
      await point(30, 400, 12);
      s = await st();
      check(s.hash === b.hash && s.pointer_picks === b.pointer_picks, `${GPU} CONTROL: a tap away from every choice plays no move: caught`);
      await tipHover(h, check, `${GPU}: the second seat's panel`, 0.1, 0.06);
      s = await st();
    }
    const TB = s.t_build; /* the first plaque's target: the hand's slots come before it */
    for (let guard = 0; s.winner < 0 && guard < 400 && (hide || !allDone(want)); guard++) {
      if (!mine(s)) { s = await settle(s, hide ? 900 : 9000); if (hide && !mine(s)) break; continue; }
      if (s.phase === ACT && s.tkind[TB + 2] === 4) sawSell.lit = true;
      if (hide && guard > 24) break;
      let pick = -1, kind = 0;
      if (s.phase === PICK) {
        for (let i = 0; i < TB && pick < 0; i++) if (s.tkind[i] && KINDS.some((kk) => kk > 1 && kk < 7 && need(kk) && (s.slot_kinds[i] >> kk & 1))) pick = i;
        if (pick < 0) pick = s.tkind.findIndex((x, i) => i < TB && x > 0);
        kind = s.tkind[pick]; /* 1, or 7 on the neutral city's pick */
      } else {
        for (let t = TB; t < TB + 3 && pick < 0; t++) if (s.tkind[t] && need(s.tkind[t])) pick = t;
        if (pick < 0) for (let t = TB; t < TB + 3 && pick < 0; t++) if (s.tkind[t] && s.tkind[t] !== 4) pick = t;
        if (pick < 0) pick = s.tkind.findIndex((x, i) => i >= TB && x > 0);
        kind = s.tkind[pick];
      }
      const how = need(kind) ?? 'pad';
      const ok = await choose(pick, kind, how);
      if (!hide && need(kind) === how) {
        check(ok, `${GPU} seed ${seed}: ${KIND[kind]} with the ${how} changed the rules state and counted once`);
        if (ok) done[how].add(kind);
        if (ok && !need(kind)) await h.shot(join(OUT, `${GPU}-move-${kind}-${KIND[kind].replace(/ /g, '-')}.png`));
      } else if (!ok) check(false, `${GPU} seed ${seed}: ${KIND[kind]} (choice ${pick}) with the ${how} did not land (cursor ${last?.before.target} -> ${last?.after.target}, phase ${last?.before.phase} -> ${last?.after.phase})`);
      s = await settle(await st(), hide ? 900 : 9000);
    }
  } finally {
    await h.close();
  }
  return sawSell.lit;
}

for (const seed of SEEDS) { if (allDone(KINDS.filter((k) => !TWO.includes(k)))) break; await match(seed); }
for (const seed of SEEDS) { if (allDone(TWO)) break; await match(seed, '', 'p,c0'); }
for (const kd of KINDS) check(done.pad.has(kd) && done.pointer.has(kd), `${GPU}: ${KIND[kd]} played on the pad (${done.pad.has(kd)}) and with the pointer (${done.pointer.has(kd)})`);
const lit = await match(SEEDS[0], 'sell');
check(!lit, `${GPU} CONTROL: with ASHLAR_TEST_HIDE=sell the sell plaque is never lit for the person, so this test could not find it: caught`);
console.log(failed ? `${failed} failed` : 'ashlar moves: all passed');
process.exit(failed ? 1 : 0);
