// Hoardwake's rules headless (games/hoardwake/tests/test_rules.c): setup, every card's effect, devices, monsters, buying,
// tunnels (boots, fangs, locks, one way, crystal caves, rune steps), treasures and escaping, the countdown, the dragon's
// wakes, caches and shops, removals, random full games at 2, 3 and 4 players with a legal winner, determinism, and CPU
// games at every count; each with a control that must fail.
//
//   node tests/hoardwake-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['hoardwake_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/hoardwake/hoardwake_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`hoardwake rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 15) fail(`hoardwake rules: ${controls} controls caught, expected 15\n${out}`);
console.log(out.split('\n').filter((l) => l.startsWith('ok')).join('\n'));
console.log(`ok   hoardwake rules (${controls} controls caught)`);
