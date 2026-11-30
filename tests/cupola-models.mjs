// Cupola's models (games/cupola/tests/test_art.c), built natively, no GPU: every model builds with its triangle count,
// the ground lookup lies on the island mesh, and every plant, rock and prop stands on the drawn ground (the lowest ring
// of its model at or under it all round, its foot not swallowed), with two controls that must fail (a lifted tree, a
// sunk bush).
//
//   node tests/cupola-models.mjs [--obj <dir>]     --obj also writes each model as a .glb (a contact sheet's input)
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const oi = argv.indexOf('--obj');
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['cupola_test_art'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) { console.error(`FAIL build\n${b.stdout}${b.stderr}`); process.exit(1); }
const exe = join(ROOT, 'build/native/games/cupola', 'cupola_test_art');
if (!existsSync(exe)) { console.error(`FAIL no ${exe}`); process.exit(1); }
const args = [];
if (oi >= 0) { const dir = resolve(argv[oi + 1]); mkdirSync(dir, { recursive: true }); args.push('--obj', dir); }
const r = spawnSync(exe, args, { encoding: 'utf8', timeout: 600000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) { console.error(`FAIL cupola models (exit ${r.status ?? r.signal})`); process.exit(1); }
if (controls < 2) { console.error(`FAIL cupola models ran ${controls} of its 2 controls`); process.exit(1); }
console.log(`ok   cupola models (${controls} controls caught)`);
