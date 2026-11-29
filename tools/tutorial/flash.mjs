// The engine's photosensitive flash check (WCAG 2.3.1 and the Harding thresholds, cartwheel-engine
// tools/lib/flash.mjs) over every frame of a finished video, with its CONTROL: the same frames with an 8 Hz full-screen
// strobe laid over them, which must fail.
//
//   node tools/tutorial/flash.mjs <video.mp4> [--json FILE]
//
// Frames are decoded at full size and box-filtered down by 8 in linear light (lib/flash.mjs boxDown, as a native
// frame dump is), then streamed through two analysers (the video and the control), so no frame is kept.
// Exit 0: the video passes and the control fails.
import { spawn } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { engineRoot, parseArgs, run } from './lib/common.mjs';

const args = parseArgs();
const file = args._[0] && resolve(args._[0]);
if (!file) { console.error('usage: flash.mjs <video.mp4> [--json FILE]'); process.exit(2); }
const F = await import(pathToFileURL(join(engineRoot(), 'tools/lib/flash.mjs')).href);
const v = JSON.parse(run('ffprobe', ['-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height,r_frame_rate', '-of', 'json', file])).streams[0];
const [n, d] = v.r_frame_rate.split('/').map(Number), fps = n / d;
const SCALE = 8, w = v.width, h = v.height, ow = Math.floor(w / SCALE), oh = Math.floor(h / SCALE);
const opts = { fps };
const run1 = F.createFlashAnalyser(ow, oh, opts), ctl = F.createFlashAnalyser(ow, oh, opts);
const HZ = 8, MIX = 0.7;

const p = spawn('ffmpeg', ['-v', 'error', '-i', file, '-an', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], { stdio: ['ignore', 'pipe', 'inherit'] });
const bytes = w * h * 4;
let pending = [], have = 0, i = 0;
for await (const chunk of p.stdout) {
  pending.push(chunk); have += chunk.length;
  while (have >= bytes) {
    const all = pending.length === 1 ? pending[0] : Buffer.concat(pending);
    const { rgb } = F.boxDown(all.subarray(0, bytes), w, h, SCALE);
    run1.push(rgb);
    // the control: the same frame with white mixed in on the strobe's on half-cycles (lib/flash.mjs withStrobe)
    if (Math.floor((i * HZ * 2) / fps) % 2 === 1) { const s = Uint8Array.from(rgb); for (let k = 0; k < s.length; k++) s[k] = Math.round(s[k] * (1 - MIX) + 255 * MIX); ctl.push(s); }
    else ctl.push(rgb);
    i++;
    const rest = all.subarray(bytes);
    pending = rest.length ? [Buffer.from(rest)] : []; have = rest.length;
  }
}
const r = run1.result(), c = ctl.result();
const problems = F.judgeFlash(r), ctlProblems = F.judgeFlash(c).filter((x) => !/proves nothing/.test(x));
const ok = !problems.length && ctlProblems.length > 0;
console.log(`${problems.length ? 'FAIL' : 'ok  '} ${file}: ${F.describeFlash(r)}`);
for (const x of problems) console.log(`     ${x}`);
console.log(ctlProblems.length ? `ok   control fails as it must (the video with an ${HZ} Hz full-screen strobe): ${ctlProblems[0]}`
  : `CONTROL PASSED (a failure): an ${HZ} Hz full-screen strobe over the video went unseen: ${F.describeFlash(c)}`);
console.log(`     ${i} frames at ${ow}x${oh} (from ${w}x${h}, ${fps} fps)`);
if (args.json) writeFileSync(resolve(args.json), JSON.stringify({ ok, problems, control: ctlProblems, frames: i, fps }, null, 1));
process.exit(ok ? 0 : 1);
