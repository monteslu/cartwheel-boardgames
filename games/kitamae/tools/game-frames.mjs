#!/usr/bin/env node
// How many frames a seeded Kitamae game takes on romdev (to size the gates' frame budgets): loads a cart, sends the
// test switches, steps in spans of 500 frames and prints the turn count until the game ends. Run it under the GPU lock.
//   node games/kitamae/tools/game-frames.mjs <app> <max-frames> [--gpu gl|webgpu] KEY=VALUE ...
import { openCart } from '../../../tests/lib/romdev.mjs';

const args = process.argv.slice(2);
const app = args[0], max = +args[1];
const gpu = args.includes('--gpu') ? args[args.indexOf('--gpu') + 1] : 'gl';
const env = args.filter((a) => /^[A-Z_]+=/.test(a)).join(' ');
const h = await openCart(app, { gpu, seed: 1, tag: 'frames' });
try {
  if (env) await h.command(`env ${env}`);
  for (let f = 0; f < max; f += 500) {
    await h.step(500);
    const s = await h.state();
    console.log(`frame ${h.frame}: turns ${s['ki.turns']} decisions ${s['ki.decisions']} games ${s['ki.games_done']} winner ${s['ki.winner']} scores ${s['ki.score']}`);
    if (s['ki.games_done'] >= 1) break;
  }
} finally {
  await h.close();
}
