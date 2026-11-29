// Saltmark's rules headless (games/saltmark/tests/test_rules.c): setup, placing, claiming, offices and ranks, learning,
// pushes and their compensation, moving, the end, trader conservation and board invariants after every move of random
// and policy games at two, three and four players, determinism, CPU games through the engine search at every count
// with a legal winner; each check family with a control that must fail. Also the board generator's check (the committed
// board is what tools/gen-map.mjs makes and keeps its layout rules) and its control (a route laid across the map).
//
//   node tests/saltmark-rules.mjs [games-per-count]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const gen = join(ROOT, 'games/saltmark/tools/gen-map.mjs');
const chk = spawnSync('node', [gen, '--check'], { encoding: 'utf8' });
if (chk.status !== 0) fail(`map check\n${chk.stdout}${chk.stderr}`);
const ctl = spawnSync('node', [gen, '--control'], { encoding: 'utf8' });
if (ctl.status !== 0 || !/caught/.test(ctl.stdout)) fail(`map control not caught\n${ctl.stdout}${ctl.stderr}`);
console.log(`ok   board (${ctl.stdout.trim()})`);
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['saltmark_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/saltmark/saltmark_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [process.argv[2] || '20'], { encoding: 'utf8', timeout: 1800000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) fail(`saltmark rules (exit ${r.status ?? r.signal})`);
if (controls < 5) fail(`saltmark rules: ${controls} controls caught, expected 5`);
console.log(`ok   saltmark rules (${controls} controls caught)`);
