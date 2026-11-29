// Where Sevenfold Vale's pieces are on the picture through a tutorial capture's replay, to pick the nodes its
// highlights follow (the engine's `screen` debug command). A building is a node of its own from the moment it is
// placed until it is upgraded (the upgrade is a new node), named Building, Building2, ... in the order they come, so
// the piece a line names is found by when it appears and where; the cursor's pieces (Marker, GhostLand, the ghosts) and
// the side pieces are fixed nodes. Runs on a GPU: start it through the GPU pool (never on this machine's GPU).
//
//   node games/sevenfoldvale/tutorial/pieces.mjs [--capture main] [--every 20] [--want <regex>] [--from <frame>]
//
// Replays the capture's pad schedule in ranges (as tools/tutorial/scenario.mjs check does) and, every --every frames
// where no press is due in the next few frames, lists the World's children (`tree`) and asks `screen` for their boxes.
// Writes out/tutorial/sevenfoldvale/pieces-<capture>.json: { names, born: {name: frame}, rows: [{ frame, state,
// boxes: { name: [x, y, w, h] } }] } (visible nodes only, drawable pixels). Each debug command takes a frame of its
// own, which is why samples keep clear of the presses; the replay's expect entries are checked, so a shifted replay
// cannot pass.
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart } from '../../../tests/lib/romdev.mjs';
import { loadScript, parseArgs, workDir } from '../../../tools/tutorial/lib/common.mjs';

const args = parseArgs();
const capName = args.capture || 'main';
const { captures } = await loadScript('sevenfoldvale');
const cap = captures[capName];
const every = +(args.every || 20);
// the pieces worth following (the rest of the World is the land and its decor)
// (--want: other node names, such as Hex for the land's hexes, each a node of its own until it is reshaped; --from: sample
// only from that frame on)
const WANT = new RegExp(args.want || '^(Building|Town|Marker|Pointer|GhostLand|Ghost|PathMarker|PowerAction|Taken|Boon|BoonOwner|Option|Paths)\\d*$');
const FROM = +(args.from || 0);
const PER = 32;
const STATE = ['sv.round', 'sv.phase', 'sv.turn', 'sv.decisions', 'sv.vp', 'sv.target'];

const tl = cap.pad.map(([frame, b, len = 3]) => ({ frame, buttons: [b], until: frame + len }));
const h = await openCart(cap.app, { gpu: args.gpu || cap.gpu || 'gl', seed: cap.seed ?? 1, tag: `tut-pieces-sv-${capName}` });
const rows = [], fails = [], born = {};
let names = [];
try {
  if (cap.env && Object.keys(cap.env).length) await h.command('env ' + Object.entries(cap.env).map(([k, v]) => `${k}=${v}`).join(' '));
  const expects = (cap.expect || []).map((e) => e.frame);
  let f = await h.now(), lastTree = -1e9;
  while (f < cap.frames) {
    const next = Math.min(cap.frames, expects.find((x) => x > f) ?? Infinity, f + every);
    const span = tl.filter((e) => e.frame >= f && e.frame < next);
    if (span.length) await h.timeline(span.map((e) => ({ ...e, until: Math.min(e.until, next) })), next);
    else await h.step(next - f);
    for (const e of tl) if (e.frame < next && e.until > next) e.frame = next;
    f = await h.now();
    if (f !== next) throw new Error(`replay: at frame ${f}, want ${next}`);
    for (const e of (cap.expect || []).filter((x) => x.frame === f)) {
      const s = await h.state();
      for (const [k, v] of Object.entries(e.state)) if (JSON.stringify(s[k]) !== JSON.stringify(v)) fails.push(`frame ${f}: ${k} ${JSON.stringify(s[k])}, want ${JSON.stringify(v)} (${e.why})`);
    }
    const calls = 1 + Math.ceil(Math.max(names.length, 60) / PER);
    const busy = tl.some((e) => e.until > f && e.frame <= f + calls + 3) || expects.some((x) => x > f && x <= f + calls + 3);
    if (busy || f >= cap.frames || f < FROM) continue;
    const st = await h.state();
    if (f - lastTree >= every * 3 || !names.length) {
      const t = await h.command('tree');
      const world = (t.children || []).find((c) => c.name === 'World') || t;
      names = [...new Set((world.children || []).map((c) => c.name).filter((n) => WANT.test(n)))];
      for (const n of names) if (!(n in born)) born[n] = f;
      lastTree = f;
    }
    const boxes = {};
    let drawn = null;
    for (let k = 0; k * PER < names.length; k++) {
      const r = await h.command(`screen ${names.slice(k * PER, (k + 1) * PER).join(' ')}`);
      if (drawn === null) drawn = r.drawn_frame;
      for (const n of r.nodes) if (!n.error && n.visible) boxes[n.node] = [n.x, n.y, n.w, n.h].map((x) => Math.round(x));
    }
    const state = Object.fromEntries(STATE.map((k) => [k, st[k]]));
    rows.push({ frame: drawn ?? f, state, boxes });
    f = await h.now();
  }
} finally { await h.close(); }
const out = join(workDir('sevenfoldvale'), `pieces-${capName}${args.want ? '-want' : ''}.json`);
writeFileSync(out, JSON.stringify({ capture: capName, names, born, rows }));
console.log(`${rows.length} samples, ${Object.keys(born).length} nodes seen -> ${out}`);
if (fails.length) { console.error(fails.join('\n')); process.exit(1); }
