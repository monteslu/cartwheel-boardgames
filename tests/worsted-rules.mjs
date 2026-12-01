// Worsted's rules headless (games/worsted/tests/test_rules.c): setup at every count, the income track and loans,
// building (cards, coal through lines, iron from the market, one tile a town in the canal era), ironworks selling to the
// market, selling with beer and a market's bonus, railways with coal and a second one with a barrel, the era's scoring
// and the change of era, overbuilding, scouting, whole games at two, three and four players (rounds per era, a legal
// winner, determinism, invariants after every move) and CPU games through the engine search at every count and level;
// each check family with a control that must fail. Also the board generator's check (the committed board is what
// tools/gen-map.mjs makes and keeps its layout rules) and its control (a line laid across the board).
//
//   node tests/worsted-rules.mjs [games-per-count]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const gen = join(ROOT, 'games/worsted/tools/gen-map.mjs');
const chk = spawnSync('node', [gen, '--check'], { encoding: 'utf8' });
if (chk.status !== 0) fail(`map check\n${chk.stdout}${chk.stderr}`);
const ctl = spawnSync('node', [gen, '--control'], { encoding: 'utf8' });
if (ctl.status !== 0 || !/caught/.test(ctl.stdout)) fail(`map control not caught\n${ctl.stdout}${ctl.stderr}`);
console.log(`ok   board (${chk.stdout.trim().replace(/^ok\s+/, '')}; ${ctl.stdout.trim()})`);
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['worsted_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/worsted/worsted_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [process.argv[2] || '12'], { encoding: 'utf8', timeout: 1800000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) fail(`worsted rules (exit ${r.status ?? r.signal})`);
if (controls < 15) fail(`worsted rules: ${controls} controls caught, expected 15`);
console.log(`ok   worsted rules (${controls} controls caught)`);
