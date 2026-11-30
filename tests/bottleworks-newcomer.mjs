// Bottleworks: a newcomer plays a whole game on one pad from on-screen cues alone, against two Easy computer players,
// and uses every kind of move at least once.
//
//   node tests/bottleworks-newcomer.mjs [--gpu gl|webgpu|gl,webgpu] [--seed N]   (seed 3 by default)
//
// The bot reads only what the table shows: the lit choices (bw.tkind, where they sit on screen bw.tpx) and the one the
// cursor starts on (the table's suggestion). It closes the how-to-play card with confirm, then at each of its turns
// walks the cursor with the direction actions to a lit choice of a kind it has not played yet (when one is lit), or
// keeps the suggestion, and confirms. It never presses back. Pass: the game ends with a winner and the bot played all
// fourteen kinds of move by pad. CONTROL that must fail: the same bot with BOTTLEWORKS_TEST_HIDE=enough (the table
// never offers "add no more" to a person) cannot play that kind.
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { KIND, K, PREFER, driver, playKind, effect } from './bottleworks-moves.mjs';

async function play(gpu, seed, check, { control = false } = {}) {
  const h = await openCart('bottleworks', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  const d = await driver(h);
  const used = new Array(KIND.length).fill(0);
  let s;
  try {
    await h.command(`env BOTTLEWORKS_SEATS=p,c0,c0 BOTTLEWORKS_SEED=${seed} BOTTLEWORKS_FAST=1${control ? ' BOTTLEWORKS_TEST_HIDE=enough' : ''}`);
    await h.step(60);
    s = await d.st();
    if (s.help) { await d.press('south', 20); s = await d.st(); }
    check(s.help === 0, `${gpu}: confirm closes the how-to-play card`);
    for (let iter = 0; iter < 3000; iter++) {
      s = await d.st();
      if (s.winner >= 0) break;
      if (s.turn !== 0) { await h.step(20); continue; }
      const kinds = s.tkind;
      let want = PREFER.find((kd) => kinds.includes(kd) && !used[kd]);
      if (!used[K.enough] && used[K.pass] && kinds.includes(K.bid) && want === K.pass) want = K.bid;
      if (want === K.tear && s.placed[0] <= 5) want = undefined; /* (a newcomer does not strip its works) */
      if (want === K.done && kinds.includes(K.buy) && !used[K.buy]) want = K.buy;
      if (!want) want = kinds[s.cursor] || kinds.find((x) => x);
      /* to be last in line once (the only seat that may add more to the market), go for the highest order tile: the
       * right-most tile on the rack and the biggest bid plate */
      let chosen = -1;
      if (!used[K.enough] && (want === K.pick || want === K.bid)) for (let t = 0; t < kinds.length; t++) if (kinds[t] === want) chosen = t;
      /* then the lowest tile, so next round another seat picks first and opens bidding the newcomer may drop out of */
      else if (!used[K.pass] && want === K.pick) chosen = kinds.indexOf(K.pick);
      const [walked, after, why] = await playKind(d, s, want, 'pad', chosen);
      if (!check(walked, `${gpu}: the pad reaches a lit ${KIND[want]} (${why || 'ok'})`)) break;
      const fx = effect(want, s, after, 0);
      if (!check(after.decisions > s.decisions && fx, `${gpu}: ${KIND[want]} by pad in round ${s.round}: ${fx ? 'the rules moved on' : 'NOT as expected'}`)) break;
      used[want]++;
    }
    s = await d.st();
    const missing = KIND.slice(1).filter((_, i) => !used[i + 1]);
    if (control) check(!used[K.enough] && missing.includes('enough'), `CONTROL ${gpu}: with "add no more" off the table the newcomer cannot play it (missing ${missing.join(', ') || 'none'}): caught`);
    else {
      check(s.winner >= 0 && s.games_done === 1, `${gpu}: the game ends with a winner (${s.winner}, cash ${s.cash.slice(0, 3).join(' ')})`);
      check(missing.length === 0, `${gpu}: the newcomer played every kind of move by pad${missing.length ? ` (missing: ${missing.join(', ')})` : ''}`);
    }
    console.log(`${gpu}${control ? ' control' : ''} seed ${seed}: ${KIND.slice(1).map((n, i) => `${n} ${used[i + 1]}`).join(', ')}; frame ${await h.now()}`);
    return missing.length === 0;
  } finally {
    await h.close();
  }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(ROOT, 'tests/bottleworks-newcomer.mjs')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'bottleworks-newcomer', process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const argv = process.argv.slice(2);
  const si = argv.indexOf('--seed');
  const seed = si >= 0 ? +argv[si + 1] : 3;
  let failed = 0;
  const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
  for (const gpu of gpusArg(process.argv)) await play(gpu, seed, check);
  await play(gpusArg(process.argv)[0], seed, check, { control: true });
  console.log(failed ? `${failed} failed` : 'bottleworks newcomer: all passed');
  process.exit(failed ? 1 : 0);
}
