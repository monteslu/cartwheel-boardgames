// Cupola's rules tests (games/cupola/tests/test_rules.c), built natively: setting out, every step and build rule
// and every gift with a control that must come out the other way, random games at 2, 3 and 4 players with and
// without gifts, seeded CPU games, and with --levels N [--players P] the CPU level ladder over N seeded games a pair,
// without gifts and with them (each level must beat the one below it clearly).
//
//   node tests/cupola-rules.mjs [--levels N] [--players 2|4]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const li = argv.indexOf('--levels');
const levels = li >= 0 ? argv[li + 1] : '0';
const pi = argv.indexOf('--players');
const players = pi >= 0 ? argv[pi + 1] : '2';
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['cupola_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) { console.error(`FAIL build\n${b.stdout}${b.stderr}`); process.exit(1); }
const exe = join(ROOT, 'build/native/games/cupola', 'cupola_test_rules');
if (!existsSync(exe)) { console.error(`FAIL no ${exe}`); process.exit(1); }
const r = spawnSync(exe, [levels, players], { encoding: 'utf8', timeout: 1800000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) { console.error(`FAIL cupola rules (exit ${r.status ?? r.signal})`); process.exit(1); }
if (!controls) { console.error('FAIL cupola rules ran no control that must fail'); process.exit(1); }
console.log(`ok   cupola rules (${controls} controls caught)`);
