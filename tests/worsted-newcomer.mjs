// Worsted: a newcomer plays a whole game on one pad against two Easy CPUs, from what the screen shows alone.
//
//   node tests/worsted-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The bot reads only what a person sees: the lit targets (wo.tkind) and where they are, the table's suggestion (where
// the cursor starts) and its rating of each lit choice (wo.tval: the same suggestion, per target). It closes the
// how-to-play card with confirm, then at each of its choices tries a kind of move it has not played yet when the table
// lights one (so every kind is played at least once), else takes the suggestion; until it has had a free develop it
// heads for Manchester, whose label promises one (worsted-moves.mjs towardDevelop). It walks the cursor with the
// direction actions and confirms; it never uses the pointer or the keyboard. The game must end with a winner and the
// bot must have played all eleven kinds of move (wo.kinds_used 11).
// CONTROL that must fail: WORSTED_TEST_HIDE=develop (the table never lights a tile of the player's board to develop):
// the bot never develops, so not every kind is played.
// The newcomer plays inside romdev (tests/lib/bot.mjs: input({op:'policy'}), the bot in worsted-moves.mjs): a game is
// one request, not one or two a look.
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { K } from './worsted-play.mjs';
import { runBot } from './lib/bot.mjs';
import { KIND, BOT_SRC, woFields } from './worsted-moves.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'worsted-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const SEATS = process.env.WORSTED_NEWCOMER_SEATS || 'p,c0,c0';
const SEEDS = (process.env.WORSTED_NEWCOMER_SEED || '31').split(',');

async function play(gpu, { control = false, SEED = SEEDS[0] } = {}) {
  const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  try {
    await h.command(`env WORSTED_SEATS=${SEATS} WORSTED_SEED=${SEED} WORSTED_FAST=1${control ? ' WORSTED_TEST_HIDE=develop' : ''}`);
    const fields = await woFields(h);
    /* the whole game, one request: 90 frames, the card closed, then a choice at each look */
    const r = await runBot(h, { src: BOT_SRC, args: { bot: 'newcomer', gpu }, fields, maxFrames: 600000 });
    const R = r.result, moves = R.moves;
    for (const [ok, msg] of R.checks || []) check(ok, msg);
    const s = {};
    for (const [key, v] of Object.entries(r.fields)) if (key.startsWith('wo.')) s[key.slice(3)] = v;
    if (control) {
      check(s.kinds_used < 11 && s.pad_kinds[K.develop] === 0, `CONTROL ${gpu}: with the board's tiles never lit to develop the newcomer never develops (${s.kinds_used} kinds): caught`);
    } else {
      check(s.winner >= 0 && s.games_done === 1, `${gpu} seed ${SEED}: the newcomer finishes a whole game on the pad (winner seat ${s.winner}, ${moves} of its moves, era ${s.era} round ${s.round}; the pad reached ${R.reached} targets)`);
      check(s.kinds_used === 11, `${gpu}: the newcomer played every kind of move (${s.kinds_used} of 11: ${KIND.slice(1).map((n, i) => `${n} ${s.pad_kinds[i + 1]}`).join(', ')})`);
      check(s.pointer_picks === 0, `${gpu}: no pointer used (${s.pointer_picks})`);
    }
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/worsted-newcomer.mjs')) {
  if (SEEDS.length > 1) { for (const SEED of SEEDS) await play(gpusArg(process.argv)[0], { SEED }); process.exit(0); } /* (a seed search) */
  for (const gpu of gpusArg(process.argv)) await play(gpu);
  await play(gpusArg(process.argv)[0], { control: true });
  console.log(failed ? `${failed} failed` : 'worsted newcomer: all passed');
  process.exit(failed ? 1 : 0);
}
