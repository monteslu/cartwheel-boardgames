// A contact sheet of a finished tutorial: one frame at every narration line (each line's cue), labelled with its scene,
// its time and the start of its caption, plus each of those frames at full size to look at.
//
//   node tools/tutorial/sheet.mjs <game> [--script FILE] [--video FILE] [--out sheet.png] [--cues DIR]
//
// Defaults: the video and sheet in the game's finished-video folder (<name>.mp4, <name>-sheet.png), the full-size
// frames in out/tutorial/<game>/cues/ (delete them once looked at).
import { mkdirSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { createCanvas, GlobalFonts, loadImage } from '@napi-rs/canvas';
import { FONTS, finalDir, loadScript, parseArgs, readTiming, run, workDir } from './lib/common.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: sheet.mjs <game> [--video FILE] [--out FILE]'); process.exit(2); }
const { meta, scenes } = await loadScript(game, args.script);
const timing = readTiming(game, scenes, meta.voice || 'af_heart');
const video = resolve(args.video || join(finalDir(game), `${game}.mp4`));
const out = resolve(args.out || join(finalDir(game), `${game}-sheet.png`));
const cues = resolve(args.cues || join(workDir(game), 'cues'));
rmSync(cues, { recursive: true, force: true });
mkdirSync(cues, { recursive: true });
GlobalFonts.registerFromPath(join(FONTS, 'FiraSans-Regular.ttf'), 'Tut Sans');

const shots = [];
scenes.forEach((sc, si) => sc.lines.forEach((l, li) => {
  const tl = timing.scenes[si].lines[li];
  const t = timing.scenes[si].start + tl.at + Math.min(1.5, tl.dur * 0.6);
  const name = `${String(shots.length + 1).padStart(2, '0')}-${sc.id}-${li + 1}.png`;
  run('ffmpeg', ['-y', '-v', 'error', '-ss', t.toFixed(3), '-i', video, '-frames:v', '1', join(cues, name)]);
  shots.push({ file: join(cues, name), t, label: `${sc.id} ${li + 1}  ${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, '0')}`, text: l.text });
}));

const COLS = 4, TW = 480, TH = 270, LAB = 46;
const rows = Math.ceil(shots.length / COLS);
const c = createCanvas(COLS * TW + (COLS + 1) * 8, rows * (TH + LAB) + (rows + 1) * 8), x = c.getContext('2d');
x.fillStyle = '#101318'; x.fillRect(0, 0, c.width, c.height);
for (const [i, s] of shots.entries()) {
  const cx = 8 + (i % COLS) * (TW + 8), cy = 8 + Math.floor(i / COLS) * (TH + LAB + 8);
  x.drawImage(await loadImage(s.file), cx, cy, TW, TH);
  x.fillStyle = '#f2b84a'; x.font = '17px "Tut Sans"'; x.fillText(s.label, cx + 4, cy + TH + 19);
  x.fillStyle = '#d8dce4'; x.font = '15px "Tut Sans"';
  let t = s.text; while (x.measureText(t).width > TW - 8 && t.length > 4) t = t.slice(0, -4) + '...';
  x.fillText(t, cx + 4, cy + TH + 39);
}
writeFileSync(out, c.toBuffer('image/png'));
console.log(`sheet ${out}: ${shots.length} cues; full-size frames in ${cues} (${readdirSync(cues).length})`);
