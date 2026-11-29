#!/usr/bin/env node
// Bolt Haulers: one frame of a cart through romdev, for the launcher art and the README's screenshot.
//
//   node games/bolthaulers/tools/shot.mjs <app> <out.png> [--size WxH] [--gl] [--frames N] [--until FIELD>VALUE]
//        [--after N] [--press BUTTON@FRAME ...] [KEY=VALUE ...]
//
// Loads build/cart-wgpu/carts/<app>.wasc (seeded at 1920x1080; at another size unseeded, so the host's preferred size
// sets the render scale), sends KEY=VALUE as the engine's env request, presses the pad buttons at the frames given (one
// timeline), steps to frame N in ranges, or until the debug field passes the value (checked every 10 frames) and then
// --after frames more, writes the frame and shuts the host down. The server comes from ROMDEV_URL (the pool sets it).
import { resolve } from 'node:path';
import { openCart } from '../../../tests/lib/romdev.mjs';

const args = process.argv.slice(2);
const pos = [], env = [], presses = [];
let size = '1920x1080', gl = false, frames = 600, until = null, after = 0;
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--size') size = args[++i];
  else if (a === '--gl') gl = true;
  else if (a === '--frames') frames = +args[++i];
  else if (a === '--after') after = +args[++i];
  else if (a === '--until') { const m = /^([\w.]+)>(-?\d+)$/.exec(args[++i]); if (!m) throw new Error('--until FIELD>VALUE'); until = { field: m[1], value: +m[2] }; }
  else if (a === '--press') { const [b, f] = args[++i].split('@'); presses.push({ frame: +f, buttons: [b], until: +f + 3 }); }
  else if (/^[A-Z_][A-Z0-9_]*=/.test(a)) env.push(a);
  else pos.push(a);
}
const [app, outArg] = pos;
if (!app || !outArg) { console.error('usage: shot.mjs <app> <out.png> [--size WxH] [--frames N] [--until F>V] [--after N] [--press B@F] [KEY=VALUE ...]'); process.exit(2); }
const out = resolve(outArg);
const [w, h] = size.split('x').map(Number);
const seeded = size === '1920x1080';
const cart = await openCart(app, { gpu: gl ? 'gl' : 'webgpu', seed: seeded ? 1 : null, tag: 'bh-art', load: { preferredSize: { width: w, height: h } } });
try {
  if (env.length) await cart.command(`env ${env.join(' ')}`);
  if (presses.length) await cart.timeline(presses, Math.max(...presses.map((p) => p.until)) + 2);
  if (until) {
    for (let n = 0; ; n += 10) {
      if (n > 12000) throw new Error(`${until.field} never passed ${until.value} in 12000 frames`);
      const v = (await cart.state())[until.field];
      if (v > until.value) break;
      await cart.step(10);
    }
    if (after) await cart.step(after);
  } else if (frames > cart.frame) await cart.step(frames - cart.frame);
  await cart.shot(out);
  console.log(`${out}: frame ${cart.frame} of ${app}`);
} finally { await cart.close(); }
