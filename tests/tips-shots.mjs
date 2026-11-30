#!/usr/bin/env node
// tips-shots.mjs: pictures of a game's tooltips (bk_tip.h) through romdev, on GL and WebGPU, for a person to look at.
//
//   node tests/tips-shots.mjs <app> <frames> <out-dir> [--pointer x,y]... [--look] [--gpu gl|webgpu|both] [KEY=VALUE ...]
//
// One frame per shot (scripts/romdev-shot.mjs: one load, one frame step, never a per-frame loop): "pad" (the
// person's cursor where the game puts it), one "hover-<i>" per --pointer (a mouse resting at x,y, shares of the
// canvas: BK_TIP_POINTER) and, with --look, "look" (the close look held on the pad's thing: BK_TIP_LOOK). KEY=VALUE
// pairs go to the game (seats, seed). Writes <out-dir>/<app>-<shot>-<gpu>.png. Run it through the GPU pool.
import { spawnSync } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const args = process.argv.slice(2);
const pos = [], env = [], pointers = [];
let look = false, gpu = 'both';
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--pointer') pointers.push(args[++i]);
  else if (a === '--look') look = true;
  else if (a === '--gpu') gpu = args[++i];
  else if (/^[A-Z_][A-Z0-9_]*=/.test(a)) env.push(a);
  else pos.push(a);
}
const [app, frames, outDir] = pos;
if (!app || !(+frames >= 1) || !outDir) { console.error('usage: tips-shots.mjs <app> <frames> <out-dir> [--pointer x,y]... [--look] [--gpu gl|webgpu|both] [KEY=VALUE ...]'); process.exit(2); }
for (const p of pointers) if (!/^0?\.\d+,0?\.\d+$/.test(p)) { console.error(`--pointer ${p}: x,y as shares of the canvas (0.42,0.6)`); process.exit(2); }
const cart = join(ROOT, 'build/cart-wgpu/carts', `${app}.wasc`);
mkdirSync(outDir, { recursive: true });
const shots = [['pad', []], ...pointers.map((p, i) => [`hover-${i}`, [`BK_TIP_POINTER=${p}`]]), ...(look ? [['look', ['BK_TIP_LOOK=1']]] : [])];
const gpus = gpu === 'both' ? ['gl', 'webgpu'] : [gpu];
let failed = 0;
for (const g of gpus)
  for (const [name, extra] of shots) {
    const out = resolve(outDir, `${app}-${name}-${g}.png`);
    const r = spawnSync('node', [join(ROOT, 'scripts/romdev-shot.mjs'), cart, String(frames), out, ...(g === 'gl' ? ['--gl'] : []), ...env, ...extra],
      { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
    if (r.status !== 0) { failed++; console.error(`FAIL ${name} ${g}\n${r.stdout}${r.stderr}`); }
    else console.log(`ok   ${out}`);
  }
process.exit(failed ? 1 : 0);
