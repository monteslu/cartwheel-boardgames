// Atlas March's rules headless (games/atlasmarch/tests/test_rules.c): the deal and starting troops at two, three and
// four players (two of your own then one neutral with two players), troops a turn from regions and whole continents,
// card sets and their climbing values, the forced trade at five cards and the 2 extra troops on a held region, attack
// dice limits, rolling till it falls, moving in, the card earned, fortifying only through your own regions, a player
// put out and their cards taken, capitals won; random games at every count and goal ending with a legal winner, the
// cards all there once after every move, determinism, CPU games through the engine search at every count; each check
// family with a control that must fail. Also the board generator's check (the committed map is what tools/gen-map.mjs
// makes and keeps its rules) and its control (Oceania's sea lanes cut: the world in pieces).
//
//   node tests/atlasmarch-rules.mjs [games-per-count] [cpu-games-per-count]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const gen = join(ROOT, 'games/atlasmarch/tools/gen-map.mjs');
const chk = spawnSync('node', [gen, '--check'], { encoding: 'utf8' });
if (chk.status !== 0) fail(`map check\n${chk.stdout}${chk.stderr}`);
process.stdout.write(chk.stdout);
const ctl = spawnSync('node', [gen, '--control'], { encoding: 'utf8' });
if (ctl.status !== 0 || !/caught/.test(ctl.stdout)) fail(`map control not caught\n${ctl.stdout}${ctl.stderr}`);
console.log(`ok   board control (${ctl.stdout.trim()})`);
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['atlasmarch_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/atlasmarch/atlasmarch_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [process.argv[2] || '20', process.argv[3] || '2'], { encoding: 'utf8', timeout: 1800000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) fail(`atlasmarch rules (exit ${r.status ?? r.signal})`);
if (controls < 10) fail(`atlasmarch rules: ${controls} controls caught, expected 10`);
console.log(`ok   atlasmarch rules (${controls} controls caught)`);
