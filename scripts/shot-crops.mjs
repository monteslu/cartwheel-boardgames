#!/usr/bin/env node
// shot-crops.mjs: every launcher screenshot (games/<game>/art/shot-N.jpg) and the README picture
// (docs/screenshots/<game>.jpg) is the whole game frame as a player sees it: the whole table with its HUD, never a
// crop into it and never the HUD hidden. A crop narrower than the frame is the failure.
//
// Each game's art tool (games/<game>/tools/make-art.sh or make-cart-art.sh) makes its screenshots with one line each,
//   shot <frame> shot-N.jpg   # what it shows
// where shot() resizes the whole 4K frame out/art/<game>/<frame>.png to 1920x1080 and nothing else. Checked:
//   - every screenshot art/art.json names comes from such a line; no crop or trim line, no HUD-less frame (.nohud),
//     and shot() is the whole-frame resize (no -crop, -extent, -trim or -gravity in it);
//   - where the frames are here (after the art tool ran), each frame is 16:9 and the shot is that whole frame: the two
//     brought to SIDE x SIDE*9/16 differ by less than MATCH per channel on average (a crop shifts and scales every
//     pixel, so even one 90% of the frame's width differs by far more);
//   - the README picture is 16:9 and is one of the shots, by the same measure, and the art tool's README line copies
//     a shot-N.jpg.
//
//   node scripts/shot-crops.mjs <game> [...]       report every problem; exit 1 on any
//   node scripts/shot-crops.mjs --control [game]   the controls that must fail (frames of the game, default
//                                                  bottleworks, must be in out/art): an art tool with a crop line;
//                                                  a crop of a frame 90% of its width, centred (and the frame's whole
//                                                  resize, which must pass); a README picture cut from the middle of a
//                                                  shot
import { readFileSync, existsSync, mkdirSync, rmSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const CONTROL = argv.includes('--control');
const games = argv.filter((a) => !a.startsWith('--'));
const SIDE = 192; // the compared size's width
const MATCH = 4; // mean difference per channel (0..255) under which two pictures are the same picture (a frame and its shot: about 0.3; a crop of 98% of the frame's width: about 16)
const SHOT_FN = /^shot\(\) \{ convert "\$OUT\/\$1\.png" -resize 1920x1080! -quality \d+ "\$ART\/\$2"; \}$/m;

/* a picture at SIDE x SIDE*9/16, RGB bytes (ImageMagick, as the art tools use) */
function small(file, crop) {
  const r = spawnSync('convert', [file, '-alpha', 'off', ...(crop ? ['-crop', crop, '+repage'] : []), '-resize', `${SIDE}x${(SIDE * 9) / 16}!`, '-depth', '8', 'rgb:-'], { maxBuffer: 1 << 26 });
  if (r.status !== 0) throw new Error(`convert ${file}: ${r.stderr}`);
  return r.stdout;
}
const size = (file) => {
  const r = spawnSync('identify', ['-format', '%w %h', file], { encoding: 'utf8' });
  if (r.status !== 0) throw new Error(`identify ${file}: ${r.stderr}`);
  return r.stdout.trim().split(' ').map(Number);
};
const diff = (a, b) => { let s = 0; for (let i = 0; i < a.length; i++) s += Math.abs(a[i] - b[i]); return s / a.length; };
const wide16x9 = ([w, h]) => w * 9 === h * 16;

/* what is wrong with an art tool's text: [] when every shot is a whole frame */
function toolProblems(src, names) {
  const why = [];
  for (const m of src.matchAll(/^(crop|trim) .*?(shot-\d+\.jpg).*$/gm)) why.push(`${m[2]} is cut out of its frame (${m[0].split('#')[0].trim()})`);
  if (/^(crop|trim)\(\) \{/m.test(src)) why.push('the art tool still defines crop() or trim()');
  if (!SHOT_FN.test(src)) why.push('no shot() that resizes the whole frame: shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }');
  const lines = [...src.matchAll(/^shot (\S+) (shot-\d+\.jpg)(.*)$/gm)].map((m) => ({ frame: m[1], out: m[2], note: m[3] }));
  for (const l of lines) if (/nohud/.test(l.frame)) why.push(`${l.out} is a frame with the HUD hidden (${l.frame})`);
  for (const n of names) if (!lines.some((l) => l.out === n)) why.push(`${n} (art.json) comes from no shot line`);
  const readme = /^convert "\$ART\/(shot-\d+\.jpg)" -resize 1600x900 .*docs\/screenshots\//m.exec(src);
  if (!readme) why.push('the README picture is not a copy of a shot (convert "$ART/shot-N.jpg" -resize 1600x900 ...)');
  return { why, lines, readme: readme && readme[1] };
}

function check(game) {
  const dir = join(ROOT, 'games', game);
  const file = ['make-art.sh', 'make-cart-art.sh'].map((f) => join(dir, 'tools', f)).find(existsSync);
  if (!file) return [`no art tool`];
  const art = JSON.parse(readFileSync(join(dir, 'art', 'art.json'), 'utf8'));
  const names = art.screenshots.map((s) => s.path);
  const { why, lines } = toolProblems(readFileSync(file, 'utf8'), names);
  const shotsSmall = {};
  let frames = 0;
  for (const l of lines) {
    const jpg = join(dir, 'art', l.out);
    if (!existsSync(jpg)) { why.push(`no ${l.out}`); continue; }
    if (!wide16x9(size(jpg))) why.push(`${l.out} is not 16:9`);
    shotsSmall[l.out] = small(jpg);
    const png = join(ROOT, 'out', 'art', game, `${l.frame}.png`);
    if (!existsSync(png)) continue;
    frames++;
    const s = size(png);
    if (!wide16x9(s)) { why.push(`frame ${l.frame} is ${s.join('x')}, not 16:9`); continue; }
    const d = diff(small(png), shotsSmall[l.out]);
    if (d >= MATCH) why.push(`${l.out} is not the whole frame ${l.frame} (differs by ${d.toFixed(1)}, at most ${MATCH})`);
  }
  const pic = join(ROOT, 'docs', 'screenshots', `${game}.jpg`);
  if (!existsSync(pic)) why.push('no README picture');
  else {
    if (!wide16x9(size(pic))) why.push('the README picture is not 16:9');
    const p = small(pic), best = Math.min(...Object.values(shotsSmall).map((s) => diff(p, s)));
    if (!(best < MATCH)) why.push(`the README picture is none of the shots (nearest differs by ${best.toFixed(1)})`);
  }
  return { why, note: frames === lines.length ? `${lines.length} shots, each the whole of its frame, the README picture one of them`
    : `${lines.length} shots made from whole frames by the art tool, the README picture one of them (${frames} of ${lines.length} frames here: the other shots' pixels not checked, run the art tool first)` };
}

if (CONTROL) {
  const game = games[0] || 'bottleworks';
  let ok = true;
  const say = (caught, what) => { console.log(`${caught ? 'CONTROL' : 'FAIL CONTROL'} ${what}`); ok &&= caught; };
  // an art tool with the old close crop
  const tool = 'shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }\n' +
    'crop person 1920x1080+1392+544 shot-1.jpg   # a person\'s turn\nconvert "$ART/shot-1.jpg" -resize 1600x900 -quality 88 docs/screenshots/x.jpg\n';
  const t = toolProblems(tool, ['shot-1.jpg']).why;
  say(t.some((w) => w.includes('cut out of its frame')), `an art tool with a crop line: ${t[0] || 'passes'}`);
  // a frame and a 90% crop of it
  const file = ['make-art.sh', 'make-cart-art.sh'].map((f) => join(ROOT, 'games', game, 'tools', f)).find(existsSync);
  const line = toolProblems(readFileSync(file, 'utf8'), []).lines[0];
  const png = line && join(ROOT, 'out', 'art', game, `${line.frame}.png`);
  if (!png || !existsSync(png)) { console.log(`FAIL CONTROL no frame of ${game} in out/art (run its art tool first)`); process.exit(1); }
  const [W, H] = size(png), w = Math.round(W * 0.9 / 16) * 16, h = (w * 9) / 16;
  const tmp = join(ROOT, 'out', 'shot-crops-control');
  mkdirSync(tmp, { recursive: true });
  const whole = join(tmp, 'whole.jpg'), cropped = join(tmp, 'crop.jpg'), mid = join(tmp, 'readme.jpg');
  spawnSync('convert', [png, '-resize', '1920x1080!', '-quality', '90', whole]);
  spawnSync('convert', [png, '-crop', `${w}x${h}+${(W - w) / 2}+${(H - h) / 2}`, '+repage', '-resize', '1920x1080!', '-quality', '90', cropped]);
  const f = small(png), dw = diff(f, small(whole)), dc = diff(f, small(cropped));
  say(dw < MATCH, `the whole frame ${line.frame} resized passes (differs by ${dw.toFixed(1)})`);
  say(dc >= MATCH, `a ${w}x${h} crop of ${line.frame} (90% of its width, centred) is caught (differs by ${dc.toFixed(1)})`);
  spawnSync('convert', [whole, '-crop', '1728x972+96+54', '+repage', '-resize', '1600x900!', '-quality', '88', mid]);
  const dm = diff(small(mid), small(whole));
  say(dm >= MATCH, `a README picture cut from the middle of a shot is caught (differs by ${dm.toFixed(1)})`);
  rmSync(tmp, { recursive: true, force: true });
  process.exit(ok ? 0 : 1);
}

let bad = 0;
for (const game of games) {
  const r = check(game);
  if (Array.isArray(r)) { bad++; console.log(`FAIL ${game}: ${r.join('; ')}`); continue; }
  if (r.why.length) { bad++; console.log(`FAIL ${game}: ${r.why.join('; ')}`); } else console.log(`ok   ${game}: ${r.note}`);
}
if (!games.length) { console.log('usage: shot-crops.mjs <game> [...] | --control [game]'); process.exit(2); }
process.exit(bad ? 1 : 0);
