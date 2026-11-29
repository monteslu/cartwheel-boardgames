// The tutorial tools end to end on a stand-in capture, no GPU and no game: an ffmpeg test pattern (testsrc2, 60 fps,
// with a beeping tone as its game audio) and a hand-made sidecar in which the target "mover" crosses the screen.
//
//   node tools/tutorial/test/standin.mjs [--keep]
//
// Runs tts.mjs, asr.mjs, compose.mjs, flash.mjs and sheet.mjs on test/fixture.mjs, then checks the video:
//   - 1920x1080 at 30 fps, H.264 yuv420p, AAC 48 kHz stereo, its length the narration's (within 0.1 s);
//   - its loudness -16 LUFS (within 1 LU);
//   - the ring follows the target: ring-coloured pixels in a band around the mover's box at that moment, and
//     (CONTROL) almost none around where the mover is 6 s later, which a ring drawn in a fixed place, or not drawn,
//     would not tell apart;
//   - the game audio ducks under the narration: the tone is quieter in a line than between lines (CONTROL: the
//     narration-free gap must be the louder one).
// Writes under out/tutorial/tutorial-fixture/ and deletes it at the end (unless --keep). Exit 0 when all hold.
import { spawnSync } from 'node:child_process';
import { readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { TOOLS, parseArgs, readTiming, run, workDir } from '../lib/common.mjs';

const args = parseArgs();
const GAME = 'tutorial-fixture', SCRIPT = join(TOOLS, 'test/fixture.mjs');
const WORK = workDir(GAME), VIDEO = join(WORK, 'fixture.mp4'), SHEET = join(WORK, 'fixture-sheet.png');
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const node = (script, ...a) => {
  const r = spawnSync(process.execPath, [join(TOOLS, script), ...a], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'inherit'] });
  process.stdout.write(r.stdout.split('\n').filter((l) => !/^(spoke|frame \d)/.test(l)).map((l) => (l ? `  | ${l}\n` : '')).join(''));
  return r.status;
};

// the stand-in capture: 20 s of testsrc2 at 60 fps with a beeping tone and a box moving across, and its sidecar
const FPS = 60, SECS = 20, N = FPS * SECS;
const capVideo = join(WORK, 'capture-main.mp4'), capSide = join(WORK, 'capture-main.json');
// the pattern in grey (no colour near the ring's), the mover drawn where the sidecar says it is
run('ffmpeg', ['-y', '-v', 'error', '-f', 'lavfi', '-i', `testsrc2=size=1920x1080:rate=${FPS}:duration=${SECS}`,
  '-f', 'lavfi', '-i', `sine=frequency=330:beep_factor=3:sample_rate=48000:duration=${SECS}`, '-ac', '2',
  '-f', 'lavfi', '-i', `color=c=0x3a7bd5:s=180x130:r=${FPS}:d=${SECS}`,
  '-filter_complex', `[0:v]hue=s=0[g];[g][2:v]overlay=x='200+1300*n/${N - 1}':y=560:eval=frame[v]`, '-map', '[v]', '-map', '1:a',
  '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '23', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-b:a', '128k', capVideo]);
const moverAt = (f) => [200 + (1300 * (f - 1)) / (N - 1), 560, 180, 130];
// the sidecar in romdev's video-op format, as a capture writes it (lib/sidecar.mjs)
const boxOf = (b) => ({ x: b[0], y: b[1], w: b[2], h: b[3], cx: b[0] + b[2] / 2, cy: b[1] + b[3] / 2, visible: true });
writeFileSync(capSide, JSON.stringify({ format: 'romdev-video-sidecar', version: 1,
  video: { file: 'capture-main.mp4', width: 1920, height: 1080, fps: FPS, frames: N, firstHostFrame: 1 }, targets: [{ name: 'mover' }], marks: [],
  frames: Array.from({ length: N }, (_, i) => ({ i, t: i / FPS, targets: { mover: boxOf(moverAt(i + 1).map((v) => Math.round(v * 10) / 10)) } })) }));

check(node('tts.mjs', GAME, '--script', SCRIPT) === 0, 'tts: the fixture narration spoken');
check(node('asr.mjs', GAME, '--script', SCRIPT, '--transcript', join(WORK, 'transcript.txt')) === 0, 'asr: every line heard as written, the control caught');
check(node('compose.mjs', GAME, '--script', SCRIPT, '--out', VIDEO) === 0, 'compose: the video made');
check(node('flash.mjs', VIDEO) === 0, 'flash: the video passes the flash check and its strobe control fails');
check(node('sheet.mjs', GAME, '--script', SCRIPT, '--video', VIDEO, '--out', SHEET) === 0, 'sheet: a contact sheet of every cue');

const { scenes } = await import(SCRIPT);
const timing = readTiming(GAME, scenes, 'af_heart');
const probe = JSON.parse(run('ffprobe', ['-v', 'error', '-show_entries', 'stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels:format=duration', '-of', 'json', VIDEO]));
const vs = probe.streams.find((s) => s.codec_type === 'video'), as = probe.streams.find((s) => s.codec_type === 'audio');
check(vs && vs.codec_name === 'h264' && vs.width === 1920 && vs.height === 1080 && vs.r_frame_rate === '30/1' && vs.pix_fmt === 'yuv420p',
  `video stream: ${vs && `${vs.codec_name} ${vs.width}x${vs.height} ${vs.r_frame_rate} ${vs.pix_fmt}`}`);
check(as && as.codec_name === 'aac' && as.sample_rate === '48000' && as.channels === 2, `audio stream: ${as && `${as.codec_name} ${as.sample_rate} Hz, ${as.channels} channels`}`);
const dur = +probe.format.duration;
check(Math.abs(dur - timing.total) < 0.1, `length ${dur.toFixed(2)} s, the narration's ${timing.total.toFixed(2)} s`);
const eb = spawnSync('ffmpeg', ['-v', 'info', '-i', VIDEO, '-vn', '-af', 'ebur128', '-f', 'null', '-'], { encoding: 'utf8' }).stderr;
const lufs = +eb.slice(eb.lastIndexOf('Integrated loudness')).match(/I:\s+(-?[\d.]+)/)[1];
check(Math.abs(lufs + 16) <= 1, `loudness ${lufs} LUFS (want -16)`);

// the ring follows the mover: a frame of line 1 of the clip scene, after its fade-in
const si = scenes.findIndex((s) => s.id === 'play'), sc = timing.scenes[si], l0 = sc.lines[0];
const t = l0.at + Math.min(1.2, l0.dur * 0.7), T = sc.start + t, gf = 1 + t * FPS;
const frame = run('ffmpeg', ['-v', 'error', '-ss', T.toFixed(3), '-i', VIDEO, '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], { encoding: 'buffer' });
const ringish = (box) => { // ring-coloured pixels (#ffe07a) in a band 4 to 30 px outside the box
  let n = 0;
  for (let y = Math.max(0, Math.floor(box[1] - 30)); y < Math.min(1080, box[1] + box[3] + 30); y++)
    for (let x = Math.max(0, Math.floor(box[0] - 30)); x < Math.min(1920, box[0] + box[2] + 30); x++) {
      const inside = x > box[0] - 4 && x < box[0] + box[2] + 4 && y > box[1] - 4 && y < box[1] + box[3] + 4;
      if (inside) continue;
      const i = (y * 1920 + x) * 3;
      if (Math.abs(frame[i] - 255) < 40 && Math.abs(frame[i + 1] - 224) < 40 && Math.abs(frame[i + 2] - 122) < 50) n++;
    }
  return n;
};
const here = ringish(moverAt(gf)), there = ringish(moverAt(gf + 6 * FPS));
check(here > 1500, `the ring is drawn around the mover where the sidecar has it at game frame ${gf.toFixed(0)} (${here} ring pixels)`);
check(there < 100, `CONTROL: around where the mover is 6 s later there is no ring (${there} ring pixels)`);

// ducking: the game's 330 Hz tone between lines (the clip's lead-in) against the tone under line 1 (measured in its band,
// so the narration in the mix does not count)
const toneOf = (file) => {
  const pcm = run('ffmpeg', ['-v', 'error', '-i', file, '-vn', '-ac', '1', '-ar', '48000', '-f', 'f32le', '-'], { encoding: 'buffer' });
  const a = new Float32Array(pcm.buffer, pcm.byteOffset, pcm.length / 4);
  const tone = (t0, t1) => { let re = 0, im = 0; const i0 = Math.round(t0 * 48000), i1 = Math.round(t1 * 48000);
    for (let i = i0; i < i1; i++) { const ph = (2 * Math.PI * 330 * i) / 48000; re += a[i] * Math.cos(ph); im += a[i] * Math.sin(ph); }
    return Math.hypot(re, im) / (i1 - i0); };
  return [tone(sc.start + 0.2, sc.start + l0.at - 0.3), tone(sc.start + l0.at + 0.4, sc.start + l0.at + l0.dur - 0.2)];
};
const [g, u] = toneOf(VIDEO);
check(g > 0.002, `the game audio plays between lines (330 Hz level ${g.toFixed(4)})`);
check(u < g * 0.5, `the game audio ducks under a line: the tone ${g.toFixed(4)} between lines, ${u.toFixed(4)} under line 1`);
const NODUCK = join(WORK, 'fixture-noduck.mp4');
check(node('compose.mjs', GAME, '--script', SCRIPT, '--out', NODUCK, '--no-duck') === 0, 'compose --no-duck: the control video made');
const [g2, u2] = toneOf(NODUCK);
check(u2 > g2 * 0.7, `CONTROL: composed with no ducking, the tone under line 1 stays (${g2.toFixed(4)} between, ${u2.toFixed(4)} under): the measure sees ducking`);

if (!args.keep) rmSync(WORK, { recursive: true, force: true });
console.log(failed ? `FAIL: ${failed} checks failed` : 'ok   the tutorial tools, end to end on a stand-in capture');
process.exit(failed ? 1 : 0);
