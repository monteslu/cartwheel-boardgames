// Ashlar's rules headless (games/ashlar/tests/test_rules.c): the decks at three and four players, every card's effect
// built through the rules, paying (own goods, neighbours, trading cards, choices, chains), learning, battles, the open
// pick order and passing, the two-player game's neutral city, card conservation and invariants after every move of random
// and policy games, determinism, and CPU games through the engine search at two, three and four players with a legal
// winner (at two, every CPU level picks the neutral city's cards); each family with a control that must fail.
//
//   node tests/ashlar-rules.mjs [random-games-per-count] [cpu-games-per-count]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['ashlar_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/ashlar/ashlar_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [process.argv[2] || '40', process.argv[3] || '2'], { encoding: 'utf8', timeout: 1800000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) fail(`ashlar rules (exit ${r.status ?? r.signal})`);
if (controls < 12) fail(`ashlar rules: ${controls} controls caught, expected 12`);
console.log(`ok   ashlar rules (${controls} controls caught)`);
