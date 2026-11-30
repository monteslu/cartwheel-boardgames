// Worsted: pictures of the table at a few moments, through romdev, for looking at (layout, legibility, the art).
//
//   node tests/worsted-shots.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/worsted-shots]
//
// 1 a person's first turn (the lit spaces, the cursor, a ghost, the hand); 2 four CPUs a while into the canal era;
// 3 the same game deep into the railway era.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'worsted-shots', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/worsted-shots');
mkdirSync(OUT, { recursive: true });
for (const gpu of gpusArg(process.argv)) {
  {
    const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}-shot-person` });
    await h.command('env WORSTED_SEATS=p,c1,c2 WORSTED_SEED=4 WORSTED_HELP=0');
    await h.step(140);
    await h.shot(join(OUT, `${gpu}-1-person.png`));
    const at = await h.now();
    await h.timeline([{ frame: at + 2, buttons: ['right'], until: at + 5 }, { frame: at + 12, buttons: ['down'], until: at + 15 }], at + 30);
    await h.shot(join(OUT, `${gpu}-1b-person-cursor.png`));
    await h.close();
  }
  {
    const h = await openCart('worsted', { gpu, seed: 1, tag: `${gpu}-shot-cpu` });
    await h.command('env WORSTED_SEATS=c1,c2,c0,c1 WORSTED_SEED=9 WORSTED_FAST=1');
    await h.step(260);
    await h.shot(join(OUT, `${gpu}-2-canal.png`));
    await h.step(420);
    await h.shot(join(OUT, `${gpu}-3-rail.png`));
    await h.close();
  }
}
console.log('worsted shots done');
