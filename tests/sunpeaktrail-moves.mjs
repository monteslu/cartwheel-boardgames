// Gate entry for tests/sunpeaktrail-play.mjs --part title,moves (a gate's "script" names a file and takes no arguments of
// its own; the gate runner adds --gpu webgpu for the WebGPU axis, passed through here).
//
//   node tests/sunpeaktrail-moves.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const play = join(dirname(fileURLToPath(import.meta.url)), 'sunpeaktrail-play.mjs');
const r = spawnSync(process.execPath, [play, '--part', 'title,moves', ...process.argv.slice(2)], { stdio: 'inherit' });
process.exit(r.status ?? 1);
