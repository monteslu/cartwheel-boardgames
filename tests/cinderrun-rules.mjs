// Cinder Run's rules headless (games/cinderrun/tests/test_rules.c): setup at every crew count, each kind of drive on a
// hand-built road, the road falling away, the knock-out and the last crew standing, the ridge, invariants over 200
// random games at 2, 3 and 4 crews with a legal winner, determinism, and CPU games at every crew count; each part with
// a control that must fail.
//
//   node tests/cinderrun-rules.mjs      (builds build/native first)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['cinderrun_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/cinderrun/cinderrun_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [], { encoding: 'utf8', timeout: 900000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
if (r.status !== 0) fail(`cinderrun rules (exit ${r.status ?? r.signal})\n${out}`);
if (controls < 7) fail(`cinderrun rules: ${controls} controls caught, expected 7 or more\n${out}`);
console.log(out.split('\n').filter((l) => /players:|CPU game|same seed/.test(l)).join('\n'));
console.log(`ok   cinderrun rules (${controls} controls caught)`);
