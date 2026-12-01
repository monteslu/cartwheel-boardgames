// Wealdmark's wardens stand off the land, through romdev on GL and WebGPU, from native-scale 4K frames:
//
//   contrast  the lineup (WEALDMARK_LINEUP=<seat>: every one of the 25 tile kinds in a block at the table camera, that
//             seat's warden on each of its lanes, towns, chapels and meadows) is captured three ways: as drawn, as flat
//             magenta silhouettes (WEALDMARK_TEST_MASK=1: which pixels are a warden) and with no wardens
//             (WEALDMARK_TEST_NO_PAWNS=1: the tile under and round each one). For every warden (the game reports its box
//             on the canvas: wealdmark.lineup_box) the check takes, in CIE L*a*b*:
//               body  the median colour of the silhouette's core (eroded past the outline) as drawn
//               edge  the median colour of the silhouette's outer band (the outline) as drawn
//               tile  the median colour of the land in a ring round the silhouette, with no wardens drawn, on the
//                     warden's own tile only (the game reports each tile's corners: wealdmark.lineup_tile)
//             and needs body vs tile >= BODY_DE and edge vs tile >= EDGE_DE (CIE76 delta E; 2.3 is a just noticeable
//             difference, 10 a plain one, BODY_DE a strong one at a glance from the couch) for every seat on every tile
//             kind and feature (lane, town, chapel, meadow).
//             CONTROL that must fail: the old figures (WEALDMARK_TEST_OLD_PAWNS=1, the kit's colours, no outline).
//   colour blindness  each seat's body colour (the mean over all its wardens as drawn) through the Machado 2009
//             simulations of protanopia, deuteranopia and tritanopia (severity 1): every pair of seats stays >= CVD_DE apart.
//             CONTROL that must fail: the old figures' colours.
//   grounding the game measures every standing warden's lowest point against the top of its tile (wealdmark.floating: above
//             a five-hundredth of a tile). Must be 0 with wardens checked. CONTROL that must fail: WEALDMARK_TEST_LIFT=0.02.
//   cover     how much of a tile one warden covers (its silhouette's pixels over the tile's own; a tile takes at most one
//             warden in play, the lineup stands one on every segment), so a warden never hides what it claims: no warden
//             more than COVER_MAX.
//
// Frames and crops: out/gate/wealdmark-pawns/<gpu>-*.png (the lineup, close-ups at native scale, a late four-seat table).
//
//   node tests/wealdmark-pawns.mjs [--gpu gl|webgpu|gl,webgpu]
//   BG_CART_DIR=build/before-carts node tests/wealdmark-pawns.mjs --shots   (another build: the table frames only)
import { spawnSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'wealdmark-pawns', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const SHOTS_ONLY = process.argv.includes('--shots');
const TAG = process.env.BG_CART_DIR ? 'before-' : '';
const OUT = join(ROOT, 'out', 'gate', 'wealdmark-pawns');
mkdirSync(OUT, { recursive: true });
const BODY_DE = 35, EDGE_DE = 30, CVD_DE = 20, COVER_MAX = 0.2;
const TYPES = ['lane', 'town', 'meadow', 'chapel'];
const W = 3840, H = 2160;

// ── colour maths ──
const lin = (c) => { c /= 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; };
const LIN = Array.from({ length: 256 }, (_, i) => lin(i));
const unlin = (v) => { v = Math.min(1, Math.max(0, v)); return 255 * (v <= 0.0031308 ? 12.92 * v : 1.055 * v ** (1 / 2.4) - 0.055); };
function labLin(R, G, B) {
  const X = (0.4124 * R + 0.3576 * G + 0.1805 * B) / 0.95047, Y = 0.2126 * R + 0.7152 * G + 0.0722 * B, Z = (0.0193 * R + 0.1192 * G + 0.9505 * B) / 1.08883;
  const f = (t) => (t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116);
  const fx = f(X), fy = f(Y), fz = f(Z);
  return [116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)];
}
const lab = (r, g, b) => labLin(LIN[r], LIN[g], LIN[b]);
const dE = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
const median = (v) => { const s = [...v].sort((a, b) => a - b); return s.length ? s[s.length >> 1] : NaN; };
const medLab = (px) => [0, 1, 2].map((k) => median(px.map((p) => p[k])));
// Machado, Oliveira and Fernandes 2009, severity 1.0, on linear RGB
const CVD = {
  protanopia: [[0.152286, 1.052583, -0.204868], [0.114503, 0.786281, 0.099216], [-0.003882, -0.048116, 1.051998]],
  deuteranopia: [[0.367322, 0.860646, -0.227968], [0.280085, 0.672501, 0.047413], [-0.011820, 0.042940, 0.968881]],
  tritanopia: [[1.255528, -0.076749, -0.178779], [-0.078411, 0.930809, 0.147602], [0.004733, 0.691367, 0.303900]],
};
const simLab = (rgbLin, m) => { const o = m.map((r) => Math.min(1, Math.max(0, r[0] * rgbLin[0] + r[1] * rgbLin[1] + r[2] * rgbLin[2]))); return labLin(...o); };

function crop(im, out, x0, y0, w, h) { /* a native-scale crop */
  x0 = Math.max(0, Math.min(im.w - w, Math.round(x0))), y0 = Math.max(0, Math.min(im.h - h, Math.round(y0)));
  const b = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) b.set(im.rgba.subarray(((y0 + y) * im.w + x0) * 4, ((y0 + y) * im.w + x0 + w) * 4), y * w * 4);
  writePng(out, w, h, b);
}

let failed = 0;
const MISSING = new Set(); /* program states a frame asked for that the table lacks (those draws are skipped) */
async function noteMissing(h) { /* the engine's pipeline report: the states its draws asked for that no table has */
  const rep = await h.command('pipeline');
  if (!rep || typeof rep.missing_states !== 'string') throw new Error(`the pipeline reply has no missing_states (${JSON.stringify(rep).slice(0, 200)})`);
  for (const s of rep.missing_states.split('\n')) if (s.trim()) MISSING.add(s.trim());
}
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// one host per GPU: the lineup frames, switched by env between shots (a few frames each, one step a shot)
async function lineupFrames(gpu, old) {
  const h = await openCart('wealdmark_auto', { gpu, seed: null, tag: `pawns-${gpu}${old ? '-old' : ''}`, load: { preferredSize: { width: W, height: H } } });
  const frames = {};
  try {
    // every switch set before the game first reads it (romdev refuses a switch the run already read as unset)
    await h.command(`env BK_NO_HUD=1 WEALDMARK_TEST_OLD_PAWNS=${old ? 1 : 0} WEALDMARK_LINEUP=0 WEALDMARK_TEST_MASK=0 WEALDMARK_TEST_NO_PAWNS=0 WEALDMARK_TEST_LIFT=0`);
    await h.step(300 - h.frame);
    const shot = async (name, env) => {
      await h.command(`env ${env}`);
      await h.step(4);
      const file = join(OUT, `${TAG}${gpu}-${name}${old ? '-old' : ''}.png`);
      await h.shot(file);
      const st = await h.state();
      await noteMissing(h);
      return { file, im: readImage(file), st };
    };
    frames.none = await shot('lineup-none', 'WEALDMARK_LINEUP=1 WEALDMARK_TEST_MASK=0 WEALDMARK_TEST_NO_PAWNS=1 WEALDMARK_TEST_LIFT=0');
    for (let seat = 1; seat <= 4; seat++) {
      frames[`a${seat}`] = await shot(`lineup-${seat}`, `WEALDMARK_LINEUP=${seat} WEALDMARK_TEST_MASK=0 WEALDMARK_TEST_NO_PAWNS=0 WEALDMARK_TEST_LIFT=0`);
      frames[`k${seat}`] = await shot(`lineup-${seat}-mask`, `WEALDMARK_LINEUP=${seat} WEALDMARK_TEST_MASK=1 WEALDMARK_TEST_NO_PAWNS=0 WEALDMARK_TEST_LIFT=0`);
    }
    if (!old) frames.lift = await shot('lineup-lift', 'WEALDMARK_LINEUP=1 WEALDMARK_TEST_MASK=0 WEALDMARK_TEST_NO_PAWNS=0 WEALDMARK_TEST_LIFT=0.02');
  } finally { await h.close(); }
  return frames;
}

const isMask = (im, i) => im.rgba[i] > 180 && im.rgba[i + 1] < 90 && im.rgba[i + 2] > 180;

// every warden of one seat's lineup: body, edge, tile, cover
function measure(frames, seat) {
  const A = frames[`a${seat}`], K = frames[`k${seat}`], N = frames.none;
  const st = A.st, n = st['wealdmark.lineup_n'], box = st['wealdmark.lineup_box'], kind = st['wealdmark.lineup_kind'], type = st['wealdmark.lineup_type'];
  const sx = A.im.w / st['wealdmark.canvas'][0], sy = A.im.h / st['wealdmark.canvas'][1];
  const quad = st['wealdmark.lineup_tile'];
  const onTile = (k, x, y) => { /* inside tile k's quad on the canvas (pixels) */
    let inside = false;
    for (let a = 0, b = 3; a < 4; b = a++) {
      const xa = quad[k * 8 + a * 2] * sx, ya = quad[k * 8 + a * 2 + 1] * sy, xb = quad[k * 8 + b * 2] * sx, yb = quad[k * 8 + b * 2 + 1] * sy;
      if ((ya > y) !== (yb > y) && x < ((xb - xa) * (y - ya)) / (yb - ya) + xa) inside = !inside;
    }
    return inside;
  };
  const out = [], bodyAll = [];
  for (let i = 0; i < n; i++) {
    const pad = 24;
    const x0 = Math.max(0, Math.floor(box[4 * i] * sx) - pad), y0 = Math.max(0, Math.floor(box[4 * i + 1] * sy) - pad);
    const x1 = Math.min(A.im.w - 1, Math.ceil(box[4 * i + 2] * sx) + pad), y1 = Math.min(A.im.h - 1, Math.ceil(box[4 * i + 3] * sy) + pad);
    const w = x1 - x0 + 1, hh = y1 - y0 + 1;
    // the silhouette inside the box, and each pixel's distance (in steps) to the nearest non-silhouette pixel / to the silhouette
    const m = new Uint8Array(w * hh);
    for (let y = 0; y < hh; y++) for (let x = 0; x < w; x++) m[y * w + x] = isMask(K.im, ((y0 + y) * A.im.w + x0 + x) * 4) ? 1 : 0;
    const dist = (target) => { /* chessboard distance to the nearest pixel whose mask is `target` (two passes) */
      const d = new Float32Array(w * hh).fill(1e6);
      for (let k = 0; k < w * hh; k++) if (m[k] === target) d[k] = 0;
      for (let y = 0; y < hh; y++) for (let x = 0; x < w; x++) { const k = y * w + x; if (x) d[k] = Math.min(d[k], d[k - 1] + 1); if (y) d[k] = Math.min(d[k], d[k - w] + 1, x ? d[k - w - 1] + 1 : 1e6, x < w - 1 ? d[k - w + 1] + 1 : 1e6); }
      for (let y = hh - 1; y >= 0; y--) for (let x = w - 1; x >= 0; x--) { const k = y * w + x; if (x < w - 1) d[k] = Math.min(d[k], d[k + 1] + 1); if (y < hh - 1) d[k] = Math.min(d[k], d[k + w] + 1, x < w - 1 ? d[k + w + 1] + 1 : 1e6, x ? d[k + w - 1] + 1 : 1e6); }
      return d;
    };
    const inside = dist(0), outside = dist(1);
    const body = [], edge = [], tile = [], rgbBody = [];
    let sil = 0;
    for (let y = 0; y < hh; y++) for (let x = 0; x < w; x++) {
      const k = y * w + x, p = ((y0 + y) * A.im.w + x0 + x) * 4;
      if (m[k]) {
        sil++;
        if (inside[k] >= 7) { body.push(lab(A.im.rgba[p], A.im.rgba[p + 1], A.im.rgba[p + 2])); rgbBody.push([LIN[A.im.rgba[p]], LIN[A.im.rgba[p + 1]], LIN[A.im.rgba[p + 2]]]); }
        else if (inside[k] <= 2) edge.push(lab(A.im.rgba[p], A.im.rgba[p + 1], A.im.rgba[p + 2]));
      } else if (outside[k] >= 4 && outside[k] <= 16 && onTile(kind[i], x0 + x, y0 + y)) tile.push(lab(N.im.rgba[p], N.im.rgba[p + 1], N.im.rgba[p + 2]));
    }
    if (body.length < 20 || tile.length < 50) { out.push({ i, kind: kind[i], type: type[i], skipped: true }); continue; }
    const t = medLab(tile);
    out.push({ i, kind: kind[i], type: type[i], body: dE(medLab(body), t), edge: dE(medLab(edge), t), sil, box: [x0, y0, w, hh] });
    bodyAll.push(...rgbBody);
  }
  const mean = [0, 1, 2].map((k) => bodyAll.reduce((a, p) => a + p[k], 0) / Math.max(1, bodyAll.length));
  return { pawns: out, meanLin: mean };
}

function cvd(meanLin) { /* the smallest pairwise distance between seats, per simulation */
  const res = {};
  for (const [name, mat] of Object.entries({ normal: [[1, 0, 0], [0, 1, 0], [0, 0, 1]], ...CVD })) {
    let min = Infinity, pair = '';
    for (let a = 0; a < 4; a++) for (let b = a + 1; b < 4; b++) {
      const d = dE(simLab(meanLin[a], mat), simLab(meanLin[b], mat));
      if (d < min) min = d, pair = `${a + 1}-${b + 1}`;
    }
    res[name] = { min, pair };
  }
  return res;
}

function summarise(gpu, label, frames) {
  const seats = [1, 2, 3, 4].map((s) => measure(frames, s));
  let worst = { body: Infinity, edge: Infinity }, failsBody = 0, failsEdge = 0, pairs = 0, measured = 0, skipped = 0;
  const table = {};
  for (let s = 0; s < 4; s++) {
    for (const p of seats[s].pawns) {
      if (p.skipped) { skipped++; continue; }
      measured++;
      const key = `${s + 1}/${p.kind}/${TYPES[p.type]}`;
      const cur = table[key] || (pairs++, { body: Infinity, edge: Infinity });
      table[key] = { body: Math.min(cur.body, p.body), edge: Math.min(cur.edge, p.edge) };
      if (p.body < worst.body) worst.body = p.body, worst.bodyAt = key;
      if (p.edge < worst.edge) worst.edge = p.edge, worst.edgeAt = key;
      failsBody += p.body < BODY_DE, failsEdge += p.edge < EDGE_DE;
    }
  }
  const perSeatType = {};
  for (const [k, v] of Object.entries(table)) {
    const [s, , t] = k.split('/');
    const key = `seat ${s} ${t}`;
    const c = perSeatType[key] || { body: Infinity, edge: Infinity };
    perSeatType[key] = { body: Math.min(c.body, v.body), edge: Math.min(c.edge, v.edge) };
  }
  const kinds = new Set(Object.keys(table).map((k) => k.split('/')[1]));
  console.log(`${gpu} ${label}: ${measured} wardens measured (${skipped} hidden behind others), ${pairs} seat x tile kind x feature pairs over ${kinds.size} tile kinds; ` +
    `lowest body ${worst.body.toFixed(1)} (${worst.bodyAt}), lowest edge ${worst.edge.toFixed(1)} (${worst.edgeAt}); below the line: body ${failsBody}, edge ${failsEdge}`);
  console.log(`${gpu} ${label} per seat and feature (lowest body / edge): ` + Object.entries(perSeatType).sort().map(([k, v]) => `${k} ${v.body.toFixed(0)}/${v.edge.toFixed(0)}`).join(', '));
  const c = cvd(seats.map((s) => s.meanLin));
  console.log(`${gpu} ${label} seat colours as drawn, smallest pair distance: ` + Object.entries(c).map(([k, v]) => `${k} ${v.min.toFixed(1)} (seats ${v.pair})`).join(', '));
  // cover: each tile's silhouette pixels over its own area (the tile is about a fifth of the block's width a side)
  const cover = {};
  for (let s = 0; s < 4; s++) for (const p of seats[s].pawns) if (!p.skipped) { const k = `${s + 1}/${p.kind}/${TYPES[p.type]}`; cover[k] = Math.max(cover[k] || 0, p.sil); }
  return { seats, worst, failsBody, failsEdge, pairs, kinds: kinds.size, cvd: c, cover, table };
}

async function tableFrames(gpu) { /* a late four-seat table (HUD on, and off for the close-up), the self-playing cart */
  const h = await openCart('wealdmark_auto', { gpu, seed: null, tag: `pawns-table-${gpu}`, load: { preferredSize: { width: W, height: H } } });
  try {
    await h.command('env WEALDMARK_SEED=3 BK_NO_HUD=0 WEALDMARK_LINEUP=0 WEALDMARK_TEST_OLD_PAWNS=0 WEALDMARK_TEST_MASK=0 WEALDMARK_TEST_NO_PAWNS=0 WEALDMARK_TEST_LIFT=0');
    await h.step(3300 - h.frame);
    const file = join(OUT, `${TAG}${gpu}-table.png`);
    await h.shot(file);
    await h.command('env BK_NO_HUD=1');
    await h.step(2);
    const clean = join(OUT, `${TAG}${gpu}-table-clean.png`);
    await h.shot(clean);
    const st = await h.state();
    await noteMissing(h);
    const im = readImage(clean);
    crop(im, join(OUT, `${TAG}${gpu}-closeup.png`), W / 2 - 640, H / 2 - 360, 1280, 720);
    return { st };
  } finally { await h.close(); }
}

for (const gpu of gpusArg(process.argv)) {
  const t = await tableFrames(gpu);
  if (SHOTS_ONLY) continue;
  console.log(`${gpu} table: ${t.st['game.wardens_shown']} wardens standing, ${t.st['wealdmark.grounded_checked']} checked, ${t.st['wealdmark.floating']} floating, worst gap ${t.st['wealdmark.ground_gap_um']} millionths of a tile; figure ${JSON.stringify(t.st['wealdmark.fig_tris'])} triangles (standing, lying)`);
  check(t.st['wealdmark.grounded_checked'] > 0 && t.st['wealdmark.floating'] === 0, `${gpu} table: every warden stands on its tile (${t.st['wealdmark.floating']} of ${t.st['wealdmark.grounded_checked']} floating)`);
  const now = await lineupFrames(gpu, false);
  const r = summarise(gpu, 'new', now);
  check(r.kinds === 25 && r.failsBody === 0 && r.failsEdge === 0, `${gpu}: every seat on every tile kind and feature stands off the land (body >= ${BODY_DE}, edge >= ${EDGE_DE})`);
  check(Object.entries(r.cvd).every(([, v]) => v.min >= CVD_DE), `${gpu}: the four seats stay apart under protanopia, deuteranopia and tritanopia (>= ${CVD_DE})`);
  const g = now.a1.st;
  check(g['wealdmark.grounded_checked'] > 0 && g['wealdmark.floating'] === 0, `${gpu} lineup: ${g['wealdmark.grounded_checked']} wardens on their tiles, ${g['wealdmark.floating']} floating (worst gap ${g['wealdmark.ground_gap_um']})`);
  check(now.lift.st['wealdmark.floating'] > 0, `CONTROL ${gpu}: lifted wardens float (${now.lift.st['wealdmark.floating']} of ${now.lift.st['wealdmark.grounded_checked']})`);
  const covers = Object.entries(r.cover).map(([k, v]) => [k, v]);
  // a tile's own pixels: the block's tiles are alike in size; take the no-warden frame's tile area as the block's width over 5, squared, from the boxes' spread
  const xs = r.seats[0].pawns.filter((p) => !p.skipped).map((p) => p.box[0] + p.box[2] / 2);
  const tilePx = ((Math.max(...xs) - Math.min(...xs)) / 4.6) ** 2;
  const worstCover = covers.reduce((a, [k, v]) => (v / tilePx > a[1] ? [k, v / tilePx] : a), ['', 0]);
  console.log(`${gpu} cover: one warden hides at most ${(worstCover[1] * 100).toFixed(0)}% of a tile (seat/kind/feature ${worstCover[0]}), a tile about ${Math.round(Math.sqrt(tilePx))} px a side`);
  check(worstCover[1] <= COVER_MAX, `${gpu}: a warden leaves what it claims in sight (at most ${COVER_MAX * 100}% of a tile covered)`);
  const old = await lineupFrames(gpu, true);
  const o = summarise(gpu, 'old (control)', { ...old, none: now.none });
  check(o.failsBody + o.failsEdge > 0, `CONTROL ${gpu}: the old figures fall below the line (${o.failsBody} body, ${o.failsEdge} edge)`);
  check(Object.values(o.cvd).some((v) => v.min < CVD_DE), `CONTROL ${gpu}: the old figures' colours meet under some colour blindness (${Object.entries(o.cvd).map(([k, v]) => `${k} ${v.min.toFixed(1)}`).join(', ')})`);
  // close-ups at native scale: the lineup's middle, new and old
  for (const [name, f] of [['new', now.a3], ['old', old.a3]]) crop(f.im, join(OUT, `${gpu}-lineup-closeup-${name}.png`), W / 2 - 640, H / 2 - 360, 1280, 720);
  writeFileSync(join(OUT, `${gpu}-pawns.json`), JSON.stringify({ new: { worst: r.worst, cvd: r.cvd, table: r.table }, old: { worst: o.worst, cvd: o.cvd, table: o.table } }, null, 1));
}
check(!MISSING.size, `every program the frames asked for is in the table${MISSING.size ? ' (missing: ' + [...MISSING].join(', ') + ')' : ''}`);
process.exit(failed ? 1 : 0);
