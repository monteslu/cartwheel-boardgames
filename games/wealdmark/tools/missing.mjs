// The program states Wealdmark's carts ask for that their table lacks (the pipeline request's missing_states), read through romdev
// on GL and WebGPU over every graphics preset, with a person's seat (ghosts) and the self-playing cart. A stand-in for
// `programs.mjs --carts` (see the report); prints the union, one state a line, for programs/wealdmark.txt.
//   node games/wealdmark/tools/missing.mjs        (on a GPU lane with a romdev server)
import { openCart } from '../../../tests/lib/romdev.mjs';

const runs = [
  { app: 'wealdmark_auto', env: '', frames: 1500 },
  { app: 'wealdmark', env: 'env WEALDMARK_SEATS=p,c1 WEALDMARK_SEED=3 WEALDMARK_NEWCOMER=1 WEALDMARK_FAST=1', frames: 900 },
];
const presets = ['verylow', 'low', 'medium', 'high', 'ultra'];
const all = new Set();
for (const gpu of ['gl', 'webgpu'])
  for (const r of runs)
    for (const p of presets) {
      const h = await openCart(r.app, { gpu, seed: 1, tag: `miss-${gpu}-${p}` });
      try {
        if (r.env) await h.command(r.env);
        if (p !== 'high') await h.command(`quality ${p}`);
        for (let f = 0; f < r.frames; f += 150) {
          await h.step(150);
          const rep = await h.command("pipeline");
          const m = rep && typeof rep.missing_states === "string" ? rep.missing_states : null;
          if (m === null) throw new Error(`${gpu} ${r.app} ${p}: the pipeline reply has no missing_states (${JSON.stringify(rep).slice(0, 200)})`);
          for (const x of m.split("\n")) if (x.trim()) all.add(x.trim());
        }
        console.error(`${gpu} ${r.app} ${p}: ${all.size} so far`);
      } finally {
        await h.close();
      }
    }
console.log([...all].sort().join('\n'));
