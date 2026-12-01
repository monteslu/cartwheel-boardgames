// Tideholm: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of people's moves of
// that kind, by that input, went up by one).
//
//   node tests/tideholm-moves.mjs [--gpu gl|webgpu] [--out out/tideholm] [--seeds 11,12,13,14] [--map wild|outer|cross|...]
//
// On a sea map (--map outer, cross, saltwaste or scattered) the kinds add a ship, a sail and the pirate; a sail goes
// through its two steps with the one input (the ship to sail, then where it goes, which the cursor starts on).
//
// Seats: a person on pad 1 and two Easy computers, short waits, the newcomer switch on (the cursor starts on a kind of
// move the person has not made yet). The test plays seat 1: when the cursor's choice is a kind that still lacks an input
// it enters it with that input; otherwise it looks for any lit choice of a kind that still lacks one (the pad: the
// d-pad toward the choice's point on screen, then confirm; the pointer: a tap to point at it, a tap again to choose),
// and otherwise confirms what the cursor offers. A trade (with the bank, or an offer to a player) goes through the trade
// table: the Trade plaque, then each step the cursor is walked to (what is given, what is wanted, where it goes), all with
// the one input. Up to eight matches until every kind has both.
// CONTROLS that must fail: a tap away from every choice, and confirm on the pad while the how-to-play card is up, each
// run through the same "a move was played" check, which must find none.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'tideholm-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const arg = (name, dflt) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1] : dflt; };
const OUT = resolve(ROOT, arg('--out', 'out/tideholm'));
mkdirSync(OUT, { recursive: true });
const GPU = arg('--gpu', 'webgpu');
const SEEDS = arg('--seeds', '11,12,13,14,15,16,17,18').split(',').map(Number);
const MAP = arg('--map', 'wild');
const SEA = ['outer', 'cross', 'saltwaste', 'scattered'].includes(MAP);
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h TH_MV_*: kind 1..18 (16..18 only on a sea map)
const KIND = [null, 'hamlet', 'path', 'town', 'roll', 'end turn', 'draw a chart', 'play a chart', 'bank trade', 'offer',
  'accept', 'decline', 'give back', 'corsair', 'take from', 'pick', 'ship', 'sail', 'pirate'];
const TRADE = 100, END = 5, SAIL = 17, UI_SAIL = 106;
const KINDS = KIND.map((_, k) => k).filter((k) => k > 0 && (SEA || k < 16));
const done = { pad: new Set(), pointer: new Set() };
const need = (k) => !done.pad.has(k) ? 'pad' : !done.pointer.has(k) ? 'pointer' : null;
const allDone = () => KINDS.every((k) => !need(k));

async function match(seed) {
  const h = await openCart('tideholm', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const st = async () => { const s = await h.state(); const o = {}; for (const [n, v] of Object.entries(s)) if (n.startsWith('th.')) o[n.slice(3)] = v; return o; };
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
    await h.command(`env TIDEHOLM_SEATS=p,c0,c0 TIDEHOLM_SEED=${seed} TIDEHOLM_FAST=1 TIDEHOLM_NEWCOMER=1 TIDEHOLM_MAP=${MAP}`);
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
    let tradedOn = -1; /* the turn a trade was last tried: once a turn (with nothing to trade the table only opens and closes) */
    for (let guard = 0; !s.over && guard < 900 && !allDone(); guard++) {
      if (!mine(s)) { s = await settle(s); continue; }
      const t = lit(s);
      const cur = t.find((x) => x.i === s.target);
      const tradeHow = need(8) ?? need(9);
      if (s.trade_open || (tradeHow && tradedOn !== s.turns && t.some((x) => x.kind === TRADE) && !(cur && cur.kind < 100 && need(cur.kind)))) {
        tradedOn = s.turns;
        /* a trade through the trade table: open it, then confirm each step the cursor is walked to, with one input */
        const how = tradeHow ?? 'pad', before = s;
        if (!s.trade_open) {
          const door = t.find((x) => x.kind === TRADE);
          if (how === 'pad') { await padTo(door.i); await press('south', 12); }
          else { if (s.target !== door.i) await point(s.tpx[2 * door.i], s.tpx[2 * door.i + 1]); await point(s.tpx[2 * door.i], s.tpx[2 * door.i + 1], 12); }
          s = await st();
        }
        for (let n = 0; s.trade_open && n < 14; n++) {
          if (how === 'pad') await press('south', 10);
          else await point(s.tpx[2 * s.target], s.tpx[2 * s.target + 1], 10);
          s = await st();
        }
        if (s.trade_open) { await press('east', 10); s = await st(); } /* nothing to trade: close the table */
        const counts = how === 'pad' ? 'pad_kinds' : 'pointer_kinds';
        for (const kd of [8, 9])
          if (s[counts][kd] === before[counts][kd] + 1 && need(kd) === how) {
            check(s.hash !== before.hash && s.ui_presses > before.ui_presses, `${GPU} seed ${seed}: ${KIND[kd]} through the trade table with the ${how} changed the rules state and counted once`);
            done[how].add(kd);
            if (!need(kd)) await h.shot(join(OUT, `${GPU}-move-${String(kd).padStart(2, '0')}-${KIND[kd].replace(/ /g, '-')}.png`));
          }
        s = await settle(await st());
        continue;
      }
      /* a sail: the ship (a step of the UI, the rules state unchanged), then where it goes, both with one input */
      const sailHow = need(SAIL);
      const inSail = t.some((x) => x.kind === SAIL) && !t.some((x) => x.kind !== SAIL && x.kind < 100);
      if (sailHow && (inSail || t.some((x) => x.kind === UI_SAIL)) && !(cur && cur.kind < 100 && cur.kind !== SAIL && need(cur.kind))) {
        const before = s;
        if (!inSail) {
          const ship = t.find((x) => x.kind === UI_SAIL);
          if (sailHow === 'pad') { await padTo(ship.i); await press('south', 12); }
          else { if (s.target !== ship.i) await point(s.tpx[2 * ship.i], s.tpx[2 * ship.i + 1]); await point(s.tpx[2 * ship.i], s.tpx[2 * ship.i + 1], 12); }
          s = await st();
          check(s.hash === before.hash && s.ui_presses === before.ui_presses + 1, `${GPU} seed ${seed}: picking a ship to sail with the ${sailHow} is a step of the UI (the rules state unchanged)`);
        }
        const dest = lit(s).find((x) => x.i === s.target && x.kind === SAIL) ?? lit(s).find((x) => x.kind === SAIL);
        if (!dest) { check(false, `${GPU} seed ${seed}: a picked ship shows where it may sail`); await press('east', 10); s = await settle(await st()); continue; }
        const ok = await choose(dest, sailHow);
        check(ok, `${GPU} seed ${seed}: sail with the ${sailHow} changed the rules state and counted once`);
        if (ok) done[sailHow].add(SAIL);
        if (ok && !need(SAIL)) await h.shot(join(OUT, `${GPU}-move-17-sail.png`));
        s = await settle(await st());
        continue;
      }
      const moves = t.filter((x) => x.kind < 100);
      let pick = cur && cur.kind < 100 && need(cur.kind) ? cur : moves.find((x) => need(x.kind) && x.kind !== END) ?? (cur && cur.kind < 100 && cur.kind !== END ? cur : null) ?? moves.find((x) => x.kind === END) ?? moves[0];
      if (!pick) { await press('east', 10); s = await settle(await st()); continue; }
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
console.log(failed ? `${failed} failed` : 'tideholm moves: all passed');
process.exit(failed ? 1 : 0);
