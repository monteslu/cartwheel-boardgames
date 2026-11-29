// Smokestack: a match ends, the next one starts and play goes on, under AddressSanitizer. The self-playing cart restarts
// a match 300 ticks after one ends; the state the frame read before that restart must not be read after it (the old
// code kept a pointer into the freed match and read through it on the restart tick).
//
//   node tests/smokestack-restart.mjs [--frames N] [--build-only | --run-only]
//
// Builds smokestack_auto natively with -fsanitize=address into build/asan-smokestack (and the control into
// build/asan-smokestack-control) and runs each headless for N frames (default 2600: a whole match, its restart and
// several hundred ticks of the next). Passes when the run exits 0, logs two match starts and AddressSanitizer reports
// nothing. CONTROL that must fail: the same cart built with SMOKESTACK_CONTROL_STALE_STATE, which reads the state
// before the restart as the old code did: AddressSanitizer must report a heap-use-after-free.
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const fi = argv.indexOf('--frames');
const FRAMES = fi >= 0 ? +argv[fi + 1] : 2600;
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

function build(dir, extra) {
  const sdk = join(ROOT, 'deps/cartwheel-sdk/linux-x64');
  const flags = `-fsanitize=address -fno-omit-frame-pointer${extra ? ` ${extra}` : ''}`;
  const c = spawnSync('cmake', ['-S', ROOT, '-B', dir, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=RelWithDebInfo', `-DCMAKE_C_FLAGS=${flags}`,
    '-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address', `-Dcartwheel_DIR=${join(sdk, 'lib/cmake/cartwheel')}`, `-DCW_CWPACK=${join(sdk, 'bin/cwpack')}`], { encoding: 'utf8' });
  if (c.status !== 0) throw new Error(`cmake ${dir}\n${c.stdout}${c.stderr}`);
  const n = spawnSync('ninja', ['-C', dir, 'smokestack_auto'], { encoding: 'utf8' });
  if (n.status !== 0) throw new Error(`ninja ${dir}\n${n.stdout}${n.stderr}`);
  return join(dir, 'games/smokestack/smokestack_auto');
}

// the runs need the GPU: inside the GPU lock (headless), the builds outside it
const FIX = join(ROOT, 'build/asan-smokestack'), CTL = join(ROOT, 'build/asan-smokestack-control');
if (!argv.includes('--run-only')) {
  build(FIX, '');
  build(CTL, '-DSMOKESTACK_CONTROL_STALE_STATE=1');
}
if (argv.includes('--build-only')) process.exit(0);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'smokestack-restart', process.execPath, ...process.argv.slice(1), '--run-only'],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
function run(exe) {
  if (!existsSync(exe)) throw new Error(`no ${exe} (run without --run-only to build it)`);
  const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000, maxBuffer: 1 << 26,
    env: { ...process.env, CW_FRAMES: String(FRAMES), SDL_VIDEODRIVER: 'offscreen', SDL_AUDIODRIVER: 'dummy', ASAN_OPTIONS: 'detect_leaks=0' } });
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  return { status: r.status, out, starts: (out.match(/smokestack: match \d+ begins/g) || []).length, asan: /AddressSanitizer/.test(out) };
}
const f = run(join(FIX, 'games/smokestack/smokestack_auto'));
if (f.asan) console.log(f.out.split('\n').filter((l) => /AddressSanitizer|SUMMARY|main\.c/.test(l)).slice(0, 6).join('\n'));
check(f.status === 0 && !f.asan && f.starts >= 2,
  `smokestack_auto under AddressSanitizer: ${FRAMES} frames, ${f.starts} match starts, exit ${f.status}, ${f.asan ? 'AddressSanitizer REPORTED an error' : 'no AddressSanitizer report'}`);
const c = run(join(CTL, 'games/smokestack/smokestack_auto'));
check(c.asan && /heap-use-after-free/.test(c.out) && c.starts >= 2,
  `CONTROL the state read before the restart (the old code): AddressSanitizer reports a heap-use-after-free (${c.starts} match starts, exit ${c.status}): ${c.asan ? 'caught' : 'NOT caught'}`);
console.log(failed ? `${failed} failed` : 'smokestack restart: all passed');
process.exit(failed ? 1 : 0);
