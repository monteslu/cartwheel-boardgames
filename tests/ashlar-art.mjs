// Ashlar's frames for the launcher art (games/ashlar/tools/make-art.sh composes them), through romdev on the dual cart
// at 1920 x 1080 (the key art at 3840 x 2160), one session per picture, stepped in ranges until the game reaches the
// moment (the load runs on the real clock, as a player's host does, so the moments are found by state, not by frame):
//   play-1  three CPU city-states in age II, cities and wonders growing, the HUD up
//   play-2  four city-states late in age III (the README's picture)
//   play-3  a person's pick: the lifted hand, the cursor on a card, the band at the foot saying what it does and costs
//   play-4  a person choosing what to do with the card: build, raise a stage or sell, the ghost of the choice
//   play-5  the final count
//   key-0   four city-states late in age III, no HUD (cover, background, title, icon)
//
//   node tests/ashlar-art.mjs [gl|webgpu]      pictures in out/art/ashlar
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ashlar-art', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const gpu = process.argv[2] || 'gl';
const OUT = join(ROOT, 'out/art/ashlar');
mkdirSync(OUT, { recursive: true });

async function open(app, env, width = 1920, height = 1080) {
  const h = await openCart(app, { gpu, seed: null, tag: `art-${app}`, load: { preferredSize: { width, height } } });
  await h.command(`env ${env}`);
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('as.')) o[k.slice(3)] = v; return o; };
  const until = async (ok, limit = 60000) => {
    for (let n = 0; n < limit; n += 20) { const s = await st(); if (ok(s)) return s; await h.step(20); }
    throw new Error(`${app}: the moment never came`);
  };
  const tap = async (b, after = 30) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons: [b], until: at + 5 }], at + after); };
  return { h, st, until, tap };
}
const shot = async (h, name) => { await h.shot(join(OUT, `${name}.png`)); console.log(`${name}: frame ${h.frame}`); };

{
  const { h, until } = await open('ashlar_auto', 'ASHLAR_SEED=5 ASHLAR_ONE_MATCH=1 ASHLAR_PAUSE_AT=2:3');
  await until((s) => s.age === 2 && s.pick >= 3 && !s.banner);
  await h.step(60);
  await shot(h, 'play-1');
  await h.close();
}
{
  const { h, until } = await open('ashlar_auto', 'ASHLAR_SEED=9 ASHLAR_SEATS=c1,c2,c0,c1 ASHLAR_ONE_MATCH=1 ASHLAR_PAUSE_AT=3:4');
  await until((s) => s.age === 3 && s.pick >= 4 && !s.banner);
  await h.step(60);
  await shot(h, 'play-2');
  await h.close();
}
{
  const { h, st, until, tap } = await open('ashlar', 'ASHLAR_SEATS=p,c1,c1,c2 ASHLAR_SEED=12 ASHLAR_FAST=1');
  await until((s) => s.help === 1);
  await tap('south');
  /* play on to age II, taking what the cursor offers, then stop on a pick */
  for (let n = 0; n < 400; n++) {
    const s = await st();
    if (s.age === 2 && s.pick === 2 && s.turn === 0 && s.phase === 3) break;
    if (s.turn === 0 && (s.phase === 3 || s.phase === 4)) await tap('south', 40);
    else await h.step(30);
  }
  await until((s) => !s.banner);
  await tap('right', 60);
  await shot(h, 'play-3');
  await tap('south', 70);
  await shot(h, 'play-4');
  await h.close();
}
{
  const { h, until } = await open('ashlar_auto', 'ASHLAR_SEED=5 ASHLAR_ONE_MATCH=1');
  await until((s) => s.games_done === 1);
  await until((s) => !s.banner);
  await h.step(60);
  await shot(h, 'play-5');
  await h.close();
}
{
  const { h, until } = await open('ashlar_auto', 'ASHLAR_SEED=9 ASHLAR_SEATS=c1,c2,c0,c1 ASHLAR_ONE_MATCH=1 ASHLAR_PAUSE_AT=3:4 BK_NO_HUD=1', 3840, 2160);
  await until((s) => s.age === 3 && s.pick >= 4 && !s.banner);
  await h.step(60);
  await shot(h, 'key-0');
  await h.close();
}
