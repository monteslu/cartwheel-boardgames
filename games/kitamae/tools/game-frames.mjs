#!/usr/bin/env node
// How many frames a seeded Kitamae game takes on romdev (to size the gates' frame budgets): loads a cart, sends the
// test switches, steps in spans of 100 frames (with --press, the confirm action pressed every 20 frames, as the
// newcomer gate's input does) and prints the frame each game ends. Run it under the GPU lock.
//   node games/kitamae/tools/game-frames.mjs <app> <max-frames> [--gpu gl|webgpu] [--press] KEY=VALUE ...
import { openCart } from '../../../tests/lib/romdev.mjs';

const args = process.argv.slice(2);
const app = args[0], max = +args[1];
const gpu = args.includes('--gpu') ? args[args.indexOf('--gpu') + 1] : 'gl';
const press = args.includes('--press');
const env = args.filter((a) => /^[A-Z_]+=/.test(a)).join(' ');
const h = await openCart(app, { gpu, seed: 1, tag: 'frames' });
try {
  if (env) await h.command(`env ${env}`);
  let done = 0;
  for (let f = 0; f < max; f += 100) {
    if (press) {
      const at = h.frame, tl = [];
      for (let t = Math.ceil((at + 1) / 20) * 20 + 10; t < at + 100; t += 20) tl.push({ frame: t, buttons: ['south'], until: t + 3 });
      await h.timeline(tl, at + 100);
    } else await h.step(100);
    const s = await h.state();
    if (s['ki.games_done'] !== done) {
      done = s['ki.games_done'];
      console.log(`${env}: game ${done} over by frame ${h.frame} (turns ${s['ki.turns']}, decisions ${s['ki.decisions']}, winner ${s['ki.winner']}, scores ${s['ki.score']})`);
      if (done >= 2) break;
    }
  }
} finally {
  await h.close();
}
