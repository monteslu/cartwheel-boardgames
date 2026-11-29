// Bolt Haulers dev tool: the r187 program states the dual carts ask for and the table lacks, read from the carts
// themselves on romdev (debug field cw.three.missing_states) after a whole fast game, on GL and WebGPU, at each
// graphics preset. (The engine's programs.mjs --carts does the same; it stops at once in this SDK, see the report.)
//   node games/bolthaulers/tools/missing-states.mjs [app ...]      prints one state per line, sorted
import { openCart } from '../../../tests/lib/romdev.mjs';
const apps = process.argv.slice(2).length ? process.argv.slice(2) : ['bolthaulers_auto', 'bolthaulers'];
const presets = ['high', 'verylow', 'low', 'medium', 'ultra'];
const found = new Set();
for (const app of apps)
  for (const gpu of ['gl', 'webgpu'])
    for (const preset of presets) {
      const h = await openCart(app, { gpu, seed: 1, tag: `bh-ms-${preset}` });
      try {
        const env = app === 'bolthaulers' ? 'BOLTHAULERS_SEATS=p:c1 BOLTHAULERS_FAST=1' : 'BOLTHAULERS_FAST=1';
        await h.command(`env ${env}`);
        if (preset !== 'high') await h.command(`quality ${preset}`);
        await h.step(app === 'bolthaulers' ? 1500 : 5000);
        const v = await h.read('cw.three.missing_states');
        const list = Array.isArray(v) ? v : typeof v === 'string' ? v.split(/[\s,;]+/) : [];
        for (const s of list) if (s && /\+|standard|depth|basic/.test(s)) found.add(s);
        console.error(`${app} ${gpu} ${preset}: ${list.filter(Boolean).length} missing`);
      } finally { await h.close(); }
    }
console.log([...found].sort().join('\n'));
