// Cupola's sound through romdev (tests/lib/sound.mjs): the self-playing cart for 1500 frames, recorded with its audio;
// it must play the cursor ticks, picks, confirms, builders landing, levels settling, turn bells, a climb and the win,
// nothing loud or shrill, and the CONTROL (CUPOLA_TEST_MUTE=1) must be silent. The cupola-sound gate
// (tests/cupola-gates.json) proves every kind a whole match plays on every host.
//
//   node tests/cupola-sound.mjs [--gpu gl|webgpu]      (through the GPU lock; out/cupola/sound.wav to listen to)
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { ROOT } from './lib/romdev.mjs';
import { soundCheck } from './lib/sound.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cupola-sound', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const gi = process.argv.indexOf('--gpu');
const NAMES = ['move', 'pick', 'back', 'confirm', 'step', 'level', 'dome', 'turn', 'climb', 'end']; // cs_sound (games/cupola/src/sound.h)
const failed = await soundCheck({ app: 'cupola_auto', game: 'cu', out: 'cupola', frames: 1500, mute: 'CUPOLA_TEST_MUTE', names: NAMES,
  need: [0, 1, 3, 4, 5, 7, 8, 9], gpu: gi >= 0 ? process.argv[gi + 1] : 'gl' });
process.exit(failed ? 1 : 0);
