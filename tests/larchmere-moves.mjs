// Larchmere: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of that seat's
// moves of that kind, by that input, went up by one). A move is one to three picks (a die, then what it does, then
// for a build the space); the picks before the last are made with the same input as the last.
//
//   node tests/larchmere-moves.mjs [--gpu gl|webgpu] [--out out/larchmere]
//
// Seats: a person on pad 1 and an Easy computer, short waits. The test plays seat 1 as a player who wants to try
// everything: it builds barges while crates wait at a quay (the quay choice comes only then) and workshops that
// offer a free pick (it may leave it), sells for silver to buy from the market, and ends a turn with silver left
// once. Up to six matches (seeds 21..26) until every kind has both inputs.
// CONTROLS that must fail: a tap on the table away from every choice, and confirm on the pad while the how-to-play
// card is up, each run through the same "a move was played" check, which must find none.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'larchmere-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/larchmere');
mkdirSync(OUT, { recursive: true });
const gi = argv.indexOf('--gpu');
const GPU = gi >= 0 ? argv[gi + 1] : 'webgpu';
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h: move kinds, phases, tiles
const KIND = ['take', 'build', 'sell', 'hire', 'buy', 'quay', 'leave', 'end turn'];
const M = { TAKE: 0, BUILD: 1, SELL: 2, HIRE: 3, BUY: 4, QUAY: 5, SKIP: 6, DONE: 7 };
const ST_ACT = 3;
const T_CRAFT0 = 1, T_BARGE = 21;
const EFFECT_SHOPS = new Set([0, 1, 2, 3, 7].map((w) => T_CRAFT0 + w)); /* wharf, joinery, chapel, drovers' yard, moot hall */
// target_code (main.c): a move type * 10000 + a * 1000 + b * 100 + c; a die 90000 + die; a stored tile 91000 + slot; put back 92000
const decode = (c) => c >= 92000 ? { back: true } : c >= 91000 ? { store: c - 91000 } : c >= 90000 ? { die: c - 90000 }
  : { type: Math.floor(c / 10000), a: Math.floor((c % 10000) / 1000), b: Math.floor((c % 1000) / 100), c: c % 100 };

const done = { pad: new Set(), pointer: new Set() };
const need = (type) => !done.pad.has(type) ? 'pad' : !done.pointer.has(type) ? 'pointer' : null;
const allDone = () => KIND.every((_, t) => !need(t));

async function match(seed) {
  const h = await openCart('larchmere', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const st = async () => { const s = await h.state(); const o = {}; for (const [n, v] of Object.entries(s)) if (n.startsWith('game.')) o[n.slice(5)] = v; return o; };
  const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
  const press = async (button, after = 8) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + 2 + after); };
  const point = async (x, y, after = 10) => {
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: false }, h.session);
    await h.step(after);
  };
  const mine = (s) => s.turn === 0 && !s.busy && !s.over && !s.help && s.ntargets > 0;
  const settle = async (s, limit = 4000) => { for (let n = 0; !mine(s) && !s.over && n < limit; n += 20) { await h.step(20); s = await st(); } return s; };
  const padTo = async (i) => {
    let s = await st();
    for (let n = 0; s.cursor !== i && n < 30; n++) {
      const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * i], ty = s.target_px[2 * i + 1];
      const dx = tx - cx, dy = ty - cy;
      let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
      if (n >= 14) dir = ['right', 'down', 'left', 'up'][n % 4];
      await press(dir, 6);
      s = await st();
    }
    return s.cursor === i;
  };
  // one pick: target i with `how`; returns the state after
  const pick = async (i, how) => {
    const before = await st();
    if (how === 'pad') {
      if (!(await padTo(i))) { check(false, `${GPU}: the pad reached choice ${i}`); return null; }
      await press('south', 12);
    } else {
      const x = before.target_px[2 * i], y = before.target_px[2 * i + 1];
      if (before.cursor !== i) await point(x, y);
      await point(x, y, 12);
    }
    return st();
  };
  let s;
  let ended = false; /* this match: a turn ended with silver left */
  try {
    await h.command(`env LARCHMERE_SEATS=p,c0 LARCHMERE_SEED=${seed} LARCHMERE_FAST=1`);
    s = await settle(await st());
    if (seed === 21) {
      /* CONTROL: a tap on the table away from every choice (the far left edge of the cloth) */
      const b = s;
      await point(6, 360);
      await point(6, 360, 12);
      s = await st();
      const played = s.state_hash !== b.state_hash || s.pointer_types.some((v, t) => v !== b.pointer_types[t]);
      check(!played && s.mode === b.mode, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm on the pad under the how-to-play card */
      await press('north', 12);
      s = await st();
      const helpUp = s.help === 1, b2 = s;
      await press('south', 6);
      s = await st();
      check(helpUp && s.state_hash === b2.state_hash && s.pad_types.every((v, t) => v === b2.pad_types[t]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${helpUp}): caught`);
      if (s.help) { await press('south', 12); s = await st(); }
      s = await settle(s);
    }
    let start = null, spaceShot = false;
    for (let guard = 0; !s.over && guard < 900 && !allDone(); guard++) {
      if (!mine(s)) { s = await settle(s); continue; }
      const t = Array.from({ length: s.ntargets }, (_, i) => ({ i, ...decode(s.target_code[i]) }));
      const moves = t.filter((x) => x.type !== undefined);
      const has = (ty) => moves.find((x) => x.type === ty);
      let choice = null;
      if (s.phase !== ST_ACT && s.mode === 0) { /* an effect: a quay, a free pick or leave it */
        choice = (need(M.QUAY) && has(M.QUAY)) || (need(M.SKIP) && has(M.SKIP)) || moves.find((x) => x.type !== M.SKIP) || moves[0];
        if (choice.type === M.SKIP && !need(M.SKIP) && moves.length > 1) choice = moves.find((x) => x.type !== M.SKIP);
      } else if (s.mode === 0) { /* a die, the market, or the end of the turn */
        if (need(M.BUY) && has(M.BUY)) choice = has(M.BUY);
        else if (need(M.DONE) && has(M.DONE)) choice = has(M.DONE);
        else if (has(M.DONE) && !t.some((x) => x.die !== undefined)) choice = has(M.BUY) || has(M.DONE);
        else choice = t.find((x) => x.die !== undefined) || moves[0];
      } else if (s.mode === 1) { /* what the die does */
        const stores = t.filter((x) => x.store !== undefined);
        const goodStore = stores.find((x) => (s.store[x.store] === T_BARGE && s.quays > 0 && need(M.QUAY)) || (EFFECT_SHOPS.has(s.store[x.store]) && need(M.SKIP)));
        choice = goodStore || (need(M.SELL) && has(M.SELL)) || (need(M.BUILD) && stores[0]) || (need(M.TAKE) && has(M.TAKE)) || (need(M.HIRE) && has(M.HIRE))
          || (need(M.BUY) && has(M.SELL)) || stores[0] || has(M.TAKE) || has(M.SELL) || has(M.HIRE) || t[0];
      } else { /* a space: the one the cursor is on (its ghost and points shown), once pictured */
        choice = moves.find((x) => x.i === s.cursor) || moves[0] || t[0];
        if (!spaceShot) { await h.shot(join(OUT, `${GPU}-space-preview.png`)); spaceShot = true; }
      }
      const how = choice.type !== undefined ? need(choice.type) ?? 'pad' : 'pad'; /* the last pick decides the input counted */
      if (start === null) start = await st();
      const after = await pick(choice.i, how);
      if (!after) { s = await settle(await st()); start = null; continue; }
      if (choice.type !== undefined) {
        const counts = how === 'pad' ? 'pad_types' : 'pointer_types';
        const ok = after.state_hash !== start.state_hash && after[counts][choice.type] === start[counts][choice.type] + 1;
        if (need(choice.type) === how) {
          check(ok, `${GPU} seed ${seed}: ${KIND[choice.type]} with the ${how} changed the rules state and counted once`);
          if (ok) done[how].add(choice.type);
          if (ok && done.pad.has(choice.type) && done.pointer.has(choice.type)) await h.shot(join(OUT, `${GPU}-move-${choice.type}-${KIND[choice.type].replace(/ /g, '-')}.png`));
          if (ok && choice.type === M.DONE) ended = true;
        } else if (!ok) check(false, `${GPU} seed ${seed}: ${KIND[choice.type]} with the ${how} did not land (mode ${start.mode} -> ${after.mode})`);
        start = null;
      }
      s = await settle(after);
    }
    void ended;
  } finally {
    await h.close();
  }
}

for (let seed = 21; seed <= 26 && !allDone(); seed++) await match(seed);
for (let t = 0; t < KIND.length; t++) check(done.pad.has(t) && done.pointer.has(t), `${GPU}: ${KIND[t]} played on the pad (${done.pad.has(t)}) and with the pointer (${done.pointer.has(t)})`);
console.log(failed ? `${failed} failed` : 'larchmere moves: all passed');
process.exit(failed ? 1 : 0);
