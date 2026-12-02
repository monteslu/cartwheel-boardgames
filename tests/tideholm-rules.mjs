// Tideholm's rules headless (games/tideholm/tests/test_rules.c), on every map (the two home islands and the four sea
// maps): the geometry and 300 islands per map (land mix, numbers, one piece or the map's islands, nine coastal
// harbours), on the sea maps ships (cost, sea sides, joins), sailing (open end, once a turn, never new, never a closed
// line, never beside the pirate), the pirate (a 7 sails it, it robs ship owners, it blocks), the island bonus (once or
// growing, by the map), Longest Path with ships; and setup order, every build's cost, rolls, the 7 and the corsair, each chart's
// effect, bank and harbour rates, offers (asked, accepted, declined, two a turn), Longest Path, whole-board invariants after
// every move of mixed-policy games at three and four players, determinism, and CPU games through the engine search at
// both counts with a legal winner; each check family with a control that must fail.
//
//   node tests/tideholm-rules.mjs [games-per-count] [cpu-games-per-count]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const fail = (m) => { console.error(`FAIL ${m}`); process.exit(1); };
const b = spawnSync(join(ROOT, 'scripts/build.sh'), ['tideholm_test_rules'], { env: { ...process.env, TARGETS: 'native' }, encoding: 'utf8' });
if (b.status !== 0) fail(`build\n${b.stdout}${b.stderr}`);
const exe = join(ROOT, 'build/native/games/tideholm/tideholm_test_rules');
if (!existsSync(exe)) fail(`no ${exe}`);
const r = spawnSync(exe, [process.argv[2] || '20', process.argv[3] || '2'], { encoding: 'utf8', timeout: 1800000 });
const out = `${r.stdout || ''}${r.stderr || ''}`;
const controls = (out.match(/^CONTROL .* caught$/gm) || []).length;
process.stdout.write(out);
if (r.status !== 0) fail(`tideholm rules (exit ${r.status ?? r.signal})`);
if (controls < 155) fail(`tideholm rules: ${controls} controls caught, expected 155 (six maps)`);
console.log(`ok   tideholm rules (${controls} controls caught)`);
