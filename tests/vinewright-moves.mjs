// Vinewright: every kind of move played through the real UI through romdev, each once on the pad and once with the
// pointer, and each checked against the rules (the match's state hash moved, and the game's count of that seat's
// moves of that kind, by that input, went up by one).
//
//   node tests/vinewright-moves.mjs [--gpu gl|webgpu] [--out out/vinewright]
//
// Seats: a person on pad 1 and an Easy computer, short waits, and the test deal (VINEWRIGHT_RICH=1: seat 1 starts
// with coins, grapes, wines, two orders, vine cards, a planted vine, the stone cellar and seven visitors, every card
// taken from its deck), so every kind of move comes up in a year or two. The test plays seat 1 as a player who wants
// to try everything: it takes the choice of a kind it still needs, or the action, dawn row or visitor whose panel leads
// to one, and otherwise the first choice. Each needed kind is entered with the input it still lacks: the pad (the d-pad
// toward the choice's point on screen, then confirm) or the pointer (a tap to point at it, a tap again to choose).
// Planting is two picks (the vine card, then its field), entered both with the same input. Up to three matches.
// CONTROLS that must fail: a tap on the table's edge away from every choice, and confirm on the pad while the
// how-to-play card is up, each run through the same "a move was played" check, which must find none.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'vinewright-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/vinewright');
mkdirSync(OUT, { recursive: true });
const gi = argv.indexOf('--gpu');
const GPU = gi >= 0 ? argv[gi + 1] : 'webgpu';
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// rules.h: the move kinds a person makes (M_DRAW is chance), actions, phases
const KIND = ['dawn row', 'place a worker', 'pass', 'done', 'plant', 'build', 'harvest', 'make wine', 'fill an order', 'sell a grape', 'sell or buy a field',
  'play a visitor', 'visitor option', 'uproot', 'pour or sell a wine', 'give up a card', 'draw a visitor'];
const M = { WAKE: 0, PLACE: 1, PASS: 2, DONE: 3, PLANT: 4, BUILD: 5, HARVEST: 6, MAKE: 7, FILL: 8, SELLGRAPE: 9, FIELD: 10, VISIT: 11, OPTION: 12, UPROOT: 13, WINE: 14, DISCARD: 15, DECK: 16 };
const A = { VINE: 0, TOUR: 1, BUILD: 2, SVISIT: 3, SELL: 4, PLANT: 5, ORDER: 6, HARVEST: 7, TRAIN: 8, WVISIT: 9, MAKE: 10, FILL: 11, JOBS: 12, PLOUGH: 13 };
const S_PLOUGH = 2;
const PH_WAKE = 1, PH_PLACE = 2;
const LEADS = { [A.SELL]: [M.SELLGRAPE, M.FIELD, M.DONE], [A.PLANT]: [M.PLANT], [A.BUILD]: [M.BUILD], [A.SVISIT]: [M.VISIT, M.OPTION, M.UPROOT, M.DISCARD],
  [A.WVISIT]: [M.VISIT, M.OPTION, M.WINE, M.DISCARD], [A.HARVEST]: [M.HARVEST], [A.MAKE]: [M.MAKE], [A.FILL]: [M.FILL], [A.PLOUGH]: [M.UPROOT, M.HARVEST] };
const VIS_GIVES = { 8: [M.UPROOT, M.OPTION], 15: [M.DISCARD, M.OPTION], 28: [M.WINE], 36: [M.WINE], 30: [M.DISCARD, M.OPTION], 1: [M.OPTION], 24: [M.OPTION] };
// target_code (main.c): a move type * 10000 + a * 100 + b; a vine card to plant: 200000 + kind; put back: 210000
const decode = (c) => c >= 200000 ? { vine: c < 210000 ? c - 200000 : -1 } : { type: Math.floor(c / 10000), a: Math.floor((c % 10000) / 100), b: c % 100 };

const done = { pad: new Set(), pointer: new Set() };
const need = (type) => !done.pad.has(type) ? 'pad' : !done.pointer.has(type) ? 'pointer' : null;
const allDone = () => KIND.every((_, t) => !need(t));

async function match(seed) {
  const h = await openCart('vinewright', { gpu: GPU, seed: 1, tag: `moves-${GPU}-${seed}` });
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
  const settle = async (s, limit = 6000) => { for (let n = 0; !mine(s) && !s.over && n < limit; n += 20) { await h.step(20); s = await st(); } return s; };
  const padTo = async (i) => {
    let s = await st();
    for (let n = 0; s.cursor !== i && n < 30; n++) {
      const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * i], ty = s.target_px[2 * i + 1];
      const dx = tx - cx, dy = ty - cy;
      let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
      if (n >= 15) dir = ['right', 'down', 'left', 'up'][n % 4]; /* a hop that went nowhere: walk the table */
      await press(dir, 6);
      s = await st();
    }
    return s.cursor === i;
  };
  let last = null;
  const enter = async (i, how) => {
    const before = await st();
    if (how === 'pad') {
      if (!(await padTo(i))) return { ok: false, before, after: await st() };
      await press('south', 12);
    } else {
      const x = before.target_px[2 * i], y = before.target_px[2 * i + 1];
      if (before.cursor !== i) await point(x, y);
      await point(x, y, 12);
    }
    return { ok: true, before, after: await st() };
  };
  // choose target i with `how`; a vine card first, then its field; true when a move of that type landed with that input
  const choose = async (i, how, type, vine) => {
    const first = await st();
    if (vine) {
      const r = await enter(i, how);
      if (!r.ok || r.after.mode !== 1) return false;
      const ts = Array.from({ length: r.after.ntargets }, (_, j) => ({ j, ...decode(r.after.target_code[j]) }));
      const field = ts.find((x) => x.type === M.PLANT);
      if (!field) return false;
      await enter(field.j, how);
    } else await enter(i, how);
    const after = await st();
    const counts = how === 'pad' ? 'pad_types' : 'pointer_types';
    last = { before: first, after, counts, type };
    return after.state_hash !== first.state_hash && after[counts][type] === first[counts][type] + 1;
  };
  let s;
  try {
    await h.command(`env VINEWRIGHT_SEATS=p,c0 VINEWRIGHT_SEED=${seed} VINEWRIGHT_FAST=1 VINEWRIGHT_RICH=1`);
    s = await settle(await st());
    if (seed === 21) {
      /* CONTROL: a tap on the table's edge, away from every choice */
      const b = s;
      await point(8, 700);
      await point(8, 700, 12);
      s = await st();
      const played = s.state_hash !== b.state_hash || s.pointer_types.some((v, t) => v !== b.pointer_types[t]);
      check(!played, `${GPU} CONTROL: a tap away from every choice plays no move (played ${played}): caught`);
      /* CONTROL: confirm on the pad under the how-to-play card */
      await press('north', 12);
      s = await st();
      const helpUp = s.help === 1;
      const b2 = s;
      await press('south', 6);
      s = await st();
      check(helpUp && s.state_hash === b2.state_hash && s.pad_types.every((v, t) => v === b2.pad_types[t]), `${GPU} CONTROL: confirm under the how-to-play card plays no move (card up ${helpUp}): caught`);
      if (s.help) { await press('south', 12); s = await st(); }
      s = await settle(s);
    }
    for (let guard = 0; !s.over && guard < 700 && !allDone(); guard++) {
      if (!mine(s)) { s = await settle(s); continue; }
      const t = Array.from({ length: s.ntargets }, (_, i) => ({ i, ...decode(s.target_code[i]) }));
      const moves = t.filter((x) => x.type !== undefined);
      let pick = null;
      // a needed kind on the table now (pass and done last: they end a turn or a step)
      pick = moves.find((x) => x.type !== M.PASS && x.type !== M.DONE && need(x.type));
      if (!pick && need(M.PLANT)) pick = t.find((x) => x.vine >= 0);
      // a visitor whose panel leads to a needed kind
      if (!pick) pick = moves.find((x) => x.type === M.VISIT && (VIS_GIVES[x.a] || []).some((y) => need(y)));
      // an action whose panel leads to a needed kind
      if (!pick && s.phase === PH_PLACE) {
        pick = moves.find((x) => x.type === M.PLACE && x.a === A.PLOUGH && need(M.UPROOT));
        pick ??= moves.find((x) => x.type === M.PLACE && (LEADS[x.a] || []).some((y) => need(y)) && !(x.a === A.SELL && !need(M.SELLGRAPE) && !need(M.FIELD) && !need(M.DONE)));
        if (!pick && need(M.UPROOT)) pick = moves.find((x) => x.type === M.PLACE && x.a === A.BUILD);
      }
      if (!pick && s.phase === PH_WAKE && need(M.DECK)) pick = moves.find((x) => x.type === M.WAKE && x.a === 4);
      if (!pick && moves.some((x) => x.type === M.BUILD) && need(M.UPROOT)) pick = moves.find((x) => x.type === M.BUILD && x.a === S_PLOUGH);
      if (!pick && need(M.DONE)) pick = moves.find((x) => x.type === M.DONE);
      if (!pick && need(M.PASS)) pick = moves.find((x) => x.type === M.PASS);
      /* still needing wine made or an order filled: winter work. In summer pass early (workers kept for winter); in
       * winter harvest so there are grapes */
      if (!pick && s.phase === PH_PLACE && (need(M.MAKE) || need(M.FILL))) {
        if (s.season === 1) pick = moves.find((x) => x.type === M.PASS);
        else pick = moves.find((x) => x.type === M.PLACE && x.a === A.HARVEST) ?? moves.find((x) => x.type === M.PLACE && x.a === A.ORDER);
      }
      pick ??= moves.find((x) => x.type !== M.PASS) ?? moves[0] ?? t[0];
      const type = pick.vine >= 0 ? M.PLANT : pick.type;
      if ((need(M.MAKE) === "pointer" || need(M.FILL) === "pointer") && process.env.VW_MOVES_DEBUG) console.log(`  y${s.year} season ${s.season} phase ${s.phase}: offered [${[...new Set(moves.map((x) => x.type === M.PLACE ? `p${x.a}` : x.type))].join(" ")}] picked ${pick.type === M.PLACE ? `p${pick.a}` : pick.type}`);
      const how = need(type) ?? 'pad';
      const ok = await choose(pick.i, how, type, pick.vine >= 0);
      if (need(type) === how) {
        check(ok, `${GPU} seed ${seed}: ${KIND[type]} with the ${how} changed the rules state and counted once`);
        if (ok) done[how].add(type);
        if (ok && done.pad.has(type) && done.pointer.has(type)) await h.shot(join(OUT, `${GPU}-move-${String(type).padStart(2, '0')}-${KIND[type].replace(/ /g, '-')}.png`));
      } else if (!ok) {
        const d = last && last.after[last.counts].map((v, ty) => v - last.before[last.counts][ty]).map((v, ty) => v ? `${KIND[ty]} +${v}` : '').filter(Boolean).join(', ');
        check(false, `${GPU} seed ${seed}: ${KIND[type]} (choice ${pick.i}) with the ${how} did not land (cursor ${last?.before.cursor} -> ${last?.after.cursor}, counted: ${d || 'nothing'}, phase ${last?.before.phase} -> ${last?.after.phase})`);
      }
      s = await settle(await st());
    }
    console.log(`match ${seed} ended: over ${s.over}, year ${s.year}, phase ${s.phase}, turn ${s.turn}, busy ${s.busy}, targets ${s.ntargets}`);
  } finally {
    await h.close();
  }
}

for (let seed = 21; seed <= 23 && !allDone(); seed++) await match(seed);
for (let t = 0; t < KIND.length; t++) check(done.pad.has(t) && done.pointer.has(t), `${GPU}: ${KIND[t]} played on the pad (${done.pad.has(t)}) and with the pointer (${done.pointer.has(t)})`);
console.log(failed ? `${failed} failed` : 'vinewright moves: all passed');
process.exit(failed ? 1 : 0);
