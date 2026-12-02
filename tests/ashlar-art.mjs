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
// In ranges: a wait for a moment is one input({op:'policy'}) looking every 20 frames (tests/lib/look.mjs), the person's
// picks up to age II one policy bot (tests/lib/bot.mjs), a press with its look one request.
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';
import { PAD_SRC, runBot } from './lib/bot.mjs';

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
  const d = await looker(h, ['as.'], { strip: 'as.' });
  /* cond: a self-contained function of the state (it runs in romdev) */
  const until = async (cond, limit = 60000) => {
    const s = await d.until(cond, { every: 20, limit });
    if (!new Function(`return (${cond});`)()(s)) throw new Error(`${app}: the moment never came`);
    return s;
  };
  /* the old tap: the button at +2 for 3 frames, the run to +after */
  const tap = (b, after = 30) => d.press(b, after - 2, 2);
  return { h, d, until, tap };
}
const shot = async ({ h, d }, name) => { await h.shot(join(OUT, `${name}.png`)); console.log(`${name}: frame ${d.F['cw.frame']}`); };

/* the person's picks to age II (taking what the cursor offers), stopping on a pick: a bot in romdev, 400 looks at most */
const PICKS_SRC = `${PAD_SRC}
function* main(A, f) {
  let F = f;
  const st = () => { const o = {}; for (const k in F) if (k.startsWith('as.')) o[k.slice(3)] = F[k]; return o; };
  for (let n = 0; n < 400; n++) {
    const s = st();
    if (s.age === 2 && s.pick === 2 && s.turn === 0 && s.phase === 3) break;
    if (s.turn === 0 && (s.phase === 3 || s.phase === 4)) F = yield { steps: pressSteps('south', 40) };
    else F = yield { steps: [{ frames: 30 }] };
  }
}`;

{
  const o = await open('ashlar_auto', 'ASHLAR_SEED=5 ASHLAR_ONE_MATCH=1 ASHLAR_PAUSE_AT=2:3');
  await o.until('(s) => s.age === 2 && s.pick >= 3 && !s.banner');
  await o.d.step(60);
  await shot(o, 'play-1');
  await o.h.close();
}
{
  const o = await open('ashlar_auto', 'ASHLAR_SEED=9 ASHLAR_SEATS=c1,c2,c0,c1 ASHLAR_ONE_MATCH=1 ASHLAR_PAUSE_AT=3:4');
  await o.until('(s) => s.age === 3 && s.pick >= 4 && !s.banner');
  await o.d.step(60);
  await shot(o, 'play-2');
  await o.h.close();
}
{
  const o = await open('ashlar', 'ASHLAR_SEATS=p,c1,c1,c2 ASHLAR_SEED=12 ASHLAR_FAST=1');
  await o.until('(s) => s.help === 1');
  await o.tap('south');
  await runBot(o.h, { src: PICKS_SRC, fields: o.d.names, maxFrames: 400 * 40 });
  await o.until('(s) => !s.banner');
  await o.tap('right', 60);
  await shot(o, 'play-3');
  await o.tap('south', 70);
  await shot(o, 'play-4');
  await o.h.close();
}
{
  const o = await open('ashlar_auto', 'ASHLAR_SEED=5 ASHLAR_ONE_MATCH=1');
  await o.until('(s) => s.games_done === 1');
  await o.until('(s) => !s.banner');
  await o.d.step(60);
  await shot(o, 'play-5');
  await o.h.close();
}
{
  const o = await open('ashlar_auto', 'ASHLAR_SEED=9 ASHLAR_SEATS=c1,c2,c0,c1 ASHLAR_ONE_MATCH=1 ASHLAR_PAUSE_AT=3:4 BK_NO_HUD=1', 3840, 2160);
  await o.until('(s) => s.age === 3 && s.pick >= 4 && !s.banner');
  await o.d.step(60);
  await shot(o, 'key-0');
  await o.h.close();
}
