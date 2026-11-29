// Where a capture's nodes are on the picture at chosen moments: the capture's pad schedule replayed (as scenario.mjs
// check does), and at each frame of --at the cart's `screen` debug command for every node whose name starts with one
// of --names. A numbered node is a slot, not an identity: this is how a script finds which slot holds the piece a line
// names (its box sits on the piece, or it moved between two moments), to track it with `screen watch` in capture.mjs.
// Runs on a GPU: start it through the GPU pool (never on this machine's GPU).
//
//   node tools/tutorial/nodes.mjs <game> [--capture main] --at f,f,... [--names Tile,Stall,Crate]
//
// Writes out/tutorial/<game>/<capture>-nodes.json: { tree (the node tree at the first stop), frames: { <frame>: {
// <node name>: {x, y, w, h, visible, path} } } } in the window's drawable pixels. A stop must not fall within 12 frames
// before a press (the commands run frames of their own): such a stop is refused.
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart } from '../../tests/lib/romdev.mjs';
import { loadScript, parseArgs, workDir } from './lib/common.mjs';

const args = parseArgs();
const game = args._[0];
if (!game || !args.at) { console.error('usage: nodes.mjs <game> [--capture main] --at f,f,... [--names A,B]'); process.exit(2); }
const { captures } = await loadScript(game);
const capName = args.capture || 'main';
const cap = captures[capName];
if (!cap) throw new Error(`${game}: no capture "${capName}"`);
const stops = String(args.at).split(',').map(Number).sort((a, b) => a - b);
const prefixes = String(args.names || '').split(',').filter(Boolean);
for (const s of stops) {
  const near = cap.pad.find(([f, , len = 3]) => f + len > s && f < s + 12);
  if (near) throw new Error(`stop ${s}: a press at frame ${near[0]} comes within 12 frames (the commands run frames of their own)`);
}

const h = await openCart(cap.app, { gpu: cap.gpu || 'gl', seed: cap.seed ?? 1, tag: `tut-nodes-${game}` });
const out = { capture: capName, frames: {} };
try {
  if (cap.env && Object.keys(cap.env).length) await h.command('env ' + Object.entries(cap.env).map(([k, v]) => `${k}=${v}`).join(' '));
  const tl = cap.pad.map(([frame, b, len = 3]) => ({ frame, buttons: [b], until: frame + len }));
  for (const stop of stops) {
    let f = await h.now();
    if (f > stop) throw new Error(`stop ${stop}: already at frame ${f}`);
    const span = tl.filter((e) => e.frame >= f && e.frame < stop);
    if (span.length) await h.timeline(span.map((e) => ({ ...e, until: Math.min(e.until, stop) })), stop);
    else if (stop > f) await h.step(stop - f);
    const tree = await h.command('tree');
    if (!out.tree) out.tree = tree;
    const names = [];
    const walk = (n, path) => { const p = path ? `${path}/${n.name}` : n.name; if (prefixes.some((x) => n.name.startsWith(x))) names.push([n.name, p]); for (const c of n.children || []) walk(c, p); };
    walk(tree, '');
    const row = {};
    for (let i = 0; i < names.length; i += 20) {
      const chunk = names.slice(i, i + 20);
      const r = await h.command(`screen ${chunk.map(([n]) => n).join(' ')}`);
      (r.nodes || []).forEach((b, k) => { row[chunk[k][0]] = { x: b.x, y: b.y, w: b.w, h: b.h, visible: b.visible, path: chunk[k][1] }; });
    }
    out.frames[stop] = row;
    const state = await h.state();
    console.log(`frame ${stop} (now ${state['cw.frame']}): ${Object.keys(row).length} nodes, ${Object.values(row).filter((b) => b.visible).length} visible`);
  }
} finally { await h.close(); }
const file = join(workDir(game), `${capName}-nodes.json`);
writeFileSync(file, JSON.stringify(out, null, 1));
console.log(`wrote ${file}`);
