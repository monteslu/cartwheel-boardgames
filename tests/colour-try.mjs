// Lighting trials for the colour pass: one game's fixed in-play frame (as tests/colour.mjs takes it), then each
// variant's `set` requests (the engine's debug command) applied on the same frame and measured. Pictures to look at,
// not a gate: many variants in ONE romdev host, so a tuning round is one pool job.
//
//   node tests/colour-try.mjs <spec.json> [--gpu gl|webgpu] [--out out/gate/colour-try]
// spec.json: [{ "game": "ochrerow", "frame": 1800, "variants": { "a": ["set Env ambient_energy 0.8", ...], ... } }]
// Each variant must set every property any variant sets (the variants run one after another on one host).
import { mkdirSync, readFileSync, existsSync, readdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, cartPath, inPairs, ROOT } from './lib/romdev.mjs';
import { measureColour, scenePrefix } from './lib/colour.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'colour-try', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const GPU = opt('--gpu', 'gl');
const OUT = resolve(ROOT, opt('--out', 'out/gate/colour-try'));
mkdirSync(OUT, { recursive: true });
const spec = JSON.parse(readFileSync(resolve(ROOT, argv[0]), 'utf8'));
function seatsFor(game) {
  const dir = join(ROOT, 'games', game, 'src');
  for (const f of readdirSync(dir).filter((f) => f.endsWith('.c'))) {
    const m = /"([A-Z][A-Z0-9_]*_SEATS)"/.exec(readFileSync(join(dir, f), 'utf8'));
    if (m) return `${m[1]}=${game === 'tramontane' ? 'c1,c1' : 'c1,c1,c1,c1'}`;
  }
  return '';
}
let bad = 0;
const lines = await inPairs(spec.map((s) => async () => {
  const out = [];
  let h;
  try {
    const app = existsSync(cartPath(`${s.game}_auto`)) ? `${s.game}_auto` : s.game;
    h = await openCart(app, { gpu: GPU, tag: `ctry-${s.game}` });
    const seats = seatsFor(s.game);
    await h.command(`env BK_NO_HUD=1${seats ? ' ' + seats : ''}${s.env ? ' ' + s.env : ''}`);
    const at = s.frame || 1800;
    if (at > h.frame) await h.step(at - h.frame);
    const measure = async (name) => {
      const png = join(OUT, `${GPU}-${s.game}-${name}.png`);
      await h.shot(png);
      const m = measureColour(readImage(png));
      out.push(`${s.game.padEnd(14)} ${name.padEnd(10)} L ${m.lightness.toFixed(3)} S ${m.saturation.toFixed(3)} spread ${m.spread.toFixed(3)}`);
    };
    await measure('base');
    const pre = await scenePrefix(h);
    for (const [name, reqs] of Object.entries(s.variants || {})) {
      for (const r of reqs) await h.command(r.replace(/^set /, `set ${pre}`), 2);
      await h.step(2);
      await measure(name);
    }
  } catch (e) {
    bad++;
    out.push(`FAIL ${s.game}: ${e.message}`);
  } finally {
    if (h) await h.close();
  }
  return out;
}), 2);
for (const l of lines.flat()) console.log(l);
process.exit(bad ? 1 : 0);
