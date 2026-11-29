// Sunpeak Trail's rules headless (games/sunpeaktrail/tests/test_rules.c): the routes, setup, movement and blocking,
// barriers, buying and the reserve, camps and rubble, caves, the guide, the end and its tie-break, determinism,
// random full games on every route at 2, 3 and 4 players with a legal winner, CPU games at 2, 3 and 4 players and a
// CPU against random play; each with a control that must fail.
//
//   node tests/sunpeaktrail-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['sunpeaktrail_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/sunpeaktrail/sunpeaktrail_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`sunpeaktrail rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 12) fail(`sunpeaktrail rules: ${controls} controls caught, expected 12\n${out}`);
console.log(out.split('\n').filter((l) => l.startsWith('ok')).join('\n'));
console.log(`ok   sunpeaktrail rules (${controls} controls caught)`);
