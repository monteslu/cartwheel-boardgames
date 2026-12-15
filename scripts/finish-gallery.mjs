// Build the static comparison gallery from the full-frame render checks and
// review captures. Keep the uncompressed originals and controls in out/.
import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, statSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
process.chdir(fileURLToPath(new URL('../', import.meta.url)));
// Optional relative names let a targeted capture leave other games alone.
const selected = new Set(process.argv.slice(2));
const partial = selected.size > 0;
const titles = [...readFileSync('README.md', 'utf8').matchAll(/^\| \[([^\]]+)\]/gm)].map((m) => m[1]);
const games = titles.map((t) => t.toLowerCase().replaceAll(' ', '')).concat('kitdemo');
const studies =
  'lampline facet smalti crokinole firsthearth tramontane mandible ochrerow northlightfair smokestack wealdmark cupola atlasmarch kitamae worsted bolthaulers'.split(
    ' ',
  );
for (const [dir, names] of Object.entries({
  gl: games,
  webgpu: games,
  before: games,
  studies,
  maps: [0, 1, 2, 3, 4, 5, 6],
  detail: ['smalti', 'crokinole', 'facet'],
})) {
  mkdirSync('docs/gallery/' + dir, { recursive: true });
  for (const game of names) {
    if (partial && !selected.delete(dir + '/' + game)) continue;
    const src = resolve('out/finish', dir, game + '.png');
    const out = resolve('docs/gallery', dir, game + '.webp');
    if (dir === 'before' && !statSync(src, { throwIfNoEntry: false }) && statSync(out)) continue;
    if (statSync(out, { throwIfNoEntry: false })?.mtimeMs >= statSync(src).mtimeMs) continue;
    const header = readFileSync(src);
    if (header.readUInt32BE(16) !== 1920 || header.readUInt32BE(20) !== 1080)
      throw Error('Expected a 1920 × 1080 frame at ' + src);
    execFileSync('magick', [src, '-strip', '-quality', '94', '-define', 'webp:use-sharp-yuv=true', out]);
  }
}
if (selected.size) throw Error('Unknown captures ' + [...selected].join(', '));
