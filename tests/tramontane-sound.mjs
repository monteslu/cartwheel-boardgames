// Tramontane's sound through romdev (tests/lib/sound.mjs): the self-playing cart for 2400 frames, recorded with its audio;
// it must play the cursor ticks, picks, confirms, sailing, ships landing, wind cards changing hands, the turn bell,
// nothing loud or shrill, and the CONTROL (TRAMONTANE_TEST_MUTE=1) must be silent. The tramontane-sound gate
// (tests/tramontane-gates.json) proves every kind a whole match plays on every host.
//
//   node tests/tramontane-sound.mjs [--gpu gl|webgpu]      (through the GPU lock; out/tramontane/sound.wav to listen to)
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { ROOT } from './lib/romdev.mjs';
import { soundCheck } from './lib/sound.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'tramontane-sound', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const gi = process.argv.indexOf('--gpu');
const NAMES = ['move', 'pick', 'back', 'confirm', 'sail', 'land', 'capture', 'card', 'turn', 'end']; // ts_sound (games/tramontane/src/sound.h)
const failed = await soundCheck({ app: 'tramontane_auto', game: 'game', out: 'tramontane', frames: 2400, mute: 'TRAMONTANE_TEST_MUTE', names: NAMES,
  need: [0, 1, 3, 4, 5, 7, 8], gpu: gi >= 0 ? process.argv[gi + 1] : 'gl' });
process.exit(failed ? 1 : 0);
