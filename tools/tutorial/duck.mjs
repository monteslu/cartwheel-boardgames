// The game's sound under the narration: is it heard, and is it ducked while lines play?
//
//   node tools/tutorial/duck.mjs <game>
//
// Has compose.mjs mix the game's sound track twice (--game-audio; the video it writes is three seconds, thrown away): as
// the video has it, and with --no-duck. Over every narrated line of a clip scene (its middle, clear of the duck's ramps):
// - heard: the game's loud moments (the 95th percentile of 50 ms windows) are within 30 dB of the voice, in at least
//   half of the lines that have game sound at all; a game whose sounds are short ticks (a pawn set down, a card turned)
//   fills too few windows for the percentile, so a line also counts as heard when its loudest 50 ms of game sound is
//   within 20 dB of the voice there
// - ducked: the game is at least 8 dB lower than in the --no-duck mix (median over the lines with game sound)
// CONTROL: the --no-duck mix measured as if it were the video must fail the duck test.
import { spawnSync } from 'node:child_process';
import { rmSync } from 'node:fs';
import { join } from 'node:path';
import { TOOLS, loadScript, parseArgs, readTiming, run, workDir } from './lib/common.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: duck.mjs <game>'); process.exit(2); }
const WORK = workDir(game);
const AR = 48000;
const pcm = (f) => {
  const r = run('ffmpeg', ['-v', 'error', '-i', f, '-ac', '1', '-ar', String(AR), '-f', 'f32le', '-'], { encoding: 'buffer' });
  return new Float32Array(r.buffer, r.byteOffset, r.length / 4);
};
const track = (extra, file) => {
  const r = spawnSync(process.execPath, [join(TOOLS, 'compose.mjs'), game, '--from', '1', '--to', '4', '--out', join(WORK, 'duck-scratch.mp4'), '--game-audio', file, ...extra], { encoding: 'utf8' });
  if (r.status !== 0) throw new Error(`compose.mjs ${extra.join(' ')}: ${r.stderr || r.stdout}`);
  rmSync(join(WORK, 'duck-scratch.mp4'), { force: true });
  return pcm(file);
};
const fDuck = join(WORK, 'duck-game.wav'), fFull = join(WORK, 'duck-game-noduck.wav');
const G = track([], fDuck), F = track(['--no-duck'], fFull);
const N = pcm(join(WORK, 'narration.wav'));
rmSync(fDuck, { force: true }); rmSync(fFull, { force: true });

const { scenes } = await loadScript(game);
const timing = readTiming(game, scenes, 'af_heart');
const spans = [];
timing.scenes.forEach((tm, i) => {
  if (!scenes[i].clip) return;
  for (const l of tm.lines) if (l.dur > 1.5) spans.push([tm.start + l.at + 0.5, tm.start + l.at + l.dur - 0.5]);
});
const db = (x) => 20 * Math.log10(Math.max(1e-9, x));
const rms = (a, s, e) => { let t = 0; for (let i = s; i < e; i++) t += a[i] * a[i]; return Math.sqrt(t / Math.max(1, e - s)); };
const med = (xs) => (xs.length ? [...xs].sort((x, y) => x - y)[xs.length >> 1] : NaN);

/** per line: the track's loud moments against the voice, and its level against the no-duck mix */
function judge(T, name) {
  let lines = 0, loudOk = 0; const duck = [], loudDb = [], tickDb = [];
  for (const [t0, t1] of spans) {
    const s = Math.round(t0 * AR), e = Math.min(Math.round(t1 * AR), T.length, F.length, N.length);
    if (e - s < AR / 2) continue;
    const full = rms(F, s, e);
    if (db(full) < -70) continue; // no game sound in this line at all
    lines++;
    const w = AR / 20, win = [];
    for (let k = s; k + w <= e; k += w) win.push(rms(T, k, k + w));
    win.sort((x, y) => x - y);
    const voice = rms(N, s, e), loud = db(win[Math.floor(win.length * 0.95)] / voice), tick = db(win[win.length - 1] / voice);
    loudDb.push(loud); tickDb.push(tick); if (loud > -30 || tick > -20) loudOk++;
    duck.push(db(rms(T, s, e) / full));
  }
  const d = med(duck), heard = lines > 0 && loudOk >= lines / 2, ducked = d <= -8;
  console.log(`${name}: ${lines} of ${spans.length} lines have game sound; loud moments ${med(loudDb).toFixed(1)} dB against the voice (median), ` +
    `loudest 50 ms ${med(tickDb).toFixed(1)} dB (median), heard in ${loudOk}; level ${d.toFixed(1)} dB against the no-duck mix`);
  return { heard, ducked };
}
const v = judge(G, 'the video'), c = judge(F, 'CONTROL (the no-duck mix)');
const ok = v.heard && v.ducked && !c.ducked;
console.log(`${v.heard ? 'ok  ' : 'FAIL'} the game is heard under the narration`);
console.log(`${v.ducked ? 'ok  ' : 'FAIL'} the game is ducked while lines play`);
console.log(`${!c.ducked ? 'ok  ' : 'FAIL'} CONTROL: the no-duck mix is not ducked`);
process.exit(ok ? 0 : 1);
