// Cinder Run frames through romdev: one cart, its test switches, pictures at the frames given, in one session (frames
// stepped in ranges, never a call a frame). For looking at the table while working and for the art script.
//
//   node tests/cinderrun-shots.mjs [--app cinderrun_auto] [--gpu gl|webgpu] [--at 300,900,1500] [--out out/cinderrun-shots]
//        [--tag name] [KEY=VALUE ...]   (test switches, e.g. CINDERRUN_SEATS=c1,c2 CINDERRUN_SEED=4 BK_NO_HUD=1)
// Prints the cr.* debug fields at each picture.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cinderrun-shots', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const app = opt('--app', 'cinderrun_auto'), gpu = opt('--gpu', 'gl'), tag = opt('--tag', gpu);
const at = opt('--at', '300,900').split(',').map(Number);
const OUT = resolve(ROOT, opt('--out', 'out/cinderrun-shots'));
const env = argv.filter((a) => /^[A-Z_][A-Z0-9_]*=/.test(a));
mkdirSync(OUT, { recursive: true });
const h = await openCart(app, { gpu, seed: null, tag: `shots-${tag}`, load: { preferredSize: { width: 1920, height: 1080 } } });
try {
  if (env.length) await h.command(`env ${env.join(' ')}`);
  for (const f of at) {
    if (f > h.frame) await h.step(f - h.frame);
    const file = join(OUT, `${tag}-${String(f).padStart(5, '0')}.png`);
    await h.shot(file);
    const s = await h.state();
    const o = {};
    for (const [k, v] of Object.entries(s)) if (k.startsWith('cr.') && !/target_px|target_kind/.test(k)) o[k.slice(3)] = v;
    console.log(`${file}: ${JSON.stringify(o)}`);
  }
} finally {
  await h.close();
}
