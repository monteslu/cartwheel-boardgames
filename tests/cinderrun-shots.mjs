// Cinder Run frames through romdev: one cart, its test switches, pictures at the frames given, in one session (frames
// stepped in ranges, never a call a frame). For looking at the table while working and for the art script.
//
//   node tests/cinderrun-shots.mjs [--app cinderrun_auto] [--gpu gl|webgpu] [--at 300,900,1500] [--out out/cinderrun-shots]
//        [--tag name] [--event field --after 4,14,40] [KEY=VALUE ...]   (test switches, e.g. CINDERRUN_SEATS=c1,c2 CINDERRUN_SEED=4 BK_NO_HUD=1)
// --event cr.explosions: after the --at pictures, step on in short ranges until that field grows, then take pictures
// that many frames after it (a blast, a ram: the moments the art wants).
// Prints the cr.* debug fields at each picture.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { stepTo } from './lib/ranges.mjs';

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
  const ev = opt('--event', null);
  if (ev) {
    const after = opt('--after', '4,14,40').split(',').map(Number);
    const base = (await h.state())[ev];
    /* one step that stops (on a 6-frame beat) once the field grows */
    const r = await stepTo(h, 3000 * 6, { stopWhen: { field: ev, atLeast: base + 1, every: 6 } });
    const f0 = h.frame + r.framesRun;
    let frame = f0;
    for (const a of after) {
      if (f0 + a > frame) { await h.step(f0 + a - frame); frame = f0 + a; }
      const file = join(OUT, `${tag}-event-${String(frame).padStart(5, '0')}.png`);
      await h.shot(file);
      console.log(file);
    }
  }
} finally {
  await h.close();
}
