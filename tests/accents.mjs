// Seeded CPU matches in ranges. Compare the same frames with drawing disabled.
// node tests/accents.mjs facet cinderrun   (GPU=gl, LIMIT=1200, STRIDE=18)
import { mkdirSync } from 'node:fs';
import { stepTo } from './lib/ranges.mjs';
import { openCart } from './lib/romdev.mjs';
import { readImage, diffImages } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const games = process.argv.slice(2);
if (!games.length) throw new Error('supply one or more games from scripts/games.sh release');
const gpu = process.env.GPU || 'webgpu';
const dir = 'out/gate/accents/' + gpu;
mkdirSync(dir, { recursive: true });
const limit = Number(process.env.LIMIT || 1200), stride = Number(process.env.STRIDE || 18);
if (!Number.isInteger(limit) || !Number.isInteger(stride) || stride < 1 || limit < 2) throw new Error('invalid limit or stride');

async function capture(game, controlFrame) {
  const load = controlFrame ? { firstCommand: 'env BK_NO_ACCENTS=1' } : {};
  const h = await openCart(game + '_auto', { gpu, load });
  try {
    const stop = controlFrame || limit;
    const result = await stepTo(h, stop - h.frame, {
      fields: ['bk.accents'],
      stopWhen: { field: 'bk.accents', atLeast: 1, every: stride }
    });
    const n = Number(result.fields['bk.accents']);
    if (!Number.isFinite(n)) throw new Error('missing bk.accents');
    if (controlFrame && n) throw new Error('control still drawing');
    if (!controlFrame && !n) throw new Error('no accents through frame ' + stop);
    const frame = h.frame + result.framesRun;
    const path = dir + '/' + game + (controlFrame ? '-off' : '');
    await h.shot(path + '.png');
    await h.step(game === 'cinderrun' ? 7 : 10);
    await h.shot(path + '-later.png');
    return { frame, path };
  } finally {
    await h.close();
  }
}

for (const game of games) {
  try {
    const on = await capture(game);
    const off = await capture(game, on.frame);
    const changes = ['.png', '-later.png'].map(suffix => {
      const a = readImage(on.path + suffix), b = readImage(off.path + suffix);
      const d = diffImages(a, b);
      if (!d.comparable) throw new Error(d.reason);
      return Math.round(d.gt16 * d.pixels);
    });
    console.log(game, on.frame, 'changed pixels', changes);
    if (!changes.some(n => n > 10)) throw new Error('no visible difference from control');
  } catch (e) {
    console.error(game, e.message);
    process.exitCode = 1;
  }
}
