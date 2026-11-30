// Lampline: how many frames a self-playing game takes on romdev (sizes the gates' frame budgets).
//   node tests/lampline-length.mjs [--gpu gl|webgpu] [ENV=VALUE ...]   (app lampline_auto, or lampline with LAMPLINE_SEATS)
import { openCart, gpusArg } from './lib/romdev.mjs';
const env = process.argv.slice(2).filter((a) => /^[A-Z_]+=/.test(a));
const app = env.some((e) => e.startsWith('LAMPLINE_SEATS=')) ? 'lampline' : 'lampline_auto';
for (const gpu of gpusArg(process.argv)) {
  const h = await openCart(app, { gpu, seed: 1, tag: `${gpu}-length` });
  try {
    if (env.length) await h.command(`env ${env.join(' ')}`);
    let s;
    for (let f = 0; f < 40000; f += 1000) {
      await h.step(1000);
      s = await h.state();
      if (s['lampline.done_once']) break;
    }
    console.log(`${gpu} ${app} ${env.join(' ')}: done ${s['lampline.done_once']} by frame ${h.frame}, turns ${s['lampline.turns']}, winner ${s['lampline.winner']}, scores ${s['lampline.score']}`);
  } finally {
    await h.close();
  }
}
