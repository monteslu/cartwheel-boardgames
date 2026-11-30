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
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { KIND, K, NEEDED, driver, goodTunnel, pick } from './lampline-moves.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lampline-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const UI_PAY = 3;

async function play(gpu, { control = false } = {}) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  const { st, press, settle, walk } = await driver(h);
  const used = new Array(16).fill(0);
  try {
    await h.command(`env LAMPLINE_SEATS=p,c0 LAMPLINE_SEED=11 LAMPLINE_FAST=1 LAMPLINE_MAP=2${control ? ' LAMPLINE_TEST_HIDE=5' : ''}`);
    await h.step(120);
    let s = await st();
    check(s.help === 1, `${gpu}: the how-to-play card is up at the start`);
    await press('south', 20);
    for (let iter = 0; iter < 1500; iter++) {
      s = await settle(20000, 0);
      if (s.over) break;
      const kinds = s.target_kind.slice(0, s.targets);
      const lacks = (kd) => !used[kd];
      const want = { tunnel: lacks(K.tunnel_pay) || lacks(K.tunnel_drop), pay: lacks(K.pay) || lacks(K.back) };
      const order = [K.tunnel_pay, K.tunnel_drop, K.back, K.pay, K.city, K.stand, K.return, K.keep, K.tickets, K.route, K.market, K.deck];
      let kind = order.find((kd) => kinds.includes(kd) && lacks(kd) && !(kd === K.back && s.mode !== UI_PAY));
      if (kind === K.tickets && s.trains[s.seat] < 12) kind = undefined;
      /* a tunnel's extra is paid from a big hand: gather cards first while a tunnel step is still to play */
      const tunnelOffered = kinds.some((kd, i) => goodTunnel(s, i));
      if (want.tunnel && s.mode === 1 && !lacks(K.route) && [K.route, K.market, K.deck, K.tickets, undefined].includes(kind))
        kind = tunnelOffered ? K.route : kinds.includes(K.market) ? K.market : kinds.includes(K.deck) ? K.deck : kind;
      let target = kind !== undefined ? pick(s, kind, s.map, want) : -1;
      if (target < 0) target = s.cursor; /* the table's suggestion */
      if (target < 0) { await h.step(30); continue; }
      if (!check(await walk(target), `${gpu}: the pad walks the cursor to a ${KIND[kinds[target]]} target`)) break;
      await press('south', 8);
      const after = await st();
      if (after.last_kind) used[after.last_kind] = 1;
    }
    s = await settle(20000);
    const missing = NEEDED.filter((kd) => !used[kd]).map((kd) => KIND[kd]);
    if (control) check(s.over === 1 && !used[K.stand] && !used[K.city], `CONTROL ${gpu}: with the station stand left off the table no station is built (stand ${used[K.stand]}, city ${used[K.city]}): caught`);
    else {
      check(s.over === 1 && s.winner >= 0, `${gpu}: the game ends with a winner (winner ${s.winner}, scores ${s.score.slice(0, 2)}, turns ${s.turns})`);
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
