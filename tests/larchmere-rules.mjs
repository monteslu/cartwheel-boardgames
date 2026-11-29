// Larchmere rules headless (games/larchmere/tests/rules_test.c): dice and farmhands, building, regions, flocks,
// every tile's effect, conservation of every tile, determinism, random and CPU full games at 2, 3 and 4 seats, each check with a control
// that must fail; with --strength N also the CPU levels' win rates over N seeded games per pairing, which must be ordered.
//
//   node tests/larchmere-rules.mjs [--strength N]      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const si = argv.indexOf('--strength');
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['larchmere_rules_test'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) { console.error(`FAIL build\n${b.stdout}${b.stderr}`); process.exit(1); }
const exe = join(ROOT, 'build/native/games/larchmere/larchmere_rules_test');
if (!existsSync(exe)) { console.error(`FAIL no ${exe}`); process.exit(1); }
const r = spawnSync(exe, si >= 0 ? ['strength', argv[si + 1] || '40'] : [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) { console.error(`FAIL larchmere rules (exit ${r.status ?? r.signal})\n${out}`); process.exit(1); }
const want = si >= 0 ? 5 : 4;
if (controls < want) { console.error(`FAIL larchmere rules: ${controls} controls caught, expected ${want}\n${out}`); process.exit(1); }
console.log(out.split('\n').filter((l) => /^(strength| {2}(Normal|Hard|four)|larchmere rules)/.test(l)).join('\n'));
console.log(`ok   larchmere rules (${controls} controls caught)`);
