// The colour gate: each game's table reads as lit, bright and colourful, not a spotlight in a dark room. One fixed
// in-play frame a game (its self-playing cart, CPU seats on every seat, deterministic seed, frame 1800 by default) is
// taken through romdev with the HUD hidden (BK_NO_HUD=1: the table is what the lighting changes; the HUD kit's panels
// are the shared template and the contrast check's) and measured (tests/lib/colour.mjs): mean lightness (L* / 100), mean saturation and the
// lightness spread (p90 - p10 of L*), each against its floor (COLOUR; a game's own in colour-floors.json, each with
// its reason: where the old table already met a common floor, the game's floor sits between old and new).
//
//   node tests/colour.mjs [game ...] [--gpu gl|webgpu] [--frame 1800] [--out out/gate/colour] [--carts DIR] [--report]
//   node tests/colour.mjs --selftest            (the self-test alone: no GPU)
//   node tests/colour.mjs --record-old [game ...]   (writes tests/colour-old.json from the scene files as they are now)
//
// CONTROLS that must fail: the self-test (a drawn table in the old look fails, the same table lit passes), and on each
// real frame the game's old lighting restored through the engine's `set` debug command (tests/colour-old.json: the
// WorldEnvironment, PostProcess and light values the scene file had before the colour pass; a node the pass added is
// hidden, a property it added goes back to the engine default). The control frame must miss a floor, else the gate
// fails: a check the old dark table passes cannot tell lit from dim. --report prints the numbers without judging them
// (the baseline). Pictures: <out>/<gpu>-<game>.png and <gpu>-<game>-old.png; numbers: <out>/<gpu>-summary.json.
import { mkdirSync, readFileSync, existsSync, readdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, cartPath, inPairs, ROOT } from './lib/romdev.mjs';
import { measureColour, drawnTable, scenePrefix, COLOUR } from './lib/colour.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--frame', '--out', '--carts']);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const GPU = opt('--gpu', 'gl');
const FRAME = +opt('--frame', '1800');
const OUT = resolve(ROOT, opt('--out', 'out/gate/colour'));
const REPORT = argv.includes('--report');
if (argv.includes('--carts')) process.env.BG_CART_DIR = opt('--carts');
const ALL = readFileSync(join(ROOT, 'games.txt'), 'utf8').split('\n').map((l) => l.trim().split(/\s+/)[0]).filter((l) => l && !l.startsWith('#') && l !== 'kitdemo');
const games = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));
const OLD_FILE = join(ROOT, 'tests/colour-old.json');
const FLOORS_FILE = join(ROOT, 'tests/colour-floors.json');

// ---- the scene files: the lighting nodes and their properties ----
const LIT = new Set(['WorldEnvironment', 'PostProcess', 'DirectionalLight3D', 'SpotLight3D', 'OmniLight3D']);
function sceneFile(game) {
  for (const f of ['assets/main.cwscene', 'assets/scenes/main.cwscene']) if (existsSync(join(ROOT, 'games', game, f))) return join(ROOT, 'games', game, f);
  throw new Error(`${game}: no main.cwscene`);
}
function lighting(game) {
  const nodes = {};
  let cur = null;
  for (const line of readFileSync(sceneFile(game), 'utf8').split('\n')) {
    const h = /^\[node name="([^"]+)"(?: parent="([^"]*)")? type="([^"]+)"/.exec(line);
    if (h) {
      const [, name, parent, type] = h;
      const path = !parent ? null : parent === '.' ? name : `${parent}/${name}`;
      cur = path && LIT.has(type) ? (nodes[path] = { type, props: {} }) : null;
      continue;
    }
    if (/^\[/.test(line)) { cur = null; continue; }
    const p = /^([a-z_0-9]+)\s*=\s*(.+)$/.exec(line.trim());
    if (cur && p) cur.props[p[1]] = p[2].trim();
  }
  return nodes;
}

if (argv.includes('--record-old')) {
  const old = existsSync(OLD_FILE) ? JSON.parse(readFileSync(OLD_FILE, 'utf8')) : {};
  for (const g of games.length ? games : ALL) old[g] = lighting(g);
  writeFileSync(OLD_FILE, JSON.stringify(old, null, 1) + '\n');
  console.log(`wrote ${OLD_FILE} (${Object.keys(old).length} games)`);
  process.exit(0);
}

// the engine's default for a property (the control's value for a property the pass added)
const NODES = JSON.parse(readFileSync(join(ROOT, 'deps/cartwheel-engine/docs/nodes.json'), 'utf8')).types;
function engineDefault(type, prop) {
  for (let t = NODES.find((x) => x.name === type); t; t = NODES.find((x) => x.name === t.parent)) {
    const p = (t.properties || []).find((x) => x.name === prop);
    if (p) return p.default;
  }
  return null;
}
// the `set` requests that put a game's old lighting back
function oldLightingRequests(game) {
  const all = JSON.parse(readFileSync(OLD_FILE, 'utf8'));
  const old = all[game];
  if (!old) throw new Error(`${game}: no old lighting in tests/colour-old.json (record it before the pass: --record-old ${game})`);
  const now = lighting(game), reqs = [];
  for (const [path, n] of Object.entries(now)) {
    const o = old[path];
    if (!o) {
      if (n.type === 'PostProcess' || n.type === 'WorldEnvironment') {
        for (const k of Object.keys(n.props)) { const d = engineDefault(n.type, k); if (d != null) reqs.push(`set ${path} ${k} ${d}`); }
      } else reqs.push(`set ${path} visible false`);
      continue;
    }
    for (const k of new Set([...Object.keys(n.props), ...Object.keys(o.props)])) {
      if (n.props[k] === o.props[k]) continue;
      const v = k in o.props ? o.props[k] : (n.type === 'PostProcess' || n.type === 'WorldEnvironment') ? engineDefault(n.type, k) : null;
      if (v != null) reqs.push(`set ${path} ${k} ${v}`);
    }
  }
  return reqs;
}
function floorsFor(game) {
  const f = existsSync(FLOORS_FILE) ? JSON.parse(readFileSync(FLOORS_FILE, 'utf8')) : {};
  return { ...COLOUR, ...((f[game] && f[game].floors) || {}) };
}

// ---- self-test ----
{
  const lit = measureColour(drawnTable(false)), dim = measureColour(drawnTable(true));
  const ok = lit.ok && !dim.ok;
  console.log(`${lit.ok ? 'ok  ' : 'FAIL'} self-test: a lit table passes (lightness ${lit.lightness.toFixed(3)}, saturation ${lit.saturation.toFixed(3)}, spread ${lit.spread.toFixed(3)})`);
  console.log(`${!dim.ok ? 'CONTROL' : 'FAIL'} self-test: the same table in the old look fails (${dim.fails.join(', ') || 'passed'})${!dim.ok ? ': caught' : ''}`);
  if (!ok) process.exit(1);
  if (argv.includes('--selftest')) process.exit(0);
}

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'colour', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
mkdirSync(OUT, { recursive: true });

// the game's seats switch: every seat a CPU (two where the game seats two)
function seatsFor(game) {
  const dir = join(ROOT, 'games', game, 'src');
  for (const f of readdirSync(dir).filter((f) => f.endsWith('.c'))) {
    const m = /"([A-Z][A-Z0-9_]*_SEATS)"/.exec(readFileSync(join(dir, f), 'utf8'));
    if (m) return `${m[1]}=${game === 'tramontane' ? 'c1,c1' : 'c1,c1,c1,c1'}`;
  }
  return '';
}
const fmt = (m) => `L ${m.lightness.toFixed(3)} S ${m.saturation.toFixed(3)} spread ${m.spread.toFixed(3)}`;

async function one(game) {
  const app = existsSync(cartPath(`${game}_auto`)) ? `${game}_auto` : game;
  const floors = floorsFor(game);
  let h;
  try {
    h = await openCart(app, { gpu: GPU, tag: `colour-${game}` });
    const seats = seatsFor(game);
    await h.command(`env BK_NO_HUD=1${seats ? ' ' + seats : ''}`);
    if (FRAME > h.frame) await h.step(FRAME - h.frame);
    const png = join(OUT, `${GPU}-${game}.png`);
    await h.shot(png);
    const m = measureColour(readImage(png), floors);
    const row = { game, gpu: GPU, frame: FRAME, lightness: +m.lightness.toFixed(3), saturation: +m.saturation.toFixed(3), spread: +m.spread.toFixed(3), fails: m.fails };
    if (!REPORT) {
      const reqs = oldLightingRequests(game);
      if (!reqs.length) row.control = 'none: the lighting is as it was before the pass';
      else {
        const pre = await scenePrefix(h);
        await h.command('env BK_NO_FINISH=1'); // restore the old lighting without the tabletop pass
        for (const r of reqs) await h.command(r.replace(/^set /, `set ${pre}`));
        await h.step(2);
        const opng = join(OUT, `${GPU}-${game}-old.png`);
        await h.shot(opng);
        const c = measureColour(readImage(opng), floors);
        row.control = { lightness: +c.lightness.toFixed(3), saturation: +c.saturation.toFixed(3), spread: +c.spread.toFixed(3), fails: c.fails, requests: reqs.length };
      }
    }
    return row;
  } catch (e) {
    return { game, gpu: GPU, error: e.message };
  } finally {
    if (h) await h.close();
  }
}

const rows = await inPairs((games.length ? games : ALL).map((g) => () => one(g)), 2);
let bad = 0;
for (const r of rows) {
  if (r.error) { bad++; console.log(`FAIL ${r.game}: ${r.error}`); continue; }
  const line = `${r.game.padEnd(16)} ${fmt(r)}`;
  if (REPORT) { console.log(`     ${line}`); continue; }
  const ctl = r.control;
  if (typeof ctl === 'string') { bad++; console.log(`FAIL ${line}: no control (${ctl})`); continue; }
  if (r.fails.length) { bad++; console.log(`FAIL ${line}: ${r.fails.join(', ')}`); }
  else console.log(`ok   ${line}`);
  if (ctl.fails.length) console.log(`     CONTROL ${r.game} old lighting: ${fmt(ctl)}: caught (${ctl.fails.join(', ')})`);
  else { bad++; console.log(`FAIL CONTROL ${r.game} old lighting: ${fmt(ctl)} passed every floor: the gate cannot tell the old table`); }
}
writeFileSync(join(OUT, `${GPU}-summary.json`), JSON.stringify(rows, null, 1));
process.exit(bad ? 1 : 0);
