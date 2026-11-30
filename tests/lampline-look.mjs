// Lampline: a quick look through romdev while the game is made (pictures in out/lampline-look): a person and a CPU
// on a map, the opening, a few confirms, and the self-playing cart mid-game.
//   node tests/lampline-look.mjs [--gpu gl|webgpu] [--map N]
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const OUT = resolve(ROOT, 'out/lampline-look');
mkdirSync(OUT, { recursive: true });
const mi = argv.indexOf('--map'), MAP = mi >= 0 ? argv[mi + 1] : '0';
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
for (const gpu of gpusArg(process.argv)) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-look` });
  const g = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('lampline.') || k.startsWith('cw.three')) o[k.slice(k.indexOf('.') + 1)] = v; return o; };
  try {
    await h.command(`env LAMPLINE_SEATS=p:c1:c1 LAMPLINE_MAP=${MAP} LAMPLINE_SEED=7`);
    await h.step(150);
    await h.shot(join(OUT, `${gpu}-1-help.png`));
    let at = await h.now();
    await h.timeline([tap(at + 5, 'south')], at + 60);
    await h.shot(join(OUT, `${gpu}-2-keep.png`));
    console.log(JSON.stringify(await g()).slice(0, 600));
    at = await h.now();
    const presses = [];
    for (let i = 0; i < 30; i++) presses.push(tap(at + 10 + i * 60, 'south'));
    await h.timeline(presses, at + 1900);
    await h.shot(join(OUT, `${gpu}-3-play.png`));
    const s = await g();
    console.log(`decisions ${s.decisions} cpu ${s.cpu_moves} turns ${s.turns} missing ${s['three.missing']} score ${s.score}`);
  } finally {
    await h.close();
  }
  const su = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-setup` });
  try {
    await su.command('env LAMPLINE_SEATS=p LAMPLINE_SEED=3');
    await su.step(120);
    await su.shot(join(OUT, `${gpu}-0-setup.png`));
  } finally {
    await su.close();
  }
  const a = await openCart('lampline_auto', { gpu, seed: 1, tag: `${gpu}-auto` });
  try {
    await a.step(3000);
    await a.shot(join(OUT, `${gpu}-4-auto.png`));
    const s = await a.state();
    console.log(`auto: turns ${s['lampline.turns']} decisions ${s['lampline.decisions']} done ${s['lampline.done_once']}`);
  } finally {
    await a.close();
  }
}
