// Bolt Haulers' rules headless (games/bolthaulers/tests/rules_test.c): setup at 2, 3 and 4 players, placement (clamps,
// nozzles, barrels, turns), a knock that splits a hull, random games at every player count that keep the hull and tile
// laws and end with a legal winner, and CPU games at every count (the same seed plays the same game; another seed
// another). Each group has a control that must fail. With --strength N it also plays N seeded games of each level pair
// at 2, 3 and 4 players and prints the win rates.
//
//   node tests/bolthaulers-rules.mjs [--strength N]      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['bolthaulers_rules_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/bolthaulers/bolthaulers_rules_test');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`bolthaulers rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 5) fail(`bolthaulers rules: ${controls} controls caught, expected 5\n${out}`);
console.log(out.split('\n').filter((l) => /^ok /.test(l)).join('\n'));
console.log(`ok   bolthaulers rules (${controls} controls caught)`);
const si = process.argv.indexOf('--strength');
if (si > 0) {
  const n = process.argv[si + 1] || '100';
  for (const p of ['2', '3', '4']) {
    const s = spawnSync(exe, ['--strength', n, p], { encoding: 'utf8', timeout: 3600000 });
    if (s.status !== 0) fail(`strength ${p} players\n${s.stdout}${s.stderr}`);
    process.stdout.write(s.stdout);
  }
}
