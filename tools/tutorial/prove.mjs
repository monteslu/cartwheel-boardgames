// A tutorial script's scenario proved in one GPU job: every capture built (its build(play) against the cart, the pad
// schedule pasted into the script), then replayed from the fixed schedule with its expect entries, its screenshots and
// the control (scenario.mjs check --control). Then, back here, the pads pasted into this checkout's script and the
// screenshots laid out on one sheet to look at.
//
//   CW_GPU_TIMEOUT_S=900 CW_GPU_FETCH=out/tutorial/<game> \
//     node <pool>/gpu-pool.mjs run tut-<game> node tools/tutorial/prove.mjs <game>     (through the GPU pool, GL)
//   node tools/tutorial/prove.mjs <game> --local      (here, after the job: paste the pads, the sheet, the summary)
//
// On the lane: exit 1 when a build or a check failed (each capture still runs). Writes out/tutorial/<game>/prove.json.
// --local: out/tutorial/<game>/shots-sheet.png (every capture's shots, labelled with the frame and the build's last mark
// before it) and the summary of prove.json.
import { spawnSync } from 'node:child_process';
import { existsSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { TOOLS, gameDir, loadScript, parseArgs, workDir } from './lib/common.mjs';
import { paste } from './pad.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: prove.mjs <game> [--capture name] [--local]'); process.exit(2); }
const { captures } = await loadScript(game);
const names = args.capture ? [args.capture] : Object.keys(captures);
const OUT = workDir(game);
const file = join(gameDir(game), 'tutorial/script.mjs');

if (args.local) {
  // the pads into this checkout's script
  let src = readFileSync(file, 'utf8'), changed = 0;
  for (const n of names) {
    const f = join(OUT, `${n}-built.json`);
    if (!existsSync(f)) continue;
    const b = JSON.parse(readFileSync(f, 'utf8'));
    const next = paste(src, n, b.pad);
    if (next !== src) changed++;
    src = next;
  }
  writeFileSync(file, src);
  const p = existsSync(join(OUT, 'prove.json')) ? JSON.parse(readFileSync(join(OUT, 'prove.json'), 'utf8')) : null;
  if (p) for (const r of p.captures) console.log(`${r.ok ? 'ok  ' : 'FAIL'} ${game} ${r.capture}: build ${r.build ?? '-'}, check ${r.check}${r.note ? `: ${r.note}` : ''}`);
  console.log(`pads: ${changed} capture(s) changed in ${file}`);
  // the sheet: every shot, labelled
  const { createCanvas, loadImage } = await import('@napi-rs/canvas');
  const tiles = [];
  for (const n of names) {
    const dir = join(OUT, `${n}-shots`);
    if (!existsSync(dir)) continue;
    const marks = existsSync(join(OUT, `${n}-built.json`)) ? JSON.parse(readFileSync(join(OUT, `${n}-built.json`), 'utf8')).marks : [];
    for (const s of readdirSync(dir).filter((x) => /^f\d+\.png$/.test(x)).sort()) {
      const f = +s.slice(1, -4), m = marks.filter((x) => x.frame <= f).pop();
      tiles.push({ file: join(dir, s), label: `${n} ${f}${m ? `  (${m.name} +${f - m.frame})` : ''}` });
    }
  }
  if (tiles.length) {
    const COLS = 4, TW = 480, TH = 270, LAB = 26;
    const rows = Math.ceil(tiles.length / COLS);
    const c = createCanvas(COLS * TW + (COLS + 1) * 6, rows * (TH + LAB) + (rows + 1) * 6), x = c.getContext('2d');
    x.fillStyle = '#101318'; x.fillRect(0, 0, c.width, c.height);
    for (const [i, t] of tiles.entries()) {
      const cx = 6 + (i % COLS) * (TW + 6), cy = 6 + Math.floor(i / COLS) * (TH + LAB + 6);
      x.drawImage(await loadImage(t.file), cx, cy, TW, TH);
      x.fillStyle = '#f2b84a'; x.font = '16px sans-serif'; x.fillText(t.label, cx + 4, cy + TH + 18);
    }
    writeFileSync(join(OUT, 'shots-sheet.png'), c.toBuffer('image/png'));
    console.log(`sheet: ${join(OUT, 'shots-sheet.png')} (${tiles.length} shots)`);
  }
  process.exit(p && p.captures.every((r) => r.ok) ? 0 : 1);
}

// on the lane
const node = (script, ...a) => {
  const r = spawnSync(process.execPath, [join(TOOLS, script), ...a], { encoding: 'utf8', maxBuffer: 1 << 26 });
  process.stdout.write(r.stdout || ''); process.stderr.write(r.stderr || '');
  return r;
};
const results = [];
for (const n of names) {
  const cap = captures[n], row = { capture: n };
  if (typeof cap.build === 'function') {
    const b = node('scenario.mjs', 'build', game, '--capture', n);
    row.build = b.status === 0 ? 'ok' : 'FAILED';
    if (b.status !== 0) { row.note = ((b.stderr || '') + (b.stdout || '')).trim().split('\n').filter((l) => /Error|build:/.test(l)).slice(-2).join(' | '); results.push(row); continue; }
  }
  // the check replays the schedule just built (--pad: out/ is never synced, so another job's sync of the tree cannot
  // put the script's old pad back under it)
  const c = node('scenario.mjs', 'check', game, '--capture', n, '--control', ...(typeof cap.build === 'function' ? ['--pad', join(OUT, `${n}-built.json`)] : []));
  row.check = c.status === 0 ? 'ok' : 'FAILED';
  if (c.status !== 0) row.note = (c.stdout || '').split('\n').filter((l) => /^FAIL/.test(l)).slice(0, 3).join(' | ') || (c.stderr || '').trim().split('\n').slice(-1)[0];
  row.ok = row.build !== 'FAILED' && row.check === 'ok';
  results.push(row);
}
for (const r of results) r.ok = !!r.ok;
writeFileSync(join(OUT, 'prove.json'), JSON.stringify({ game, at: new Date().toISOString(), captures: results }, null, 1));
for (const r of results) console.log(`${r.ok ? 'ok  ' : 'FAIL'} ${game} ${r.capture}: build ${r.build ?? '-'}, check ${r.check ?? '-'}${r.note ? `: ${r.note}` : ''}`);
process.exit(results.every((r) => r.ok) ? 0 : 1);
