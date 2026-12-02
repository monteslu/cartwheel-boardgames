// Lampline: how many frames a self-playing game takes on romdev (sizes the gates' frame budgets).
//   node tests/lampline-length.mjs [--gpu gl|webgpu] [ENV=VALUE ...]   (app lampline_auto, or lampline with LAMPLINE_SEATS)
import { openCart, gpusArg } from './lib/romdev.mjs';
import { looker } from './lib/seqlook.mjs';
const env = process.argv.slice(2).filter((a) => /^[A-Z_]+=/.test(a));
const app = env.some((e) => e.startsWith('LAMPLINE_SEATS=')) ? 'lampline' : 'lampline_auto';
for (const gpu of gpusArg(process.argv)) {
  const h = await openCart(app, { gpu, seed: 1, tag: `${gpu}-length` });
  try {
    if (env.length) await h.command(`env ${env.join(' ')}`);
    /* one range: up to 40000 frames, looked at every 1000 (as the old step-and-read did), stopping when a game is done */
    const L = looker(h, ['lampline.done_once', 'lampline.turns', 'lampline.winner', 'lampline.score']);
    const s = await L.run([{ frames: 40000 }], { field: 'lampline.done_once', atLeast: 1, every: 1000 });
    console.log(`${gpu} ${app} ${env.join(' ')}: done ${s['lampline.done_once']} by frame ${L.frameCount}, turns ${s['lampline.turns']}, winner ${s['lampline.winner']}, scores ${s['lampline.score']}`);
  } finally {
    await h.close();
  }
}
