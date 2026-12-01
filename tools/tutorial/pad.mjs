// Paste a built pad schedule into a tutorial script: scenario.mjs build writes out/tutorial/<game>/<capture>-built.json,
// and this puts its `pad` on the capture's `pad: [...]` line of games/<game>/tutorial/script.mjs, so the script is the
// replay again. A capture's pad must be on one line, the first `pad:` line after the capture's `<name>: {` line.
//
//   node tools/tutorial/pad.mjs <game> [--capture main] [--from FILE]
//
// Without --capture: every capture that has a built file. Prints what changed; exit 1 when a capture's line is missing.
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { gameDir, parseArgs, workDir } from './lib/common.mjs';

/** the index of a capture's one-line pad in the script's lines, or -1 */
export function padLine(lines, capture) {
  const block = lines.findIndex((l) => /^export const captures\s*=/.test(l));
  const open = block < 0 ? -1 : lines.findIndex((l, i) => i > block && new RegExp(`^\\s+${capture}:\\s*\\{`).test(l));
  if (open < 0) return -1;
  for (let i = open + 1; i < lines.length; i++) {
    if (/^\s*pad:/.test(lines[i])) return /^\s*pad:\s*\[.*\],?\s*(\/\/.*)?$/.test(lines[i]) ? i : -1;
    if (/^\s{2}[A-Za-z_$][\w$]*:\s*\{/.test(lines[i])) return -1; // the next capture began
  }
  return -1;
}

export function paste(src, capture, pad) {
  const lines = src.split('\n');
  const i = padLine(lines, capture);
  if (i < 0) throw new Error(`capture ${capture}: no one-line pad: [...], after its "${capture}: {" line`);
  const indent = lines[i].match(/^\s*/)[0], note = lines[i].match(/\],?\s*(\/\/.*)$/);
  lines[i] = `${indent}pad: ${JSON.stringify(pad).replace(/"/g, "'").replace(/,/g, ', ').replace(/\], \[/g, '], [')},${note ? ' ' + note[1] : ''}`;
  return lines.join('\n');
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const args = parseArgs();
  const game = args._[0];
  if (!game) { console.error('usage: pad.mjs <game> [--capture main] [--from FILE]'); process.exit(2); }
  const file = join(gameDir(game), 'tutorial/script.mjs');
  const { captures } = await import(pathToFileURL(file).href + `?t=${Date.now()}`);
  let src = readFileSync(file, 'utf8'), bad = 0;
  for (const name of args.capture ? [args.capture] : Object.keys(captures)) {
    const built = args.from || join(workDir(game), `${name}-built.json`);
    if (!existsSync(built)) { if (args.capture) { console.log(`FAIL ${game} ${name}: no ${built}`); bad++; } continue; }
    const b = JSON.parse(readFileSync(built, 'utf8'));
    try { src = paste(src, name, b.pad); console.log(`ok   ${game} ${name}: ${b.pad.length} presses to frame ${b.endFrame}${b.late.length ? `, ${b.late.length} late` : ''}`); }
    catch (e) { console.log(`FAIL ${game} ${name}: ${e.message}`); bad++; }
  }
  writeFileSync(file, src);
  process.exit(bad ? 1 : 0);
}
