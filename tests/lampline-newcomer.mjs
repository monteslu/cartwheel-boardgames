// Lampline: a newcomer plays a whole game on one pad against CPU Easy, from what the screen shows alone.
//
//   node tests/lampline-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The bot reads only what a person sees: the targets the table offers (lampline.target_kind, the lit routes, cards,
// piles, plates and cities) and where they are, and the table's suggestion (where the cursor starts). It closes the
// how-to-play card with confirm, then at each of its choices tries a kind of move it has not played yet when the table
// offers one (a tunnel or grey route first for a claim, so the payment and tunnel steps come up), else takes the
// suggestion. It walks the cursor with the direction actions and confirms; it never uses the pointer or the keyboard.
// The game must end with a winner and the bot must have played every kind of move (the twelve of
// tests/lampline-moves.mjs).
// CONTROL that must fail: LAMPLINE_TEST_HIDE=5 (the table never offers the station stand): the bot never builds a
// station, so not every kind is played.
// The newcomer plays inside romdev (tests/lib/bot.mjs: input({op:'policy'}), the bot in lampline-moves.mjs): a game is
// one request, not one or two a look.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { runBot } from './lib/bot.mjs';
import { KIND, K, NEEDED, BOT_SRC, llFields } from './lampline-moves.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lampline-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

async function play(gpu, { control = false } = {}) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  try {
    await h.command(`env LAMPLINE_SEATS=p,c0 LAMPLINE_SEED=11 LAMPLINE_FAST=1 LAMPLINE_MAP=2${control ? ' LAMPLINE_TEST_HIDE=5' : ''}`);
    const fields = await llFields(h);
    /* the whole game, one request: 120 frames, the card closed, then a choice at each look */
    const r = await runBot(h, { src: BOT_SRC, args: { bot: 'newcomer', gpu }, fields, maxFrames: 2000000 });
    const R = r.result, used = R.used || [];
    check(R.help === 1, `${gpu}: the how-to-play card is up at the start`);
    for (const [ok, msg] of R.checks || []) check(ok, msg);
    const s = {};
    for (const [key, v] of Object.entries(r.fields)) if (key.startsWith('lampline.')) s[key.slice(9)] = v;
    const missing = NEEDED.filter((kd) => !used[kd]).map((kd) => KIND[kd]);
    if (control) check(s.over === 1 && !used[K.stand] && !used[K.city], `CONTROL ${gpu}: with the station stand left off the table no station is built (stand ${used[K.stand]}, city ${used[K.city]}): caught`);
    else {
      check(s.over === 1 && s.winner >= 0, `${gpu}: the game ends with a winner (winner ${s.winner}, scores ${s.score.slice(0, 2)}, turns ${s.turns}; the pad reached ${R.reached} targets)`);
      check(missing.length === 0, `${gpu}: the newcomer played every kind of move from the screen alone${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
      await h.shot(join(ROOT, 'out', `lampline-newcomer-${gpu}-end.png`));
    }
  } finally {
    await h.close();
  }
}

const gpus = gpusArg(process.argv);
for (const gpu of gpus) await play(gpu);
await play(gpus[0], { control: true });
console.log(failed ? `${failed} failed` : 'lampline newcomer: all passed');
process.exit(failed ? 1 : 0);
