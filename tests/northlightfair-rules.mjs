// Northlight Fair's rules headless (games/northlightfair/tests/rules_test.c, cpu_test.c): stones and goods conserved,
// legality (a bid must beat the best, a ringer nobody answered must bid), hazards, the scoring lines, the fourth light
// and the last stone ending a season, random full games at 2, 3 and 4 seats to a legal winner, the same seed playing
// the same game; full games of computer traders at every level and seat count, and with --strength N the levels' win
// rates over N seeded games per pairing (Normal over Easy, Hard over Normal, Hard over Easy, and Hard first among four);
// each part with a control that must fail. No GPU: native code only.
//
//   node tests/northlightfair-rules.mjs [--strength N]      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const si = argv.indexOf('--strength');
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['northlightfair_tests'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) { console.error(`FAIL build\n${b.stdout}${b.stderr}`); process.exit(1); }
let failed = 0;
const strength = si >= 0 ? argv[si + 1] || '40' : '0';
for (const [name, args, want] of [['northlightfair_rules_test', [], 6], ['northlightfair_cpu_test', [strength], strength === '0' ? 0 : 1]]) {
  const exe = join(ROOT, 'build/native/games/northlightfair', name);
  if (!existsSync(exe)) { console.error(`FAIL no ${exe}`); failed++; continue; }
  const r = spawnSync(exe, args, { encoding: 'utf8', timeout: 3600000 });
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
  if (r.status !== 0) { console.error(`FAIL ${name} (exit ${r.status ?? r.signal})\n${out}`); failed++; continue; }
  if (controls < want) { console.error(`FAIL ${name}: ${controls} controls caught, expected ${want}\n${out}`); failed++; continue; }
  console.log(out.split('\n').filter((l) => / vs |random|all level|4 seats/.test(l)).join('\n'));
  console.log(`ok   ${name} (${controls} control${controls === 1 ? '' : 's'} caught)`);
}
process.exit(failed ? 1 : 0);
