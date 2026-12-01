// Lampline: a quick look through romdev while the game is made (pictures in out/lampline-look): a person and a CPU
// on a map, the opening, a few confirms, the setup card (and with --map, that map picked on it with the pad), four CPU
// companies mid-game on that map, and the self-playing cart mid-game.
//   node tests/lampline-look.mjs [--gpu gl|webgpu] [--map N] [--no-auto]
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
    if (mi >= 0) {
      /* the pad walks the cursor from Begin to this map's tile (the map tiles are the first targets, in map order) and
       * picks it: the tile shows chosen and the board behind the card turns to the map */
      const want = Number(MAP);
      for (let k = 0; k < 12; k++) {
        const st = await su.state(), cur = st['lampline.cursor'], px = st['lampline.target_px'];
        if (cur === want) break;
        const dx = px[want * 2] - px[cur * 2], dy = px[want * 2 + 1] - px[cur * 2 + 1];
        const b = Math.abs(dy) > Math.abs(dx) ? (dy < 0 ? 'up' : 'down') : dx < 0 ? 'left' : 'right';
        const at = await su.now();
        await su.timeline([tap(at + 4, b)], at + 20);
      }
      const at = await su.now();
      await su.timeline([tap(at + 4, 'south')], at + 60);
      await su.shot(join(OUT, `${gpu}-0-setup-map${MAP}.png`));
      const st = await su.state();
      console.log(`setup: cursor ${st['lampline.cursor']} (want ${want}), ${st['lampline.targets']} targets`);
    }
  } finally {
    await su.close();
  }
  if (mi >= 0) { /* four CPU companies on the map: early, mid-game and late */
    const f = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-four` });
    try {
      await f.command(`env LAMPLINE_SEATS=c1,c2,c0,c1 LAMPLINE_MAP=${MAP} LAMPLINE_SEED=7 LAMPLINE_FAST=1`);
      for (const at of [1500, 3000, 4500]) {
        await f.step(at - f.frame);
        await f.shot(join(OUT, `${gpu}-5-four-map${MAP}-f${at}.png`));
        const s = await f.state();
        console.log(`four: frame ${at} map ${s['lampline.map']} turns ${s['lampline.turns']} routes ${s['lampline.routes']} trains ${s['lampline.trains']} over ${s['lampline.over']} missing ${s['cw.three.missing']}`);
      }
    } finally {
      await f.close();
    }
  }
  if (argv.includes('--no-auto')) continue;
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
