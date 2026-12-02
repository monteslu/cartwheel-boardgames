// Saltmark: a newcomer plays a whole game on one pad against CPU Easy, from what the screen shows alone.
//
//   node tests/saltmark-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The bot reads only what a person sees: the lit targets (sm.tkind) and where they are, the table's suggestion (where
// the cursor starts), and its rating of each lit choice (sm.tval: the same suggestion, per target). It closes the
// how-to-play card with confirm, then at each of its choices tries a kind of move it has not played yet when the table
// lights one (so every kind is played at least once), else takes the suggestion. It walks the cursor with the
// direction actions and confirms; it never uses the pointer or the keyboard. The game must end with a winner and the
// bot must have played all twelve kinds of move (sm.kinds_used 12).
// CONTROL that must fail: SALTMARK_TEST_HIDE=learn (the table never lights an ability badge): the bot never learns,
// so not every kind is played.
// The newcomer plays inside romdev (tests/lib/bot.mjs: input({op:'policy'}), the bot in saltmark-moves.mjs): a game is
// one request, not one or two a look.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { runBot } from './lib/bot.mjs';
import { KIND, K, BOT_SRC, smFields } from './saltmark-moves.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'saltmark-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

async function play(gpu, { control = false } = {}) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  try {
    await h.command(`env SALTMARK_SEATS=p,c0 SALTMARK_SEED=11 SALTMARK_FAST=1${control ? ' SALTMARK_TEST_HIDE=learn' : ''}`);
    const fields = await smFields(h);
    /* the whole game, one request: 90 frames, the card closed, then a choice at each look */
    const r = await runBot(h, { src: BOT_SRC, args: { bot: 'newcomer', gpu }, fields, maxFrames: 600000 });
    const R = r.result, moves = R.moves;
    for (const [ok, msg] of R.checks || []) check(ok, msg);
    const s = {};
    for (const [key, v] of Object.entries(r.fields)) if (key.startsWith('sm.')) s[key.slice(3)] = v;
    if (control) {
      check(s.kinds_used < 12 && s.pad_kinds[K.learn] === 0, `CONTROL ${gpu}: with the ability badges never lit the newcomer never learns (${s.kinds_used} kinds): caught`);
    } else {
      check(s.winner >= 0 && s.games_done === 1, `${gpu}: the newcomer finishes a whole game on the pad (winner seat ${s.winner}, ${moves} of its moves, round ${s.round}; the pad reached ${R.reached} targets)`);
      check(s.kinds_used === 12, `${gpu}: the newcomer played every kind of move (${s.kinds_used} of 12: ${KIND.slice(1).map((n, i) => `${n} ${s.pad_kinds[i + 1]}`).join(', ')})`);
      check(s.pointer_picks === 0, `${gpu}: no pointer used (${s.pointer_picks})`);
    }
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) await play(gpu);
await play(gpusArg(process.argv)[0], { control: true });
console.log(failed ? `${failed} failed` : 'saltmark newcomer: all passed');
process.exit(failed ? 1 : 0);
