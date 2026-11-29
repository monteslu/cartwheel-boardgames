// Bolt Haulers dev probe: load a cart on romdev, send test switches, step in ranges and print the game's fields;
// on a failure print the cart's last events (its log).
//   node games/bolthaulers/tools/probe.mjs <app> <frames> [step] [KEY=VALUE ...] [--gpu gl|webgpu] [--shot out.png]
import { openCart } from '../../../tests/lib/romdev.mjs';
const args = process.argv.slice(2);
const app = args[0], total = +args[1], stepArg = +args[2] || 300;
const env = args.filter((a) => /^[A-Z_][A-Z0-9_]*=/.test(a));
const gi = args.indexOf('--gpu'), gpu = gi >= 0 ? args[gi + 1] : 'webgpu';
const si = args.indexOf('--shot'), shot = si >= 0 ? args[si + 1] : null;
const h = await openCart(app, { gpu, tag: 'bhprobe' });
const pick = (s) => Object.fromEntries(Object.entries(s).filter(([k]) => k.startsWith('bh.') && !/target_px|enabled/.test(k)));
try {
  if (env.length) await h.command(`env ${env.join(' ')}`);
  for (let f = 0; f < total; f += stepArg) {
    await h.step(stepArg);
    console.log(h.frame, JSON.stringify(pick(await h.state())));
  }
  if (shot) await h.shot(shot);
} catch (e) {
  console.log('ERROR', e.message.slice(0, 400));
  try { const ev = await h.events(); console.log(JSON.stringify(ev).slice(-6000)); } catch (e2) { console.log('no events', e2.message); }
} finally { await h.close(); }
