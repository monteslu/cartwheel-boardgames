// Cinder Run's frames for the launcher art (games/cinderrun/tools/make-art.sh composes them), through romdev on the dual
// cart at 1920 x 1080, one session per picture set, frames stepped in ranges:
//   play-1  four CPU crews mid-race, the HUD up
//   play-2  a person choosing the way: the three marks, the see-through car where the way under the cursor ends, the
//           words saying what it does
//   play-3  a car going up: the blast swelling, the HUD up
//   play-4  the road falling away behind the race
//   play-5  the race over: the results
//   key-1   a blast with no HUD (cover, icon); key-2 the pack mid-race with no HUD (background, title)
//
//   node tests/cinderrun-art.mjs [gl|webgpu]      pictures in out/art/cinderrun
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { seq, stepTo, tapPlan, waitUntil } from './lib/ranges.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-art', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const gpu = process.argv[2] || 'gl';
const OUT = join(ROOT, 'out/art/cinderrun');
mkdirSync(OUT, { recursive: true });
const size = { preferredSize: { width: 1920, height: 1080 } };

async function open(app, env) {
  const h = await openCart(app, { gpu, seed: null, tag: `art-${app}`, load: size });
  await h.command(`env ${env}`);
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('cr.')) o[k.slice(3)] = v; return o; };
  /* one step that stops (on a 6-frame beat) once a field grows */
  const until = async (field, limit = 30000) => {
    const base = (await st())[field];
    return !!(await stepTo(h, limit, { stopWhen: { field: `cr.${field}`, atLeast: base + 1, every: 6 } })).stopped;
  };
  return { h, st, until };
}
const shot = async (h, name) => { await h.shot(join(OUT, `${name}.png`)); console.log(`${name}: frame ${(await h.state())['cw.frame']}`); };

{ /* play-1: four crews mid-race */
  const { h } = await open('cinderrun_auto', 'CINDERRUN_SEATS=c1,c2,c0,c1 CINDERRUN_SEED=3');
  await h.step(2950);
  await shot(h, 'play-1');
  await h.close();
}
{ /* play-2: a person (the third crew, after two CPUs have driven) choosing the way */
  const { h } = await open('cinderrun', 'CINDERRUN_SEATS=c1,c2,p CINDERRUN_SEED=9 CINDERRUN_FAST=1 CINDERRUN_IDLE=0');
  await h.step(90);
  await seq(h, tapPlan([[2, 'south']], 12)); /* the how-to card */
  await waitUntil(h, { fields: ['cr.busy', 'cr.turn', 'cr.phase'], test: "(f) => !f['cr.busy'] && f['cr.turn'] === 2 && f['cr.phase'] === 2", every: 20, maxFrames: 6000 });
  /* the die, the car, the way (off the suggestion) */
  await seq(h, tapPlan([[2, 'south'], [14, 'south'], [26, 'right']], 56));
  await shot(h, 'play-2');
  await h.close();
}
{ /* play-3 and key-1: a blast */
  const { h, until } = await open('cinderrun_auto', 'CINDERRUN_SEATS=c1,c2,c0,c1 CINDERRUN_SEED=3');
  await until('explosions');
  await h.step(16);
  await shot(h, 'play-3');
  await h.close();
  const k = await open('cinderrun_auto', 'CINDERRUN_SEATS=c1,c2,c0,c1 CINDERRUN_SEED=3 BK_NO_HUD=1');
  await k.until('explosions');
  await k.h.step(16);
  await shot(k.h, 'key-1');
  await k.h.close();
}
{ /* play-4: the road falls away */
  const { h, until } = await open('cinderrun_auto', 'CINDERRUN_SEATS=c2,c1,c0 CINDERRUN_SEED=6');
  await until('shown_scrolls');
  await h.step(30);
  await shot(h, 'play-4');
  await h.close();
}
{ /* key-2: the pack mid-race, no HUD */
  const { h } = await open('cinderrun_auto', 'CINDERRUN_SEATS=c1,c2,c0,c1 CINDERRUN_SEED=3 BK_NO_HUD=1');
  await h.step(2950);
  await shot(h, 'key-2');
  await h.close();
}
{ /* play-5: the results */
  const { h } = await open('cinderrun_auto', 'CINDERRUN_SEATS=c2,c0 CINDERRUN_SEED=4');
  await h.step(300);
  await waitUntil(h, { fields: ['cr.over', 'cr.busy'], test: "(f) => f['cr.over'] && !f['cr.busy']", every: 300, maxFrames: 20000 });
  await h.step(200);
  await shot(h, 'play-5');
  await h.close();
}
