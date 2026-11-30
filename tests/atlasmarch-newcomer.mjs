// Atlas March: a newcomer plays whole games on one pad against CPU Easy, from what the screen shows alone.
//
//   node tests/atlasmarch-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The bot reads only what a person sees: the lit regions, cards and plaques (am.tkind, am.targ: what a plaque says) and
// where they are, the troop counts on the map, and the table's suggestion (where the cursor starts). It closes the
// how-to-play card with confirm, then at each of its choices tries a kind of move it has not played yet when the table
// offers one, part by part, else takes the suggestion with confirm. It walks the cursor with the direction actions and
// confirms; it never uses the pointer or the keyboard. Two games, each to the end: two players (the bot, an Easy CPU
// and the neutral army: conquer the world), and three (the bot and two Easy CPUs) where the bot picks capitals, the
// shorter game, and names a capital. Over the two the bot must have played all twelve kinds of move: choosing the goal
// and naming a capital exist only in a game of three or more, and the capitals game is too short to hold every other.
// CONTROL that must fail: ATLASMARCH_TEST_HIDE=keep (the table never offers keeping the cards): the bot never keeps
// them, so not every kind is played.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { KIND, K, PH, driver, playKind, offered } from './atlasmarch-moves.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'atlasmarch-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const PREFER = [K.mode, K.capital, K.keep, K.trade, K.occupy, K.blitz, K.attack, K.fortify, K.stop, K.end, K.place, K.setup];

async function game(gpu, seats, seed, { control = false } = {}) {
  const h = await openCart('atlasmarch', { gpu, seed: 1, tag: `${gpu}-newcomer-${seats.length}${control ? '-control' : ''}` });
  const d = await driver(h);
  const tried = new Set(), failedAt = {};
  let s;
  try {
    await h.command(`env ATLASMARCH_SEATS=${seats.join(',')} ATLASMARCH_SEED=${seed} ATLASMARCH_FAST=1${control ? ' ATLASMARCH_TEST_HIDE=keep' : ''}`);
    await h.step(90);
    s = await d.st();
    if (s.help) await d.press('south', 20);
    let moves = 0, attacks = 0;
    for (let iter = 0; iter < 6000; iter++) {
      s = await d.st();
      if (s.winner >= 0) break;
      if (s.turn !== 0 || s.ntargets === 0) { await h.step(30); continue; }
      const off = offered(s);
      let want = PREFER.find((kd) => off.has(kd) && !tried.has(kd) && failedAt[kd] !== s.decisions && !(kd === K.stop && s.took === 0) && !(kd === K.end && off.has(K.fortify)));
      if (s.phase === PH.attack && s.stage === 0) attacks++;
      /* a newcomer stops attacking after a while even when the suggestion would go on */
      if (!want && s.phase === PH.attack && s.stage === 0 && attacks > 12 && s.took > 0) want = K.stop;
      const before = s.decisions;
      let ok = false;
      if (want) ok = await playKind(d, want, 'pad', { goal: seats.length >= 3 ? 'capitals' : 'world' });
      if (want && !ok) failedAt[want] = (await d.st()).decisions;
      if (!want || (!ok && (await d.st()).decisions === before)) await d.press('south', 8);
      const a = await d.st();
      if (a.decisions > before) {
        moves++;
        if (a.last_kind) tried.add(a.last_kind);
        if (a.phase !== PH.attack) attacks = 0;
      }
    }
    s = await d.st();
    if (s.winner < 0) console.log('  (stuck: ' + JSON.stringify({ phase: s.phase, stage: s.stage, turn: s.turn, cursor: s.cursor, kind: s.target_kind, decisions: s.decisions, pending: s.pending, cards: s.cards, round: s.round, lit: s.tkind.map((k, i) => (k ? [i, k, s.targ[i]] : null)).filter(Boolean) }) + ')');
    check(s.winner >= 0 && s.games_done === 1, `${gpu}: the newcomer finishes a whole game on the pad with ${seats.length} seats (winner ${s.winner}, ${moves} of its moves, round ${s.round + 1})`);
    check(s.pointer_picks === 0, `${gpu}: no pointer used (${s.pointer_picks})`);
    return s;
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) {
  const a = await game(gpu, ['p', 'c0'], 11);
  const b = await game(gpu, ['p', 'c0', 'c0'], 12);
  const used = KIND.slice(1).map((n, i) => ({ n, c: (a.pad_kinds[i + 1] || 0) + (b.pad_kinds[i + 1] || 0) }));
  const missing = used.filter((u) => !u.c).map((u) => u.n);
  check(missing.length === 0, `${gpu}: over the two games the newcomer played every kind of move (${used.map((u) => `${u.n} ${u.c}`).join(', ')})${missing.length ? `; missing ${missing.join(', ')}` : ''}`);
}
{
  const gpu = gpusArg(process.argv)[0];
  const c = await game(gpu, ['p', 'c0'], 11, { control: true });
  if (c.pad_kinds[K.keep] === 0) console.log(`CONTROL ${gpu}: with keeping the cards never offered the newcomer never keeps them (keep ${c.pad_kinds[K.keep]}): caught`);
  else { console.log(`FAIL CONTROL ${gpu}: keep played ${c.pad_kinds[K.keep]} times though hidden`); failed++; }
}
console.log(failed ? `${failed} failed` : 'atlasmarch newcomer: all passed');
process.exit(failed ? 1 : 0);
