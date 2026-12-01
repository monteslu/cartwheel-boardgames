// The map games' legibility over their painted maps (Saltmark, Worsted): the words on the board and the routes read
// against the map under them, measured at native scale, with controls that must fail.
//
//   node tests/map-legibility.mjs <game> [--gpu gl,webgpu] [--frames 900] [--out out/map-legibility] [--carts DIR] [--compare F] [--timing]
//   node tests/map-legibility.mjs <game> --routes-only [--board PNG]   (the board texture alone: no GPU)
//   node tests/map-legibility.mjs <game> --from-pictures [--gpu ..] [--frames ..] [--out DIR] [--compare F]   (a run's pictures again)
//
// Words: the game's self-playing cart runs through romdev (four computer seats) to each frame; the frame is taken with
// the HUD, then (one frame on, BK_NO_HUD=1) without it, then with it again (what moved between the two HUD frames is a
// piece in motion, not a word, and is left out). Where the two differ on the table is a word the HUD drew; under
// it, the frame without the HUD is the map it sits on. Each word's ink (its darkest or lightest pixels, whichever
// stands further from the map) is measured against every map pixel under it: the word passes when nine in ten of
// those pixels give at least 4.5:1 (WCAG text contrast) even before its outline is counted; with --compare (the old
// carts' run) a word under that must read no worse than it did. A light word on a thick dark outline of its own (a
// market's lines) is held to 4.5:1 against that outline. A word on a filled chip of its own (a level chip)
// reads against the chip, not the map: it is reported only. The outline is reported too. CONTROL: the same measure on a word
// repainted in a colour 1.6:1 from its map must fail.
// Routes: the board texture at its own size, along every route: the route's ink against the map beside it (14 to 22
// pixels out on its map's side or sides), nine in ten samples at least 3:1 (WCAG for graphics). CONTROL: a route inked in its own map's colour, lifted
// 10 %, must fail.
// Pictures: <out>/<gpu>-f<frame>-hud.png and -nohud.png, and <out>/<gpu>-f<frame>-words.png (each word boxed: green
// passes, red fails); findings in <out>/<game>.json.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';
import { ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const GAME = argv.find((a, i) => !a.startsWith('--') && !['--gpu', '--frames', '--out', '--carts', '--board', '--compare'].includes(argv[i - 1]));
if (!['saltmark', 'worsted'].includes(GAME)) { console.error('usage: map-legibility.mjs saltmark|worsted [--gpu gl,webgpu] [--frames N,...] [--out DIR] [--carts DIR] [--routes-only]'); process.exit(2); }
const OUT = resolve(ROOT, opt('--out', `out/map-legibility/${GAME}`));
mkdirSync(OUT, { recursive: true });
if (argv.includes('--carts')) process.env.BG_CART_DIR = resolve(opt('--carts'));
// --compare FILE: another run's findings (the old carts'), for the light words
const BEFORE = argv.includes('--compare') ? JSON.parse(readFileSync(resolve(opt('--compare')), 'utf8')) : null;
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const report = { game: GAME, words: [], routes: null };

// ── colour ───────────────────────────────────────────────────────────
const lin = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; };
const LIN = Float64Array.from({ length: 256 }, (_, v) => lin(v));
const lumOf = (r, g, b) => 0.2126 * LIN[r] + 0.7152 * LIN[g] + 0.0722 * LIN[b];
const ratio = (a, b) => (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
const pct = (arr, p) => { const s = Float64Array.from(arr).sort(); return s.length ? s[Math.min(s.length - 1, Math.floor(p * s.length))] : NaN; };

// ── words: the HUD frame against the frame without it ───────────────
/* every word the HUD drew over the table: blobs of changed pixels the size of a line of text */
export function findWords(A, B) {
  const { w, h } = A, diff = new Uint8Array(w * h);
  for (let i = 0; i < w * h; i++) {
    let d = 0;
    for (let k = 0; k < 3; k++) d = Math.max(d, Math.abs(A.rgba[i * 4 + k] - B.rgba[i * 4 + k]));
    diff[i] = d > 40 ? 1 : 0;
  }
  // join a word's letters: grow each changed pixel sideways (a gap between letters) and a little up and down
  const RX = Math.round(h * 0.008), RY = Math.round(h * 0.003), grown = new Uint8Array(w * h);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      if (!diff[y * w + x]) continue;
      for (let yy = Math.max(0, y - RY); yy <= Math.min(h - 1, y + RY); yy++)
        for (let xx = Math.max(0, x - RX); xx <= Math.min(w - 1, x + RX); xx++) grown[yy * w + xx] = 1;
    }
  const seen = new Int32Array(w * h).fill(-1), words = [];
  for (let s = 0; s < w * h; s++) {
    if (!grown[s] || seen[s] >= 0) continue;
    const stack = [s];
    seen[s] = words.length;
    let x0 = w, x1 = 0, y0 = h, y1 = 0, n = 0, px = [];
    while (stack.length) {
      const i = stack.pop(), x = i % w, y = (i - x) / w;
      x0 = Math.min(x0, x), x1 = Math.max(x1, x), y0 = Math.min(y0, y), y1 = Math.max(y1, y);
      if (diff[i]) n++, px.push(i);
      for (const j of [x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1])
        if (j >= 0 && grown[j] && seen[j] < 0) seen[j] = words.length, stack.push(j);
    }
    const bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    // a line of text on the table: 1.4 to 5 % of the frame tall, wider than tall, not a filled panel or button
    if (bh < h * 0.014 || bh > h * 0.05 || bw < bh * 1.2 || bw > w * 0.3 || n / (bw * bh) > 0.62) { words.push(null); continue; }
    words.push({ box: [x0, y0, bw, bh], px, fill: n / (bw * bh) });
  }
  return words.filter(Boolean);
}
/* a word's ink against the map under it (and its outline), as ratios */
export function measureWord(A, B, word) {
  const L = (img, i) => lumOf(img.rgba[i * 4], img.rgba[i * 4 + 1], img.rgba[i * 4 + 2]);
  const ground = word.px.map((i) => L(B, i)), drawn = word.px.map((i) => L(A, i)).sort((a, b) => a - b);
  const gMed = pct(ground, 0.5), k = Math.max(3, Math.floor(drawn.length * 0.08));
  const dark = drawn.slice(0, k).reduce((s, v) => s + v, 0) / k, light = drawn.slice(-k).reduce((s, v) => s + v, 0) / k;
  const ink = ratio(dark, gMed) >= ratio(light, gMed) ? dark : light, other = ink === dark ? light : dark;
  const per = ground.map((g) => ratio(ink, g));
  // the colour of the darkest drawn pixels: a name's ink is a near-neutral dark brown; a light word's thick outline is
  // a dark red (a market's lines, src/hud.c)
  const byL = word.px.map((i) => [L(A, i), i]).sort((a, b) => a[0] - b[0]).slice(0, k);
  const red = byL.reduce((acc, [, i]) => acc + A.rgba[i * 4] - A.rgba[i * 4 + 1], 0) / k;
  // how much of what was drawn is bright and strongly coloured: a filled chip of a seat's or an industry's colour
  let vivid = 0;
  for (const i of word.px) {
    const r = A.rgba[i * 4], g = A.rgba[i * 4 + 1], b = A.rgba[i * 4 + 2], mx = Math.max(r, g, b), mn = Math.min(r, g, b);
    if (mx > 115 && (mx - mn) / mx > 0.4) vivid++;
  }
  return { ink, outline: other, ground: gMed, p10: pct(per, 0.1), median: pct(per, 0.5), outlineRatio: ratio(ink, other), vivid: vivid / word.px.length, red };
}
/* the control: the same word with its ink repainted 1.6:1 from the map under it */
function faintCopy(A, B, word) {
  const C = { w: A.w, h: A.h, rgba: Uint8Array.from(A.rgba) };
  const m = measureWord(A, B, word), target = Math.max(0, (m.ground + 0.05) / 1.6 - 0.05);
  const v = Math.round(255 * (target <= 0.0031308 ? target * 12.92 : 1.055 * target ** (1 / 2.4) - 0.055));
  for (const i of word.px) C.rgba.set([v, v, v], i * 4);
  return C;
}
function boxPicture(A, rows, file) {
  const C = Uint8Array.from(A.rgba);
  for (const r of rows) {
    const [x0, y0, bw, bh] = r.box, col = r.ok ? [40, 220, 90] : [240, 40, 40];
    for (let x = x0 - 2; x <= x0 + bw + 1; x++) for (const y of [y0 - 2, y0 + bh + 1]) if (x >= 0 && y >= 0 && x < A.w && y < A.h) C.set(col, (y * A.w + x) * 4);
    for (let y = y0 - 2; y <= y0 + bh + 1; y++) for (const x of [x0 - 2, x0 + bw + 1]) if (x >= 0 && y >= 0 && x < A.w && y < A.h) C.set(col, (y * A.w + x) * 4);
  }
  writePng(file, A.w, A.h, C);
}
export function judgeWords(A, B, tag) {
  const words = findWords(A, B), rows = [];
  for (const wd of words) {
    const m = measureWord(A, B, wd);
    // a name: dark ink with a thin pale outline, straight on the map; anything else (light ink on a dark outline, or a
    // word on a filled chip of its own: more than half its box drawn) carries its own ground
    rows.push({ tag, box: wd.box, ...m, fill: wd.fill, dark: m.ink < m.ground && wd.fill < 0.5 && m.vivid < 0.2 && m.red < 30, ok: m.p10 >= 4.5 });
  }
  return { words, rows };
}

// ── routes: the board texture ───────────────────────────────────────
function routeSamples(map, W, H) {
  const KX = W / map.board.w, KZ = H / map.board.d, px = ([x, z]) => [(x + map.board.w / 2) * KX, (z + map.board.d / 2) * KZ];
  const out = [];
  const add = (pts, name, keep, sides = [1, -1]) => { // a sample every 6 pixels of the line's length; `sides`: where its map is
    let carry = 3;
    for (let i = 1; i < pts.length; i++) {
      const [ax, ay] = pts[i - 1], [bx, by] = pts[i], L = Math.hypot(bx - ax, by - ay);
      if (L < 1e-6) continue;
      for (let t = carry; t < L; t += 6) {
        const x = ax + ((bx - ax) * t) / L, y = ay + ((by - ay) * t) / L;
        if (keep(x, y)) out.push({ name, x, y, nx: -(by - ay) / L, ny: (bx - ax) / L, sides });
        carry = t + 6 - L;
      }
      if (carry < 0) carry = 0;
    }
  };
  if (map.routes) { // Saltmark: route polylines; skip the stretch round each post and town
    const marks = [...map.routes.flatMap((r) => r.posts.map(px).map((p) => [...p, 18])), ...map.towns.map((t) => [...px([t.x, t.z]), 40])];
    for (const r of map.routes) add(r.poly.map(px), `${map.towns[r.a].name}-${map.towns[r.b].name}`, (x, y) => marks.every(([mx, my, rr]) => Math.hypot(x - mx, y - my) > rr));
  } else { // Worsted: straight lines between blocks, the build spot left out
    const P = map.places;
    for (const l of map.lines) {
      const a = P[l.a], b = P[l.b], A = px([a.x, a.z]), B = px([b.x, b.z]), M = px(l.mid);
      const inBlock = (x, y) => P.some((p) => { const [cx, cy] = px([p.x, p.z]); return Math.abs(x - cx) < (p.w / 2) * KX + 36 && Math.abs(y - cy) < (p.h / 2) * KZ + 36; }); // any plate, with room beside it
      const keep = (x, y) => !inBlock(x, y) && Math.hypot(x - M[0], y - M[1]) > 34;
      if (l.canal && l.rail) { // two lines side by side, 12 pixels each way (make-textures.mjs): each read against the map on its own outer side
        const L = Math.hypot(B[0] - A[0], B[1] - A[1]), nx = -(B[1] - A[1]) / L, ny = (B[0] - A[0]) / L, o = (p, k) => [p[0] + nx * k, p[1] + ny * k];
        add([o(A, 12), o(B, 12)], `${a.name}-${b.name} canal`, keep, [1]);
        add([o(A, -12), o(B, -12)], `${a.name}-${b.name} railway`, keep, [-1]);
      } else add([A, B], `${a.name}-${b.name}`, keep);
    }
  }
  return out;
}
export function judgeRoutes(img, map, inkShift = null) {
  const { w, h, rgba } = img, L = (x, y) => { x = Math.round(x), y = Math.round(y); if (x < 0 || y < 0 || x >= w || y >= h) return NaN; const i = (y * w + x) * 4; return lumOf(rgba[i], rgba[i + 1], rgba[i + 2]); };
  const per = new Map();
  for (const s of routeSamples(map, w, h)) {
    let ink = Infinity;
    for (let a = -9; a <= 9; a++) for (let b = -7; b <= 7; b++) ink = Math.min(ink, L(s.x + s.ny * a + s.nx * b, s.y - s.nx * a + s.ny * b)); // along the route (a dash and its gap) and across its casing
    const side = [14, 18, 22].flatMap((o) => s.sides.map((k) => L(s.x + s.nx * o * k, s.y + s.ny * o * k))).filter((v) => !Number.isNaN(v));
    if (!side.length) continue;
    const g = pct(side, 0.5); // the map beside it: the middle of the samples 14 to 22 pixels out on its map's side or sides
    const inkL = inkShift ? Math.min(1, g * inkShift) : ink;
    if (!per.has(s.name)) per.set(s.name, []);
    per.get(s.name).push(ratio(inkL, g));
    if (process.env.MAPLEG_DEBUG === s.name) console.log(Math.round(s.x), Math.round(s.y), inkL.toFixed(3), g.toFixed(3), side.map((v) => v.toFixed(2)).join(" "));
  }
  if (process.env.MAPLEG_DEBUG) for (const [n, rs] of per) if (n === process.env.MAPLEG_DEBUG) console.log(rs.map((v) => v.toFixed(1)).join(" "));
  const rows = [...per].map(([name, rs]) => ({ name, n: rs.length, p10: pct(rs, 0.1), median: pct(rs, 0.5) }));
  return rows.map((r) => ({ ...r, ok: r.p10 >= 3 }));
}

// one frame's three pictures (with the HUD, without, with it again) judged
function judgeFrame(gpu, f, era = '') {
  const fa = join(OUT, `${gpu}-f${f}-hud.png`), fb = join(OUT, `${gpu}-f${f}-nohud.png`), fc = join(OUT, `${gpu}-f${f}-hud2.png`);
    const A = readImage(fa), B = readImage(fb), A2 = readImage(fc);
    // what moved between the two frames with the HUD (a trader in flight, a pulsing light) is not a word
    const moving = (wd) => wd.px.filter((i) => Math.max(...[0, 1, 2].map((k) => Math.abs(A.rgba[i * 4 + k] - A2.rgba[i * 4 + k]))) > 40).length > wd.px.length * 0.2;
    const found = judgeWords(A, B, `${gpu} f${f}`), keep = found.words.map((wd) => !moving(wd));
    const words = found.words.filter((_, k) => keep[k]), rows = found.rows.filter((_, k) => keep[k]);
    console.log(`     ${gpu} frame ${f}: ${found.words.length - words.length} changed areas left out as moving pieces`);
    report.words.push(...rows);
    boxPicture(A, rows, join(OUT, `${gpu}-f${f}-words.png`));
    // every word passes at 4.5:1 to the map under it. With --compare (the old carts' run of the same frames) a word under
    // that passes when it reads no worse than it did (as clear as before, or clearer): a name standing over a town's
    // buildings, a market's light words on their dark outline, a level chip. Without it, the names (dark ink, no chip
    // of their own) are judged and the rest only reported.
    for (const r of rows) {
      const old = BEFORE && BEFORE.words.find((o) => o.tag === r.tag && Math.abs(o.box[0] - r.box[0]) < 6 && Math.abs(o.box[1] - r.box[1]) < 6);
      r.before = old ? old.p10 : null;
      r.chip = r.fill >= 0.5 || r.vivid >= 0.2; // a word on a filled chip of its own reads against its chip, which the map does not touch: reported only
      // a light word on a thick dark outline of its own reads against that outline: 4.5:1 there (WCAG counts a halo)
      r.outlined = !r.dark && !r.chip && r.red >= 30;
      r.ok = r.p10 >= 4.5 || r.chip || (r.outlined ? r.outlineRatio >= 4.5 : BEFORE ? !!old && r.p10 >= old.p10 - 0.1 : !r.dark);
      if (r.p10 < 4.5) console.log(`     ${gpu} frame ${f}: ${r.dark ? 'a name' : r.chip ? 'a word on its own chip' : 'a word on its own outline'} at ${r.box.join(',')}: ${r.p10.toFixed(2)}:1${r.outlined ? ` to the map, ${r.outlineRatio.toFixed(2)}:1 to its outline` : ''}${BEFORE ? ` (before: ${old ? old.p10.toFixed(2) + ':1' : 'not found'})` : ''}${r.ok ? '' : '  FAIL'}`);
    }
    const dark = rows.filter((r) => r.dark), under = rows.filter((r) => r.p10 < 4.5);
    const bad = rows.filter((r) => !r.ok), worst = dark.length ? dark.reduce((a, b) => (b.p10 < a.p10 ? b : a)) : null;
    check(dark.length >= 10 && !bad.length, `${gpu} frame ${f}${era}: ${rows.length} words (${dark.length} of them names), ${rows.length - under.length} at 4.5:1 or more to the map${BEFORE ? `, the ${under.length} under it no worse than before` : ''}; the weakest name ${worst ? worst.p10.toFixed(2) : '-'}:1 (outline ${worst ? worst.outlineRatio.toFixed(2) : '-'}:1)${bad.length ? `; failing at ${bad.map((r) => r.box.slice(0, 2).join(',')).join(' ')}` : ''}`);
    if (words.length) {
      const wd = words.reduce((a, b) => (b.px.length > a.px.length ? b : a));
      const C = faintCopy(A, B, wd), m = measureWord(C, B, wd);
      check(m.p10 < 4.5, `CONTROL ${gpu} frame ${f}: the word at ${wd.box.slice(0, 2).join(',')} repainted 1.6:1 from its map measures ${m.p10.toFixed(2)}:1 and fails`);
    }
}

// ── the runs ─────────────────────────────────────────────────────────
const map = JSON.parse(readFileSync(join(ROOT, 'games', GAME, 'data', 'map.json'), 'utf8'));
const board = readImage(opt('--board') ? resolve(opt('--board')) : join(ROOT, 'games', GAME, 'assets', 'textures', 'board.png'));
{
  const rows = judgeRoutes(board, map);
  report.routes = rows;
  const bad = rows.filter((r) => !r.ok), worst = rows.reduce((a, b) => (b.p10 < a.p10 ? b : a));
  check(rows.length > 10 && !bad.length, `routes: ${rows.length} measured on the ${board.w} x ${board.h} board, the weakest ${worst.name} ${worst.p10.toFixed(2)}:1 (nine in ten samples), median of medians ${pct(rows.map((r) => r.median), 0.5).toFixed(2)}:1${bad.length ? `; under 3:1: ${bad.map((r) => `${r.name} ${r.p10.toFixed(2)}`).join(', ')}` : ''}`);
  const ctl = judgeRoutes(board, map, 1.1);
  check(ctl.every((r) => !r.ok), `CONTROL routes inked in their own map's colour lifted 10 %: ${ctl.filter((r) => !r.ok).length} of ${ctl.length} fail`);
}
if (argv.includes('--from-pictures')) { // the pictures a run left in --out, judged again (no GPU)
  for (const gpu of opt('--gpu', 'gl,webgpu').split(',')) for (const f of opt('--frames', '900').split(',').map(Number)) judgeFrame(gpu, f);
} else if (!argv.includes('--routes-only')) {
  if (!process.env.CW_GPU_SUITE_INNER) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), `${GAME}-map-legibility`, process.execPath, ...process.argv.slice(1)],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    process.exit(r.status ?? 1);
  }
  const { openCart } = await import('./lib/romdev.mjs');
  const GPUS = opt('--gpu', 'gl,webgpu').split(',');
  const FRAMES = opt('--frames', '900').split(',').map(Number);
  const SW = GAME.toUpperCase();
  for (const gpu of GPUS) {
    const h = await openCart(`${GAME}_auto`, { gpu, seed: 1, tag: `${gpu}-legibility`, load: { preferredSize: { width: 1920, height: 1080 } } });
    try {
      await h.command(`env ${SW}_SEATS=c1,c2,c0,c1 ${SW}_SEED=5`, 4);
      for (const f of FRAMES) {
        const now = await h.now();
        if (f > now) await h.step(f - now);
        const st = await h.state(), era = st['wo.era'] !== undefined ? ` (${st['wo.era'] ? 'railway' : 'canal'} era, round ${st['wo.round']})` : st['sm.round'] !== undefined ? ` (round ${st['sm.round']})` : '';
        const fa = join(OUT, `${gpu}-f${f}-hud.png`), fb = join(OUT, `${gpu}-f${f}-nohud.png`);
        await h.shot(fa);
        await h.command('env BK_NO_HUD=1', 1);
        await h.shot(fb);
        await h.command('env BK_NO_HUD=0', 1);
        const fc = join(OUT, `${gpu}-f${f}-hud2.png`);
        await h.shot(fc);
        judgeFrame(gpu, f, era);
      }
      if (argv.includes('--timing')) { // the frame time over 120 frames of play on this GPU (romdev's timing span)
        const t = await h.timing({ warmup: 30, frames: 120 });
        report.timing = { ...(report.timing || {}), [gpu]: t };
        console.log(`     ${gpu} timing: ${JSON.stringify(t).slice(0, 700)}`);
      }
    } finally {
      await h.close();
    }
  }
}
writeFileSync(join(OUT, `${GAME}.json`), JSON.stringify(report, null, 1));
console.log(failed ? `${failed} FAILED` : 'all passed');
process.exit(failed ? 1 : 0);
