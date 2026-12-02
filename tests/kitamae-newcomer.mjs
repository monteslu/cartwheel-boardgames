// Kitamae: a newcomer plays a whole game on one pad against CPU Easy, from what the screen shows alone.
//
//   node tests/kitamae-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The bot reads only what a person sees: the lit targets (ki.tkind) and where they are, the card each hand card is
// (ki.ttype: its picture), the table's suggestion (where the cursor starts) and its rating of each lit choice (ki.tval).
// It closes the how-to-play card with confirm, then at each of its choices tries a kind of move it has not played yet
// when the table lights one (playing a card that leads to one when it must play a card), else takes the suggestion.
// It walks the cursor with the direction actions and confirms; it never uses the pointer or the keyboard. The game
// must end with a winner and the bot must have played all thirteen kinds of move (ki.kinds_used 13).
// CONTROL that must fail: KITAMAE_TEST_HIDE=hire (the table never lights a hire spot): the bot never hires, so not
// every kind is played.
// The newcomer plays inside romdev (tests/lib/bot.mjs: input({op:'policy'}), the bot in kitamae-moves.mjs): a game is
// one request, not one or two a look.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { runBot } from './lib/bot.mjs';
import { KIND, K, BOT_SRC, kiFields } from './kitamae-moves.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'kitamae-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

async function play(gpu, { control = false } = {}) {
  const h = await openCart('kitamae', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  try {
    await h.command(`env KITAMAE_SEATS=p,c0 KITAMAE_SEED=11 KITAMAE_FAST=1${control ? ' KITAMAE_TEST_HIDE=hire' : ''}`);
    const fields = await kiFields(h);
    /* the whole game, one request: 120 frames, the card closed, then a choice at each look */
    const r = await runBot(h, { src: BOT_SRC, args: { bot: 'newcomer', gpu, iters: control ? 400 : 6000 }, fields, maxFrames: 400000 });
    const R = r.result;
    for (const [ok, msg] of R.checks || []) check(ok, msg);
    const s = {};
    for (const [key, v] of Object.entries(r.fields)) if (key.startsWith('ki.')) s[key.slice(3)] = v;
    if (control) {
      check(s.kinds_used < 13 && s.pad_kinds[K.hire] === 0, `CONTROL ${gpu}: with the hire spots never lit the newcomer never hires (${s.kinds_used} kinds): caught`);
    } else {
      check((R.reached || 0) > 0 && !(R.checks || []).length, `${gpu}: the pad reaches every target the newcomer chose (${R.reached || 0} reaches)`);
      check(s.winner >= 0 && s.games_done === 1, `${gpu}: the newcomer finishes a whole game on the pad (winner seat ${s.winner}, ${R.moves} of its moves, ${s.turns} turns)`);
      check(s.kinds_used === 13, `${gpu}: the newcomer played every kind of move (${s.kinds_used} of 13: ${KIND.slice(1).map((n, i) => `${n} ${s.pad_kinds[i + 1]}`).join(', ')})`);
      check(s.pointer_picks === 0, `${gpu}: no pointer used (${s.pointer_picks})`);
    }
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) await play(gpu);
await play(gpusArg(process.argv)[0], { control: true });
console.log(failed ? `${failed} failed` : 'kitamae newcomer: all passed');
process.exit(failed ? 1 : 0);
