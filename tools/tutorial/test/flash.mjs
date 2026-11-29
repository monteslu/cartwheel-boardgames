// flash.mjs on a tutorial-like video: a still board that hardly moves passes (no flash found, and the 8 Hz strobe
// control over it fails), with controls that must fail. No GPU: ffmpeg test videos, 640x360 at 30 fps.
//
//   node tools/tutorial/test/flash.mjs
//
//   still     a still board with one small piece sliding slowly: under the engine's floor (0.0005), over the
//             tutorial floor: it must PASS
//   CONTROL   the same video judged with the engine's floor (--min-motion 0.0005): must fail, "proves nothing"
//             (so the tutorial floor is what lets it pass)
//   CONTROL   the still board with a third of the screen flashing at 6 Hz: must fail on flashes
//   CONTROL   a frozen board (no frame changes): must fail, below the tutorial floor, even though its strobe
//             control fails
//   CONTROL   the judge with a strobe control that passed: must fail (lib/flashjudge.mjs)
// Writes under out/tutorial/flash-test/ and deletes it at the end. Exit 0 when all hold.
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { ROOT, TOOLS, run } from '../lib/common.mjs';
import { TUTORIAL_MIN_MOTION, judgeTutorialFlash } from '../lib/flashjudge.mjs';

const WORK = join(ROOT, 'out/tutorial/flash-test');
mkdirSync(WORK, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

const SECS = 8, FPS = 30, S = '640x360';
// a board: a dark table and a lighter board on it; the piece a small square
const BOARD = `color=c=0x2b3a2f:s=${S}:r=${FPS}:d=${SECS}[bg];[bg]drawbox=x=120:y=40:w=400:h=280:color=0xc9b98a:t=fill`;
function make(name, extra) {
  const file = join(WORK, `${name}.mp4`);
  run('ffmpeg', ['-y', '-v', 'error', '-f', 'lavfi', '-i', `${BOARD}${extra}`, '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '18',
    '-pix_fmt', 'yuv420p', '-r', String(FPS), file]);
  return file;
}
function flash(file, ...a) {
  const json = `${file}.json`;
  const r = spawnSync(process.execPath, [join(TOOLS, 'flash.mjs'), file, '--json', json, ...a], { encoding: 'utf8' });
  process.stdout.write(r.stdout.split('\n').map((l) => (l ? `  | ${l}\n` : '')).join(''));
  if (r.status !== 0 && r.status !== 1) throw new Error(`flash.mjs ${file}: exit ${r.status}\n${r.stderr}`);
  return { status: r.status, ...JSON.parse(readFileSync(json, 'utf8')) };
}

// the piece slides 120 px across the board over the whole video, one pixel every two frames
const slide = `[b];color=c=0x7a1f1f:s=20x20:r=${FPS}:d=${SECS}[p];[b][p]overlay=x='200+15*t':y=150:eval=frame`;
const still = make('still', slide);
const flashing = make('flashing', `${slide},drawbox=x=0:y=0:w=320:h=180:color=white:t=fill:enable='lt(mod(t\\,0.1667)\\,0.0833)'`);
const frozen = make('frozen', ',drawbox=x=200:y=150:w=20:h=20:color=0x7a1f1f:t=fill');

const a = flash(still);
check(a.status === 0 && a.ok && a.control.length > 0 && a.motion < 0.0005 && a.motion >= TUTORIAL_MIN_MOTION,
  `still board passes: motion ${a.motion.toFixed(6)} (under the engine's 0.0005, over the tutorial ${TUTORIAL_MIN_MOTION}), no flash, its strobe control fails`);
const b = flash(still, '--min-motion', '0.0005');
check(b.status === 1 && !b.ok && b.problems.some((x) => /proves nothing/.test(x)), 'CONTROL: the same video at the engine floor fails ("proves nothing")');
const c = flash(flashing);
check(c.status === 1 && !c.ok && c.problems.some((x) => /flashes in one second/.test(x)), 'CONTROL: a third of the screen flashing at 6 Hz fails');
const d = flash(frozen);
check(d.status === 1 && !d.ok && d.control.length > 0 && d.problems.some((x) => /proves nothing/.test(x)),
  `CONTROL: a frozen board fails below the tutorial floor (motion ${d.motion.toFixed(6)}) though its strobe control fails`);

// the judge alone: a strobe control that passed means nothing shows the check can see the video
const judge = (m) => (m.flashes > 3 ? ['a sixth of the screen: flashes'] : []).concat(m.motion < 0.0005 ? ['this run proves nothing'] : []);
const quiet = { flashes: 0, motion: 0.0001 };
check(judgeTutorialFlash(judge, quiet, { flashes: 8, motion: 0.1 }).ok, 'judge: a quiet video with a failing control passes');
check(!judgeTutorialFlash(judge, quiet, { flashes: 0, motion: 0.1 }).ok, 'CONTROL: judge: the same video with a control that passed fails');

rmSync(WORK, { recursive: true, force: true });
console.log(failed ? `${failed} FAILED` : 'all ok');
process.exit(failed ? 1 : 0);
