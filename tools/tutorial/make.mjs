// A game's tutorial video from its script, start to finish, once its captures are recorded:
//
//   node tools/tutorial/make.mjs <game>
//
// 1. tts.mjs: the narration (cached per line), narration.wav and timing.json
// 2. asr.mjs: every line heard back by speech recognition against its caption (with its control); the transcript goes
//    next to the video as <game>-transcript.txt
// 3. compose.mjs: the video, <game>.mp4 in the finished-video folder (videos/boardgames/<game>/ beside the main checkout)
// 4. duck.mjs: the game's sound is heard under the narration and ducked while lines play, with its control
// 5. flash.mjs: the flash check over every frame of it, with its control
// 6. sheet.mjs: <game>-sheet.png, a frame at every line, and the full-size frames in out/tutorial/<game>/cues/
// Stops at the first step that fails. Prints the video's length and size at the end.
import { spawnSync } from 'node:child_process';
import { statSync } from 'node:fs';
import { join } from 'node:path';
import { TOOLS, finalDir, mediaSeconds, parseArgs } from './lib/common.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: make.mjs <game>'); process.exit(2); }
const dir = finalDir(game), video = join(dir, `${game}.mp4`);
const steps = [
  ['tts.mjs', game],
  ['asr.mjs', game, '--transcript', join(dir, `${game}-transcript.txt`)],
  ['compose.mjs', game, '--out', video],
  ['duck.mjs', game],
  ['flash.mjs', video],
  ['sheet.mjs', game, '--video', video, '--out', join(dir, `${game}-sheet.png`)],
];
for (const [script, ...a] of steps) {
  console.log(`== ${script} ${a.join(' ')}`);
  const r = spawnSync(process.execPath, [join(TOOLS, script), ...a], { stdio: 'inherit' });
  if (r.status !== 0) { console.error(`make: ${script} failed (${r.status})`); process.exit(1); }
}
const s = mediaSeconds(video);
console.log(`done: ${video}  ${Math.floor(s / 60)}:${(s % 60).toFixed(1).padStart(4, '0')}  ${(statSync(video).size / 1e6).toFixed(1)} MB${s > 240 ? '  OVER 4:00' : ''}`);
process.exit(s > 240 ? 1 : 0);
