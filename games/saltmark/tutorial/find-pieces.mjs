// Which pieces the tutorial's lines name: the main capture's pad schedule replayed through romdev, and around every
// press the board's pieces read through the engine's `screen` command (a trader per post: Trader, Trader2 ... Trader118,
// post k is Trader<k+1>; a seal per route: Seal ... Seal43; an office per square: Office ... Office65). A numbered node is
// a slot, not an identity, so each press says which traders, seals and offices came and went, and the script's
// tracked targets are chosen from that. Runs on a GPU (through the GPU pool); writes out/tutorial/saltmark/pieces.json.
//
//   node games/saltmark/tutorial/find-pieces.mjs
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, ROOT } from '../../../tests/lib/romdev.mjs';
import { captures } from './script.mjs';

const cap = captures.main;
const OUT = join(ROOT, 'out/tutorial/saltmark');
mkdirSync(OUT, { recursive: true });
const name = (base, k) => (k ? `${base}${k + 1}` : base);
const GROUPS = { Trader: 118, Seal: 43, Office: 65 };
const all = Object.entries(GROUPS).flatMap(([b, n]) => Array.from({ length: n }, (_, k) => name(b, k)));

const h = await openCart(cap.app, { gpu: 'gl', seed: cap.seed ?? 1, tag: 'tut-saltmark-pieces' });
async function seen() {
  const nodes = [];
  for (let i = 0; i < all.length; i += 24) { /* (a few names a request: the channel caps a command's words) */
    const part = all.slice(i, i + 24), r = await h.command(`screen ${part.join(' ')}`);
    if (!r || !Array.isArray(r.nodes) || r.nodes.length !== part.length) throw new Error(`screen: ${JSON.stringify(r).slice(0, 300)}`);
    nodes.push(...r.nodes);
  }
  const vis = new Set(), box = {};
  nodes.forEach((n, i) => { if (n.error) throw new Error(`screen ${all[i]}: ${n.error}`); if (n.visible) { vis.add(all[i]); box[all[i]] = [n.x, n.y, n.w, n.h].map(Math.round); } });
  return { vis, box, path: nodes[1].path };
}
const diff = (a, b) => ({ came: [...b.vis].filter((x) => !a.vis.has(x)), went: [...a.vis].filter((x) => !b.vis.has(x)) });
const out = [];
try {
  await h.command('env ' + Object.entries(cap.env).map(([k, v]) => `${k}=${v}`).join(' '));
  let prev = null;
  for (let i = 0; i < cap.pad.length; i++) {
    const [f, b, len = 3] = cap.pad[i], next = i + 1 < cap.pad.length ? cap.pad[i + 1][0] : Infinity;
    const now = await h.now();
    /* the pieces are read only where the presses leave room (the reads take frames); a quick run of cursor steps is
     * read before its first press and after its last */
    let before = prev;
    if (f - now > 80) { await h.step(f - 60 - now); before = await seen(); }
    const s0 = await h.state();
    const between = prev && before ? diff(prev, before) : null;
    const at = await h.now();
    if (at >= f) throw new Error(`at frame ${at}, past the press at ${f}`);
    const room = next - f > 120;
    await h.timeline([{ frame: f, buttons: [b], until: f + len }], room ? f + 45 : f + len + 1);
    const after = room ? await seen() : before;
    const d = diff(before, after);
    const row = { frame: f, button: b, cursor: s0['sm.cursor'], kind: s0['sm.tkind'][s0['sm.cursor']], turn: s0['sm.turn'], others: between, press: d,
      boxes: Object.fromEntries(d.came.map((n) => [n, after.box[n]])) };
    out.push(row);
    console.log(`${f} ${b} cursor ${row.cursor} kind ${row.kind}: came ${d.came.join(' ') || '-'}; went ${d.went.join(' ') || '-'}` +
      (between && (between.came.length || between.went.length) ? `  | before it: came ${between.came.join(' ') || '-'}; went ${between.went.join(' ') || '-'}` : ''));
    prev = after;
  }
} finally { await h.close(); }
writeFileSync(join(OUT, 'pieces.json'), JSON.stringify(out, null, 1));
