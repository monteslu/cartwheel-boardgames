// Northlight Fair: a newcomer plays a whole game with a pad alone, from what the screen offers, on romdev (GL and
// WebGPU).
//
// The newcomer is seat 1 (a person on the first pad) against an Easy computer trader (seed 7, the computer quick). It
// reads only what the table shows: the lit targets and where they sit on screen, the "Row +N" chip on its own mat (what
// the row is worth to it), and the cards (how-to, a season's scoring, the results), and it presses only the d-pad and
// confirm. Its play: on its turn ring the bell when the row is worth 4 or more to it (or the bag is not lit), else draw;
// in a sale bid its lowest lit stone when the row is worth 3 or more to it (or Pass is not lit), else pass.
// Pass: the match ends (results card) with a legal winner, the newcomer played every kind of move (draw, ring, bid,
// pass) with the pad, and no turn got stuck. CONTROL that must fail: a pad that only moves and never confirms plays no
// move.
// The newcomer plays inside romdev (tests/lib/bot.mjs: input({op:'policy'})): a game is one request, its presses and
// looks inside it.
//
//   node tests/northlightfair-newcomer.mjs [--gpu gl|webgpu|gl,webgpu]
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { KIND, NF_SRC, fieldsOf, nfFields } from './lib/northlightfair.mjs';
import { runBot } from './lib/bot.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'northlightfair-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}

/* THE NEWCOMER, as a bot (A.control: a pad that only moves and never confirms) */
function* newcomer(A0, f0, R) {
  F = f0;
  let presses = 0, stuck = 0, lastMoves = -1;
  R.myMoves = 0;
  F = yield { steps: [{ frames: 60 }] };
  let f = fl();
  for (let guard = 0; guard < 3000; guard++) {
    if (f.flow === FLOW.RESULTS) break;
    if (f.flow === FLOW.HOWTO || f.flow === FLOW.SEASON) { /* a card: its prompt says confirm */
      if (A.control) { f = yield* press('right'); presses++; if (presses > 40) break; continue; }
      yield* act([{ frames: 70 }]);
      f = yield* press('south', 20);
      continue;
    }
    f = yield* waitPerson();
    if (f.flow !== FLOW.PLAY) continue;
    if (f.moves !== lastMoves) lastMoves = f.moves, stuck = 0;
    if (++stuck > 12) throw new Error(`stuck: 12 tries on one decision (phase ${f.phase}, cursor ${f.cursor}, lit ${lit(f)})`);
    if (A.control) { f = yield* press(['right', 'left', 'up', 'down'][presses % 4]); presses++; if (presses > 40) break; continue; }
    const on = lit(f), me = f.turn, worth = f.track_n > 0 ? f.worth_shown[me] : 0;
    let goal;
    if (f.phase === PHASE.ACT) goal = on.includes(TG.BELL) && (worth >= 4 || !on.includes(TG.BAG)) ? TG.BELL : TG.BAG;
    else {
      const stones = on.filter((t) => t >= TG.STONE0);
      goal = stones.length && (worth >= 3 || !on.includes(TG.PASS)) ? stones[0] : TG.PASS;
    }
    const after = yield* padTo(f, goal);
    presses++;
    if (!after) throw new Error(`the cursor never reached target ${goal} (lit ${on})`);
    if (after.moves > f.moves || after.season !== f.season) R.myMoves++;
    f = after;
    R.presses = presses;
  }
  R.presses = presses;
}
const BOT_SRC = `${NF_SRC}\n${newcomer.toString().replace('function* newcomer', 'function* main')}`;

async function play(gpu, control) {
  const h = await openCart('northlightfair', { gpu, seed: 1, tag: `${gpu}-newcomer${control ? '-control' : ''}` });
  try {
    await h.command('env NF_SEATS=p,c0 NF_SEED=7 NF_FAST=1');
    const r = await runBot(h, { src: BOT_SRC, args: { control }, fields: await nfFields(h), maxFrames: 400000 });
    const f = fieldsOf(r.fields);
    return { finished: f.finished, winners: f.winners, players: f.players, myMoves: r.result.myMoves, presses: r.result.presses, byPad: f.by_pad, score: f.score, moves: f.moves };
  } finally {
    await h.close();
  }
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const t0 = Date.now();
  let r;
  try { r = await play(gpu, false); } catch (e) { console.error(`FAIL northlightfair-newcomer (${gpu}): ${e.message}`); failed++; continue; }
  const legal = r.winners > 0 && r.winners < (1 << r.players);
  const kinds = r.byPad.filter((n) => n > 0).length;
  if (r.finished < 1 || !legal || kinds < 4) {
    console.error(`FAIL northlightfair-newcomer (${gpu}): finished ${r.finished}, winners ${r.winners}, pad moves by kind ${r.byPad} (${KIND.join(', ')})`);
    failed++;
  } else console.log(`ok   northlightfair-newcomer (${gpu}): a whole game, ${r.myMoves} of its ${r.moves} moves the newcomer's (pad moves by kind ${KIND.map((k, i) => `${k} ${r.byPad[i]}`).join(', ')}), scores ${r.score.slice(0, 2).join('/')}, winners ${r.winners} (${((Date.now() - t0) / 1000).toFixed(0)} s)`);
  let c;
  try { c = await play(gpu, true); } catch (e) { c = { error: e.message }; }
  const cm = c.byPad ? c.byPad.reduce((a, b) => a + b, 0) : 0;
  if (c.error || cm === 0) console.log(`CONTROL northlightfair-newcomer (${gpu}): a pad that never confirms plays no move: caught`);
  else { console.error(`FAIL northlightfair-newcomer (${gpu}): CONTROL PASSED (${JSON.stringify(c)})`); failed++; }
}
process.exit(failed ? 1 : 0);
