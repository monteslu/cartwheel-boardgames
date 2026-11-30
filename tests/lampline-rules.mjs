// Lampline's rules headless (games/lampline/tests/test_rules.c): setup, claims (colours, engines, grey, doubles at 2, 3
// and 4 players, ferries), draws (a face-up engine, three engines wiping the market), tunnels, stations and the
// borrowed route, the last round and the end scoring, the state's invariants, determinism, random full games on every
// map at 2, 3 and 4 players and CPU games at every level, the CPU against random play; each with a control that must
// fail. Also the maps' own check (games/lampline/tools/gen-maps.mjs: the files match the data, every map joined,
// nothing crossing, readable labels, enough tickets) and its control.
//
//   node tests/lampline-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const gen = join(ROOT, 'games/lampline/tools/gen-maps.mjs');
const map = spawnSync('node', [gen, '--check'], { encoding: 'utf8' });
if (map.status !== 0) fail(`map check\n${map.stdout}${map.stderr}`);
const ctl = spawnSync('node', [gen, '--control'], { encoding: 'utf8' });
if (ctl.status !== 0) fail(`map control not caught\n${ctl.stdout}${ctl.stderr}`);
console.log(`ok   ${map.stdout.trim()} (control caught)`);
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['lampline_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/lampline/lampline_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`lampline rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 12) fail(`lampline rules: ${controls} controls caught, expected 12\n${out}`);
console.log(out.split('\n').filter((l) => l.startsWith('ok') || l.startsWith('    ')).join('\n'));
console.log(`ok   lampline rules (${controls} controls caught)`);
