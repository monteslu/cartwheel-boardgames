// Sunpeak Trail's map meshes headless (games/sunpeaktrail/tests/test_meshes.c, no GPU): every route built from the
// Blender models as the game builds it, its triangles, nothing floating, the explorer in its seat's colour, the glowing
// bits unlit; with the control that must fail (every piece lifted a little floats).
//
//   node tests/sunpeaktrail-meshes.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['sunpeaktrail_test_meshes'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) { console.error(`FAIL build\n${b.stdout}${b.stderr}`); process.exit(1); }
const r = spawnSync(join(ROOT, 'build/native/games/sunpeaktrail/sunpeaktrail_test_meshes'),
  [join(ROOT, 'games/sunpeaktrail/assets/models/sunpeaktrail.glb')], { encoding: 'utf8', timeout: 300000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
process.stdout.write(out);
const controls = (out.match(/^ok +CONTROL/gm) || []).length;
if (r.status !== 0 || controls < 4) { console.error(`FAIL sunpeaktrail meshes (exit ${r.status}, ${controls} controls caught)`); process.exit(1); }
