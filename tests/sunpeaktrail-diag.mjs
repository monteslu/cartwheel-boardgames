// Sunpeak Trail diagnostics through romdev: run a cart, print the game's fields every span, the events on an error.
//   node tests/sunpeaktrail-diag.mjs <app> <gpu gl|webgpu> <frames> [KEY=VALUE ...] [--shot <frame>:<file>]...
import { openCart } from './lib/romdev.mjs';
const [app, gpu, framesArg, ...rest] = process.argv.slice(2);
const env = rest.filter((a) => /^[A-Z_]+=/.test(a));
const shots = [], presses = [];
for (let i = 0; i < rest.length; i++) if (rest[i] === '--press') { const [f, b] = rest[++i].split(':'); presses.push({ frame: +f, buttons: [b], until: +f + 3 }); }
for (let i = 0; i < rest.length; i++) if (rest[i] === '--shot') { const [f, file] = rest[++i].split(':'); shots.push({ f: +f, file }); }
const h = await openCart(app, { gpu, seed: 1, tag: 'diag' });
try {
  if (env.length) await h.command(`env ${env.join(' ')}`);
  const total = +framesArg;
  const base = await h.now();
  let done = 0;
  while (done < total) {
    const next = Math.min(total, done + 300, ...presses.filter((p) => p.frame > done).map((p) => p.frame + 6), ...shots.filter((s) => s.f > done).map((s) => s.f));
    const mine = presses.filter((p) => p.frame > done && p.frame <= next);
    if (mine.length) await h.timeline(mine.map((p) => ({ ...p, frame: p.frame + base, until: p.until + base })), next + base); else await h.step(next - done);
    done = next;
    const s = await h.state();
    const o = {};
    for (const k of ['round', 'phase', 'turn', 'decisions', 'cpu_moves', 'mode', 'over', 'winner', 'games_done', 'targets', 'cursor', 'help']) o[k] = s[`sunpeaktrail.${k}`];
    console.log(`frame ${done}: ${JSON.stringify(o)} missing ${s['cw.three.missing']}`);
    if (process.env.DIAG_TARGETS) { const n = o.targets; console.log(' px', JSON.stringify(s['sunpeaktrail.target_px'].slice(0, 2 * n)), 'on', JSON.stringify(s['sunpeaktrail.target_on'].slice(0, n)), 'kind', JSON.stringify(s['sunpeaktrail.target_kind'].slice(0, n))); }
    for (const sh of shots.filter((x) => x.f === done)) await h.shot(sh.file);
  }
} catch (e) {
  console.log(String(e).slice(0, 3000));
  try { const ev = await h.events(); console.log(JSON.stringify(ev).slice(-6000)); } catch (e2) { console.log('no events', String(e2)); }
} finally {
  await h.close();
}
