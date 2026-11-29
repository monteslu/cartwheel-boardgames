// Gate entry for tests/water-flash.mjs lanternharbor (a gate's "script" names a file and takes no arguments of its own; the gate
// runner adds --gpu webgpu for the WebGPU axis, passed through here).
//
//   node tests/lanternharbor-flash.mjs [--gpu gl|webgpu|gl,webgpu]
import { spawnSync } from 'node:child_process';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const flash = join(dirname(fileURLToPath(import.meta.url)), 'water-flash.mjs');
const r = spawnSync(process.execPath, [flash, 'lanternharbor', ...process.argv.slice(2)], { stdio: 'inherit' });
process.exit(r.status ?? 1);
