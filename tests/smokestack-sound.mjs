// Smokestack's sound heard through romdev: a match recorded with frame({op:'video'}) (the game's audio from the same
// run, frame N's samples at frame N's time), then the recording's loudness measured with ffmpeg. A person (pad 1,
// confirming what the cursor offers) against a Normal CPU, so the cursor, the choices, tiles, goods, the turn and
// trains all make their sounds. It must be heard (the game counts its sounds in rl.sounds, the recording carries
// sound on many frames) and stay soft: no clipping (true peak under -1 dBFS) and a quiet average.
// CONTROL that must fail: the title screen with no seats switch (nothing happens there) is not heard.
//
//   node tests/smokestack-sound.mjs [--gpu gl|webgpu] [--out out/smokestack-sound]
import { mkdirSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'smokestack-sound', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/smokestack-sound'));
const GPU = opt('--gpu', 'gl');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

/** ffmpeg's loudness of a file: integrated LUFS and true peak dBFS (ebur128) */
function loudness(file) {
  const r = spawnSync('ffmpeg', ['-nostdin', '-hide_banner', '-i', file, '-vn', '-af', 'ebur128=peak=true', '-f', 'null', '-'], { encoding: 'utf8' });
  if (r.status !== 0) throw new Error(`ffmpeg ebur128 ${file}: ${r.stderr.slice(-600)}`);
  const sum = r.stderr.slice(r.stderr.lastIndexOf('Summary:'));
  const I = +(/I:\s+(-?[\d.]+|-inf) LUFS/.exec(sum) || [])[1];
  const tp = /Peak:\s+(-?[\d.]+|-inf) dBFS/.exec(sum);
  return { lufs: Number.isFinite(I) ? I : -Infinity, truePeak: tp && tp[1] !== '-inf' ? +tp[1] : -Infinity };
}

async function record(tag, env, frames, input) {
  const h = await openCart('smokestack', { gpu: GPU, seed: 1, tag: `sound-${tag}` });
  try {
    const path = join(OUT, `${tag}.mp4`);
    const r = await call('frame', { op: 'video', frames, seed: 1, commands: env ? [`env ${env}`] : [], ...(input ? { input } : {}), path, video: { crf: 30, preset: 'veryfast' } },
      h.session, { timeoutMs: 600000 + frames * 200 });
    const st = await h.state();
    const l = loudness(path);
    rmSync(path, { force: true }); rmSync(path.replace(/\.mp4$/, '.json'), { force: true });
    return { frames: r.frames, peak: r.audio.peak, withSound: r.audio.framesWithSound, sounds: st['rl.sounds'] ?? 0, ...l };
  } finally { await h.close(); }
}

// the person confirms every second or so (the how-to-play card first), the cursor hops between choices
const FRAMES = 2400;
const presses = [];
for (let f = 40; f < FRAMES - 30; f += 70) presses.push({ frame: f, buttons: 'south', hold: 3 }, { frame: f + 35, buttons: f % 140 < 70 ? 'right' : 'down', hold: 3 });
const game = await record('match', 'SMOKESTACK_SEATS=p,c1 SMOKESTACK_SEED=7', FRAMES, presses);
const heard = (x) => x.sounds >= 20 && x.withSound >= x.frames / 20 && x.lufs > -50;
console.log(`match: ${x(game)}`);
check(heard(game), `${GPU}: the match is heard (${game.sounds} sounds played, ${game.withSound}/${game.frames} frames with sound, ${game.lufs} LUFS)`);
check(game.truePeak < -1, `${GPU}: nothing clips (true peak ${game.truePeak} dBFS, under -1)`);
check(game.lufs < -18, `${GPU}: it stays soft (${game.lufs} LUFS integrated, under -18)`);
const title = await record('title', '', 600, null);
console.log(`title: ${x(title)}`);
check(!heard(title), `${GPU} CONTROL: the title screen, where nothing happens, is not heard (${title.sounds} sounds, ${title.withSound}/${title.frames} frames, ${title.lufs} LUFS): caught`);
function x(r) { return JSON.stringify(r); }
process.exit(failed ? 1 : 0);
