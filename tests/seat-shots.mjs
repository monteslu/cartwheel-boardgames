// Seat-count pictures: each game at two, three and four seats (CPU seats only) at the table camera, on GL and WebGPU,
// for checking that the seats present take the room the missing seats' tableaus would have used (bk_seat_areas).
// One host at a time, frames stepped in ranges, never a call a frame.
//
//   node tests/seat-shots.mjs [--games smalti,facet] [--gpu gl,webgpu] [--seats 2,3,4] [--at 1800] [--out out/seat-shots]
//        [--tag before] [--person] [--grow] [KEY=VALUE ...]
// --person seats a person in the first seat (the rest CPUs): with one person playing, their tableau should be the biggest.
// --grow checks the sizes (with --seats 2,3,4): the smallest seat's tableau at three seats at least 1.1 times its size at
// four, and at two seats bigger than at three. The size is bk.seat_share (each tableau's share of the screen, its
// square root) where a game publishes it, else bk.seat_scale (the content scale).
// BG_CART_DIR picks another build's carts (a before-and-after pair). Prints the bk.seat_* debug fields where a game
// publishes them. Writes <out>/<tag>/<game>-<gpu>-<n>p.png.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'seat-shots', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
// each game's seat switch (bk_title test_env) and its fewest seats
const SWITCH = { northlightfair: 'NF_SEATS', crokinole: 'CRK_SEATS' };
const MIN_SEATS = { ashlar: 2 };
const all = readFileSync(join(ROOT, 'games.txt'), 'utf8').split('\n').map((l) => l.replace(/#.*/, '').trim()).filter(Boolean)
  .filter((l) => !/\bdev\b/.test(l)).map((l) => l.split(/\s+/)[0]).filter((g) => g !== 'mandible' && g !== 'tramontane');
const games = opt('--games', null) ? opt('--games').split(',') : all;
const gpus = opt('--gpu', 'gl,webgpu').split(',');
const seats = opt('--seats', '2,3,4').split(',').map(Number);
const at = +opt('--at', '1800');
const person = argv.includes('--person');
const OUT = resolve(ROOT, opt('--out', 'out/seat-shots'), opt('--tag', 'now'));
const extra = argv.filter((a) => /^[A-Z_][A-Z0-9_]*=/.test(a));
const grow = argv.includes('--grow');
const sizes = {}; /* game/gpu -> seats -> the smallest seat's size */
const smallest = (o, n) => {
  const pick = (v) => (Array.isArray(v) ? v.slice(0, n) : [v]).filter((x) => x > 0);
  const share = o['bk.seat_share'] !== undefined ? pick(o['bk.seat_share']).map(Math.sqrt) : null;
  const v = share && share.length ? share : pick(o['bk.seat_scale']);
  return v.length ? Math.min(...v) : NaN;
};
mkdirSync(OUT, { recursive: true });
let bad = 0;
for (const g of games) for (const gpu of gpus) for (const n of seats) {
  if (n < (MIN_SEATS[g] || 2)) continue;
  const sw = SWITCH[g] || `${g.toUpperCase()}_SEATS`;
  const file = join(OUT, `${g}-${gpu}-${n}p${person ? '-person' : ''}.png`);
  let h;
  try {
    h = await openCart(g, { gpu, seed: null, tag: `seat-${g}-${gpu}-${n}`, load: { preferredSize: { width: 1920, height: 1080 } } });
    await h.command(`env ${sw}=${Array(n).fill('c0').map((c, i) => (person && i === 0 ? 'p' : c)).join(':')} ${g.toUpperCase()}_SEED=7 ${extra.join(' ')}`.trim());
    await h.step(at - h.frame);
    await h.shot(file);
    const s = await h.state();
    const o = {};
    for (const [k, v] of Object.entries(s)) if (k.startsWith('bk.seat')) o[k] = v;
    console.log(`${file}: ${JSON.stringify(o)}`);
    (sizes[`${g} ${gpu}`] ||= {})[n] = smallest(o, n);
  } catch (e) {
    bad++;
    console.error(`${g} ${gpu} ${n}p: ${e.message}`);
  } finally {
    if (h) await h.close();
  }
}
if (grow)
  for (const [k, z] of Object.entries(sizes)) {
    const r3 = z[3] / z[4], r2 = z[2] / z[3];
    const ok = r3 >= 1.1 && r2 > 1;
    if (!ok) bad++;
    console.log(`${ok ? 'PASS' : 'FAIL'} grow ${k}: smallest seat at 4/3/2 seats ${[4, 3, 2].map((n) => (z[n] ?? NaN).toFixed(3)).join(' / ')}; three over four ${r3.toFixed(3)} (>= 1.1), two over three ${r2.toFixed(3)} (> 1)`);
  }
process.exit(bad ? 1 : 0);
