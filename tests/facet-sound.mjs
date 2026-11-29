// Facet's sound through romdev (tests/lib/sound.mjs): the self-playing cart for 2400 frames, recorded with its audio;
// it must play the picks, cursor ticks, confirms, stone clinks, card slides and turn chimes a match makes, nothing
// loud or shrill, and the CONTROL (FACET_TEST_MUTE=1) must be silent. The points and the end are proved over a whole
// match by the facet-sound gate (tests/facet-gates.json).
//
//   node tests/facet-sound.mjs [--gpu gl|webgpu]      (through the GPU lock; out/facet/sound.wav to listen to)
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { ROOT } from './lib/romdev.mjs';
import { soundCheck } from './lib/sound.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'facet-sound', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const gi = process.argv.indexOf('--gpu');
const NAMES = ['move', 'pick', 'back', 'confirm', 'land', 'card', 'turn', 'score', 'end']; // fs_sound (games/facet/src/sound.h)
const failed = await soundCheck({ app: 'facet_auto', game: 'facet', frames: 2400, mute: 'FACET_TEST_MUTE', names: NAMES,
  need: [0, 1, 3, 4, 5, 6], gpu: gi >= 0 ? process.argv[gi + 1] : 'gl' });
process.exit(failed ? 1 : 0);
