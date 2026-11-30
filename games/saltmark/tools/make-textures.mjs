#!/usr/bin/env node
// Saltmark art: every texture the game loads, drawn here from the board (data/map.json, made by tools/gen-map.mjs),
// Natural Earth's coast, lakes and rivers, ETOPO 2022's land height and sea depth (games/common/geo/geo.mjs fetches both,
// checked by sha256), shapes and noise (Node only; ImageMagick sets the chart's words in Cinzel, tools/fonts).
//
//   node games/saltmark/tools/make-textures.mjs      writes games/saltmark/assets/textures/*.png
//
// board.png   the sea chart: the sea tinted by depth with water-lines along the coast, waves and rhumb lines; the land by
//             height with relief shaded from the north-west, woods, marsh, lakes and rivers; the coast inked; the seas
//             named, a compass rose, a cartouche with a scale of sea leagues and a border graduated in degrees; the
//             routes (roads on land, sea lanes over water), a socket for every trading post, each town's seal, its row
//             of office squares (pips: the rank each needs) and its ability badge (world x -11..11, z -6.2..6.2 on
//             2048 x 1154 pixels; src/layout.h uses the same numbers)
// table.png   the oak of the table
// icons.png   the HUD's 2D art: the five ability emblems, a trader, an office (256 px cells; src/view.c names the cells)
import { deflateSync } from 'node:zlib';
import { mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadData, fillPolygons, loadRelief, edgeDistance, lineDistance } from '../../common/geo/geo.mjs';
import { hillshade, blurGrid, drawText, compassRose, cartouche, graduatedBorder, tree, marsh, wave } from '../../common/geo/mapart.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'textures');
const MAP = JSON.parse(readFileSync(join(HERE, '..', 'data', 'map.json'), 'utf8'));
mkdirSync(OUT, { recursive: true });

// ── PNG writer ──────────────────────────────────────────────────────
const CRC = new Uint32Array(256).map((_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
const crc32 = (buf) => {
  let c = 0xffffffff;
  for (const b of buf) c = CRC[(c ^ b) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
};
const chunk = (type, data) => {
  const out = Buffer.alloc(12 + data.length);
  out.writeUInt32BE(data.length, 0);
  out.write(type, 4, 'ascii');
  data.copy(out, 8);
  out.writeUInt32BE(crc32(out.subarray(4, 8 + data.length)), 8 + data.length);
  return out;
};
const srgb2lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
const lin2srgb = (c) => { c = Math.max(0, Math.min(1, c)); return c <= 0.0031308 ? c * 12.92 : 1.055 * c ** (1 / 2.4) - 0.055; };
export function writePng(path, img, ktx) {
  const { w, h, px } = img;
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = 0; y < h; y++) {
    raw[y * (w * 4 + 1)] = 0;
    for (let i = 0; i < w * 4; i++) {
      const v = px[y * w * 4 + i];
      raw[y * (w * 4 + 1) + 1 + i] = Math.max(0, Math.min(255, Math.round((i & 3) === 3 ? v * 255 : lin2srgb(v) * 255)));
    }
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; ihdr[9] = 6;
  const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
    chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
  writeFileSync(path, png);
  if (ktx) writeFileSync(`${path}.cwimport`, 'texture.format = ktx2\ntexture.mode = uastc\ntexture.color = srgb\n');
  else rmSync(`${path}.cwimport`, { force: true });
  console.log(`${path.split('/').pop()} ${w}x${h} ${png.length} bytes`);
}
const hex = (h, a = 1) => [srgb2lin(((h >> 16) & 255) / 255), srgb2lin(((h >> 8) & 255) / 255), srgb2lin((h & 255) / 255), a];
const mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);
const shade = (c, k) => [c[0] * k, c[1] * k, c[2] * k, c[3]];

// ── noise ───────────────────────────────────────────────────────────
function hash2(x, y, seed) {
  let h = Math.imul(x | 0, 374761393) + Math.imul(y | 0, 668265263) + Math.imul(seed, 2147483647);
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}
function vnoise(x, y, seed) {
  const xi = Math.floor(x), yi = Math.floor(y), xf = x - xi, yf = y - yi;
  const s = (t) => t * t * (3 - 2 * t);
  const a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed), c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
  return a + (b - a) * s(xf) + (c - a) * s(yf) + (a - b - c + d) * s(xf) * s(yf);
}
function fbm(x, y, seed, oct = 5) {
  let v = 0, amp = 0.5, f = 1;
  for (let o = 0; o < oct; o++) { v += amp * vnoise(x * f, y * f, seed + o * 17); f *= 2; amp *= 0.5; }
  return v;
}

// ── shapes, antialiased by distance ─────────────────────────────────
function image(w, h, fill = [0, 0, 0, 0]) {
  const px = new Float32Array(w * h * 4);
  for (let i = 0; i < w * h; i++) px.set(fill, i * 4);
  return { w, h, px };
}
function blend(img, x, y, c, a) {
  if (a <= 0 || x < 0 || y < 0 || x >= img.w || y >= img.h) return;
  const i = (y * img.w + x) * 4, p = img.px;
  const sa = c[3] * Math.min(1, a), da = p[i + 3], oa = sa + da * (1 - sa);
  for (let k = 0; k < 3; k++) p[i + k] = oa > 0 ? (c[k] * sa + p[i + k] * da * (1 - sa)) / oa : 0;
  p[i + 3] = oa;
}
function paint(img, bbox, sdf, col, soft = 1) {
  const [x0, y0, x1, y1] = bbox.map(Math.round);
  for (let y = Math.max(0, y0 - 2); y < Math.min(img.h, y1 + 2); y++)
    for (let x = Math.max(0, x0 - 2); x < Math.min(img.w, x1 + 2); x++) {
      const d = sdf(x + 0.5, y + 0.5);
      const a = Math.max(0, Math.min(1, 0.5 - d / soft));
      if (a > 0) blend(img, x, y, typeof col === 'function' ? col(x + 0.5, y + 0.5) : col, a);
    }
}
const circle = (img, cx, cy, r, col, soft) => paint(img, [cx - r, cy - r, cx + r, cy + r], (x, y) => Math.hypot(x - cx, y - cy) - r, col, soft);
const ring = (img, cx, cy, r, t, col) => paint(img, [cx - r - t, cy - r - t, cx + r + t, cy + r + t], (x, y) => Math.abs(Math.hypot(x - cx, y - cy) - r) - t / 2, col);
function rbox(img, cx, cy, hw, hh, r, col, soft = 1) {
  paint(img, [cx - hw, cy - hh, cx + hw, cy + hh], (x, y) => {
    const u = Math.abs(x - cx) - hw + r, v = Math.abs(y - cy) - hh + r;
    return Math.hypot(Math.max(u, 0), Math.max(v, 0)) + Math.min(Math.max(u, v), 0) - r;
  }, col, soft);
}
function segDist(x, y, ax, ay, bx, by) {
  const px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay;
  const t = Math.max(0, Math.min(1, (px * dx + py * dy) / (dx * dx + dy * dy || 1)));
  return Math.hypot(px - dx * t, py - dy * t);
}
const line = (img, ax, ay, bx, by, t, col) => paint(img, [Math.min(ax, bx) - t, Math.min(ay, by) - t, Math.max(ax, bx) + t, Math.max(ay, by) + t],
  (x, y) => segDist(x, y, ax, ay, bx, by) - t / 2, col);
function poly(img, pts, col, soft) {
  const xs = pts.map((p) => p[0]), ys = pts.map((p) => p[1]);
  paint(img, [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)], (x, y) => {
    let d = Infinity, inside = false;
    for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
      const [xi, yi] = pts[i], [xj, yj] = pts[j];
      d = Math.min(d, segDist(x, y, xi, yi, xj, yj));
      if ((yi > y) !== (yj > y) && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) inside = !inside;
    }
    return inside ? -d : d;
  }, col, soft);
}
const stroke = (img, pts, t, col) => { for (let i = 1; i < pts.length; i++) line(img, pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], t, col); };

// ── the ability emblems (src/view.c and the board use the same order) ─────
// 0 actions: an hourglass; 1 income: a coin purse; 2 rank: a wax seal; 3 moves: a cart wheel; 4 network: three linked rings
export function emblem(img, k, cx, cy, s, col) {
  if (k === 0) {
    poly(img, [[cx - s * 0.55, cy - s * 0.8], [cx + s * 0.55, cy - s * 0.8], [cx + s * 0.08, cy], [cx + s * 0.55, cy + s * 0.8], [cx - s * 0.55, cy + s * 0.8], [cx - s * 0.08, cy]], col);
    line(img, cx - s * 0.7, cy - s * 0.88, cx + s * 0.7, cy - s * 0.88, s * 0.16, col);
    line(img, cx - s * 0.7, cy + s * 0.88, cx + s * 0.7, cy + s * 0.88, s * 0.16, col);
  } else if (k === 1) {
    circle(img, cx, cy + s * 0.25, s * 0.62, col);
    poly(img, [[cx - s * 0.3, cy - s * 0.3], [cx + s * 0.3, cy - s * 0.3], [cx + s * 0.5, cy - s * 0.8], [cx - s * 0.5, cy - s * 0.8]], col);
    line(img, cx - s * 0.38, cy - s * 0.38, cx + s * 0.38, cy - s * 0.38, s * 0.12, hex(0x000000, 0.35));
  } else if (k === 2) {
    const pts = [];
    for (let i = 0; i < 24; i++) { const a = (i / 24) * Math.PI * 2, r = s * (i % 2 ? 0.78 : 0.88); pts.push([cx + Math.cos(a) * r, cy + Math.sin(a) * r]); }
    poly(img, pts, col);
    ring(img, cx, cy, s * 0.5, s * 0.1, hex(0x000000, 0.3));
    poly(img, [[cx, cy - s * 0.32], [cx + s * 0.28, cy + s * 0.22], [cx - s * 0.28, cy + s * 0.22]], hex(0x000000, 0.3));
  } else if (k === 3) {
    ring(img, cx, cy, s * 0.72, s * 0.2, col);
    circle(img, cx, cy, s * 0.18, col);
    for (let i = 0; i < 8; i++) { const a = (i / 8) * Math.PI * 2; line(img, cx, cy, cx + Math.cos(a) * s * 0.7, cy + Math.sin(a) * s * 0.7, s * 0.1, col); }
  } else {
    for (const [dx, dy] of [[-0.42, 0.3], [0.42, 0.3], [0, -0.38]]) ring(img, cx + dx * s, cy + dy * s, s * 0.38, s * 0.16, col);
  }
}

// ── the board ──────────────────────────────────────────────────────
const BW = 2048, BH = Math.round((2048 * MAP.board.d) / MAP.board.w), KX = BW / MAP.board.w, KZ = BH / MAP.board.d;
const wx = (x) => (x + MAP.board.w / 2) * KX, wz = (z) => (z + MAP.board.d / 2) * KZ;
const P = MAP.proj;
export const RANK_FACE = [0, 0xf3ead2, 0xe6cf98, 0xd9b0a0, 0xb9c4cc];
const INK = 0x3a2a1c;
const SLOT = 0.38; // an office square's side (gen-map.mjs, src/layout.h LY_SLOT)

// the relief grid (ETOPO 2022 at one arc-minute) and the place the chart's words are set in
const RELIEF = { lon: [-4, 34], lat: [49.5, 62], stride: 4, sha: '6f20a3769ce693872da332ed5650e40911e0e3833e3960ae172edbace26f755b' };
const CINZEL = join(HERE, 'fonts', 'Cinzel.ttf');
// the chart's palette: sea by depth, land by height, inks
const SEA = [[0, 0xb4cfc2], [25, 0x9fc0b6], [80, 0x82aab0], [200, 0x72a0aa], [500, 0x6592a0]];
const LAND = [[0, 0xd5cc9a], [60, 0xd9c99a], [200, 0xd2b98a], [500, 0xc6a87e], [900, 0xb79c80], [1400, 0xb8aa98], [1900, 0xdcd6ca]];
const ramp = (stops, v) => {
  if (v <= stops[0][0]) return hex(stops[0][1]);
  for (let k = 1; k < stops.length; k++) if (v <= stops[k][0]) return mix(hex(stops[k - 1][1]), hex(stops[k][1]), (v - stops[k - 1][0]) / (stops[k][0] - stops[k - 1][0]));
  return hex(stops[stops.length - 1][1]);
};

function board() {
  const img = image(BW, BH, [0, 0, 0, 1]);
  const lonAt = (px) => P.lon0 + (px / KX - MAP.board.w / 2 - P.ox) / (P.kx * P.scale);
  const latAt = (py) => P.lat1 - (py / KZ - MAP.board.d / 2 - P.oz) / P.scale;
  // the land: Natural Earth's polygons filled by scanlines (even-odd per feature); the lakes the same way
  const toPx = (lon, lat) => [(P.ox + (lon - P.lon0) * P.kx * P.scale + MAP.board.w / 2) * KX, (P.oz + (P.lat1 - lat) * P.scale + MAP.board.d / 2) * KZ];
  const grid = fillPolygons(BW, BH, loadData('land50'), toPx, () => 1);
  const lakes = fillPolygons(BW, BH, loadData('lakes50'), toPx, () => 1);
  const mask = new Uint8Array(BW * BH), water = new Uint8Array(BW * BH);
  for (let i = 0; i < BW * BH; i++) { mask[i] = grid[i] > 0 ? 1 : 0; water[i] = !mask[i] || lakes[i] > 0 ? 1 : 0; }
  // height (metres, negative under the sea) at every pixel, a little softened so the shading reads as relief, not noise
  const relief = loadRelief(RELIEF);
  let Z = new Float32Array(BW * BH);
  for (let y = 0; y < BH; y++) { const la = latAt(y + 0.5); for (let x = 0; x < BW; x++) Z[y * BW + x] = relief.at(lonAt(x + 0.5), la); }
  Z = blurGrid(BW, BH, Z, 1, 2);
  const mx = (y) => (111320 * Math.cos((latAt(y) * Math.PI) / 180)) / (P.kx * P.scale * KX); // metres a pixel, across
  const my = 110540 / (P.scale * KZ);
  const lit = hillshade(BW, BH, Z, mx, my, 6);
  // how far each pixel is from the coast (either side) and from the game's own marks (routes, towns, office rows)
  const coast = edgeDistance(BW, BH, water, 90);
  const routePx = MAP.routes.map((r) => r.poly.map(([x, z]) => [wx(x), wz(z)]));
  const clear = lineDistance(BW, BH, routePx, 60);
  for (const t of MAP.towns) {
    const cx = wx(t.x), cy = wz(t.z), sw = (SLOT * KX) / 2, n = t.slotAt.length;
    const rx0 = wx(t.slotAt[0][0]) - sw - 6, rx1 = wx(t.slotAt[n - 1][0]) + sw + 6, ry = wz(t.slotAt[0][1]);
    for (let y = Math.max(0, Math.floor(cy - 90)); y < Math.min(BH, cy + 90); y++)
      for (let x = Math.max(0, Math.floor(Math.min(cx, rx0) - 90)); x < Math.min(BW, Math.max(cx, rx1) + 90); x++) {
        const dTown = Math.hypot(x - cx, y - cy) - 30;
        const dRow = Math.hypot(Math.max(rx0 - x, 0, x - rx1), Math.max(ry - sw - 6 - y, 0, y - ry - sw - 6));
        const i = y * BW + x;
        clear[i] = Math.min(clear[i], Math.max(0, dTown), dRow);
      }
  }
  // the ground: sea tinted by depth with pale shallows and engraved water-lines along the coast; land by height with
  // the relief shaded from the north-west; both on a mottled paper
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const i = y * BW + x, z = Z[i], d = coast[i], paper = 0.95 + 0.1 * fbm(x / 140, y / 140, 7, 5) + 0.035 * (fbm(x / 5, y / 5, 3, 2) - 0.5);
      let col;
      if (water[i]) {
        const lake = mask[i];
        const depth = lake ? 15 : Math.max(2, -z);
        col = ramp(SEA, depth);
        col = mix(col, hex(0xc4d8c8), Math.exp(-d / 9) * 0.45); // the shallows along the shore
        // water-lining: thin lines following the coast, wider apart and fainter going out
        if (!lake) for (const [at, a] of [[4.5, 0.3], [9, 0.24], [14.5, 0.18], [21, 0.13], [28.5, 0.09], [37, 0.06]]) {
          const k = Math.max(0, 1 - Math.abs(d - at) / 0.75);
          if (k > 0) col = mix(col, hex(0x2e5462), k * a);
        }
      } else {
        const h = Math.max(0, z);
        col = ramp(LAND, h);
        col = mix(col, hex(0xc9c48c), Math.max(0, fbm(x / 70, y / 70, 21, 4) - 0.5) * 0.5); // meadow patches
        const s = lit[i], near = Math.max(0, 1 - clear[i] / 26), k = 1 + Math.max(-0.32, Math.min(0.18, (s - 1) * 0.9)) * (1 - 0.65 * near);
        col = shade(col, k);
        if (d < 6) col = mix(col, hex(0x9a8158), ((6 - d) / 6) ** 2 * 0.45); // the shore inked
      }
      // the ground along each route a little quieter (shading eased, paler), so the route reads first
      col = mix(col, hex(water[i] ? 0xcfe0d6 : 0xeadfbe), Math.max(0, 1 - clear[i] / 26) * 0.3);
      // the edge of the sheet a little darker, as a board's paint wears
      const e = Math.min(x, y, BW - 1 - x, BH - 1 - y) / 140;
      const v = e < 1 ? 0.9 + 0.1 * e : 1;
      img.px[i * 4] = col[0] * paper * v, img.px[i * 4 + 1] = col[1] * paper * v, img.px[i * 4 + 2] = col[2] * paper * v, img.px[i * 4 + 3] = 1;
    }
  // rhumb lines from the compass rose, over open water only, very faint
  const [cxr, cyr] = [wx(-7.2), wz(-3.6)];
  for (let k = 0; k < 16; k++) {
    const a = (k * Math.PI) / 8, c = Math.cos(a), s = Math.sin(a);
    for (let t = 70; t < 2600; t += 0.5) {
      const x = Math.round(cxr + c * t), y = Math.round(cyr + s * t);
      if (x < 24 || y < 24 || x >= BW - 24 || y >= BH - 24) break;
      const i = y * BW + x;
      if (water[i] && !mask[i] && clear[i] > 12 && coast[i] > 3) blend(img, x, y, hex(k % 2 ? 0x3d5e66 : 0x6a3a2a), k % 2 ? 0.1 : 0.14);
    }
  }
  // lakes outlined; rivers (Natural Earth's centre lines) as tapered blue lines
  for (let y = 1; y < BH - 1; y++)
    for (let x = 1; x < BW - 1; x++) {
      const i = y * BW + x;
      if (lakes[i] > 0 && mask[i] && (!(lakes[i - 1] > 0) || !(lakes[i + 1] > 0) || !(lakes[i - BW] > 0) || !(lakes[i + BW] > 0))) blend(img, x, y, hex(0x40616a), 0.7);
    }
  const rivers = loadData('rivers50');
  for (const f of rivers.features) {
    const g = f.geometry;
    if (!g) continue;
    const parts = g.type === 'LineString' ? [g.coordinates] : g.type === 'MultiLineString' ? g.coordinates : [];
    const rank = f.properties.scalerank ?? 6, w = Math.max(1.5, 4 - rank * 0.32);
    for (const part of parts) {
      const pts = part.map(([lo, la]) => toPx(lo, la)).filter(([x, y]) => x > -50 && y > -50 && x < BW + 50 && y < BH + 50);
      if (pts.length < 2) continue;
      stroke(img, pts, w + 1.6, hex(0x5d7f86, 0.45));
      stroke(img, pts, w, hex(0x7fa6b0, 0.95));
    }
  }
  // woods, thicker to the north and east and on the lower hills, none above the tree line; marsh on the low wet
  // coasts (the fens, the Low Countries, the deltas); all kept clear of the routes, towns and rows
  const STEP = 10;
  for (let gy = 0; gy < BH; gy += STEP)
    for (let gx = 0; gx < BW; gx += STEP) {
      const x = Math.round(gx + hash2(gx, gy, 41) * STEP), y = Math.round(gy + hash2(gx, gy, 43) * STEP);
      if (x < 30 || y < 30 || x >= BW - 30 || y >= BH - 30) continue;
      const i = y * BW + x;
      if (water[i] || coast[i] < 6 || clear[i] < 15) continue;
      const z = Z[i], la = latAt(y), lo = lonAt(x);
      let dens = (fbm(x / 95, y / 95, 11, 4) - 0.47) * 2.6 + (la - 54) * 0.05 + (lo > 18 ? 0.1 : 0) - (z > 700 ? (z - 700) / 300 : 0) - (z < 4 ? 0.6 : 0);
      if (hash2(gx, gy, 47) < dens * 0.85) {
        const r = 2.9 + hash2(gx, gy, 49) * 0.8;
        tree(img, x, y, r, hex(0x4e5a3a, 0.5), hex(0x9aa070, 0.7));
      } else if (z < 3 && coast[i] < 70 && hash2(gx, gy, 53) < 0.55 && la < 56) {
        marsh(img, x, y, 5, hex(0x4f6c62, 0.45));
      }
    }
  // engraved waves on the open sea
  for (let gy = 0; gy < BH; gy += 56)
    for (let gx = 0; gx < BW; gx += 64) {
      const x = Math.round(gx + 8 + hash2(gx, gy, 61) * 48), y = Math.round(gy + 8 + hash2(gx, gy, 63) * 40);
      if (x < 40 || y < 40 || x >= BW - 40 || y >= BH - 40) continue;
      const i = y * BW + x;
      if (!water[i] || mask[i] || coast[i] < 26 || clear[i] < 26 || hash2(gx, gy, 67) > 0.7) continue;
      wave(img, x, y, 13, hex(0x3a5f6a, 0.32));
    }
  // the seas named in spaced capitals, quiet under the game's own words
  const seaWord = (t, lon, lat, px) => { const [x, y] = toPx(lon, lat); drawText(img, t, CINZEL, px, x, y, hex(0x2d4f5a, 0.5), { kerning: px * 0.28 }); };
  const at = (x, z) => [lonAt(wx(x)), latAt(wz(z))]; // a word placed by board position
  seaWord('NORTH SEA', ...at(-5.85, 0.25), 26);
  seaWord('THE BALTIC', ...at(3.55, -0.65), 20);
  // a coastline stroke from the mask edge
  for (let y = 1; y < BH - 1; y++)
    for (let x = 1; x < BW - 1; x++) {
      const i = y * BW + x;
      if (mask[i] && (!mask[i - 1] || !mask[i + 1] || !mask[i - BW] || !mask[i + BW])) blend(img, x, y, hex(0x3f3424), 0.8);
    }
  // routes: a land road (a solid brown band) or a sea lane (a dashed dark-blue band), by where the line runs; each on a
  // pale ground so it stands clear of the relief, woods and water-lines under it
  for (const r of MAP.routes) {
    const pts = r.poly.map(([x, z]) => [wx(x), wz(z)]);
    let landN = 0;
    for (const [x, y] of pts) landN += mask[Math.round(y) * BW + Math.round(x)] || 0;
    const sea = landN < pts.length * 0.5;
    if (sea) {
      const all = [];
      for (let i = 1; i < pts.length; i++) for (let k = 0; k < 8; k++) { const t = k / 8; all.push([pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * t, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * t]); }
      all.push(pts[pts.length - 1]);
      stroke(img, pts, 15, hex(0xd6e4dc, 0.5));
      stroke(img, pts, 9, hex(0x24434f, 0.18));
      for (let i = 1; i < all.length; i += 1) if (Math.floor(i / 3) % 2 === 0) line(img, all[i - 1][0], all[i - 1][1], all[i][0], all[i][1], 4.6, hex(0x1b3540, 0.95));
    } else {
      stroke(img, pts, 17, hex(0xeee2c0, 0.55));
      stroke(img, pts, 12, hex(0x3e2a18, 0.8));
      stroke(img, pts, 7, hex(0x7d5d3a, 0.97));
      stroke(img, pts, 2.2, hex(0xd8c090, 0.7));
    }
  }
  // trading post sockets
  for (const r of MAP.routes)
    for (const [x, z] of r.posts) {
      circle(img, wx(x), wz(z), 15.5, hex(0x2a1e14, 0.9));
      circle(img, wx(x), wz(z), 12.5, hex(0xeadcb6));
      ring(img, wx(x), wz(z), 9, 1.5, hex(0x8a6a44, 0.6));
    }
  // a tether from each town to its row (under the seals), so a row never reads as a neighbour's
  for (const t of MAP.towns) {
    const cx = wx(t.x), cy = wz(t.z), sw = (SLOT * KX) / 2, n = t.slotAt.length;
    const rx0 = wx(t.slotAt[0][0]) - sw - 6, rx1 = wx(t.slotAt[n - 1][0]) + sw + 6, ry = wz(t.slotAt[0][1]);
    const bx = Math.max(rx0, Math.min(rx1, cx)), by = Math.max(ry - sw - 6, Math.min(ry + sw + 6, cy));
    line(img, cx, cy, bx, by, 5, hex(0x3d2a1c));
  }
  // towns: a seal; office rows with rank pips; the ability badge
  for (const t of MAP.towns) {
    const cx = wx(t.x), cy = wz(t.z);
    circle(img, cx + 3, cy + 4, 30, hex(0x000000, 0.25), 6);
    circle(img, cx, cy, 28, hex(0x26324a));
    ring(img, cx, cy, 23, 2.5, hex(0xe9c98a, 0.85));
    const n = t.slots.length + (t.ability >= 0 ? 1 : 0), sw = (SLOT * KX) / 2;
    const rx0 = wx(t.slotAt[0][0]) - sw - 6, rx1 = wx(t.slotAt[n - 1][0]) + sw + 6, ry = wz(t.slotAt[0][1]);
    rbox(img, (rx0 + rx1) / 2 + 2, ry + 3, (rx1 - rx0) / 2, sw + 6, 7, hex(0x000000, 0.25), 4);
    rbox(img, (rx0 + rx1) / 2, ry, (rx1 - rx0) / 2, sw + 6, 7, hex(0x3d2a1c));
    t.slots.forEach((rk, k) => {
      const sx = wx(t.slotAt[k][0]), sy = wz(t.slotAt[k][1]);
      rbox(img, sx, sy, sw - 1, sw - 1, 4, hex(RANK_FACE[rk]));
      // pips: the rank needed, laid out as on a die
      const o = sw * 0.48, PIPS = { 1: [[0, 0]], 2: [[-1, -1], [1, 1]], 3: [[-1, -1], [0, 0], [1, 1]], 4: [[-1, -1], [1, -1], [-1, 1], [1, 1]] };
      for (const [px, py] of PIPS[rk]) circle(img, sx + px * o, sy + py * o, 4.6, hex(INK));
    });
    if (t.ability >= 0) {
      const [bx, bz] = t.slotAt[n - 1];
      rbox(img, wx(bx), wz(bz), sw - 1, sw - 1, 4, hex(0x1f3a40));
      emblem(img, t.ability, wx(bx), wz(bz), sw * 0.62, hex(0xf0d890));
    }
  }
  // the compass rose in the open sea west of Norway
  compassRose(img, cxr, cyr, 58, hex(0x3a3024, 0.9), hex(0xefe3c2, 0.95), hex(0x8a2c22, 0.95));
  // the cartouche in the empty east: the name, a line under it and a scale of sea leagues (three nautical miles,
  // 5.556 km; measured at 54 degrees north, where most of the routes run)
  const CX = 1765, CY = 1018;
  cartouche(img, CX, CY, 225, 82, hex(0x3a2414), hex(0xf1e6c6), hex(0x8a2c22));
  drawText(img, 'SALTMARK', CINZEL, 50, CX, CY - 38, hex(0x3a2414), { kerning: 7 });
  drawText(img, 'A CHART OF THE NORTHERN TRADE', CINZEL, 15, CX, CY - 4, hex(0x5a3a22), { kerning: 2.2 });
  const pxPerKm = (P.kx * P.scale * KX) / (111.32 * Math.cos((54 * Math.PI) / 180)), L = 5.556 * pxPerKm;
  const sx0 = CX - 25 * L, sy = CY + 30;
  for (let k = 0; k < 5; k++) rbox(img, sx0 + (k + 0.5) * 10 * L, sy, 5 * L, 3.2, 0, k % 2 ? hex(0xf1e6c6) : hex(0x3a2414));
  rbox(img, CX, sy, 25 * L + 1.5, 4.6, 0, [0, 0, 0, 0]);
  stroke(img, [[sx0, sy - 4], [sx0 + 50 * L, sy - 4], [sx0 + 50 * L, sy + 4], [sx0, sy + 4], [sx0, sy - 4]], 1.3, hex(0x3a2414));
  for (let k = 0; k <= 5; k++) drawText(img, String(k * 10), CINZEL, 12, sx0 + k * 10 * L, sy + 16, hex(0x3a2414));
  drawText(img, 'SEA LEAGUES', CINZEL, 11, CX, sy + 33, hex(0x5a3a22), { kerning: 2 });
  // the frame: a ruled edge round a band graduated in degrees of longitude (top and bottom) and latitude (the sides)
  graduatedBorder(img, 12, 22, (x) => lonAt(x), (y) => latAt(y), hex(0x4a3420), hex(0xefe3c2));
  for (const [inset, th] of [[10, 4.5], [22, 2], [12, 1]]) {
    line(img, inset, inset, BW - inset, inset, th, hex(0x4a3420));
    line(img, inset, BH - inset, BW - inset, BH - inset, th, hex(0x4a3420));
    line(img, inset, inset, inset, BH - inset, th, hex(0x4a3420));
    line(img, BW - inset, inset, BW - inset, BH - inset, th, hex(0x4a3420));
  }
  writePng(join(OUT, 'board.png'), img, true);
}

// ── the table: oak ─────────────────────────────────────────────────
function table() {
  const S = 512, img = image(S, S, [0, 0, 0, 1]);
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) {
      const plank = Math.floor(y / 128), u = x / S, v = y / S;
      const g = fbm(u * 40, v * 3 + plank * 7.1, 5, 5), ring2 = Math.sin((u * 50 + g * 9 + plank * 3) * 1.0) * 0.5 + 0.5;
      let c = mix(hex(0x3a2516), hex(0x5c3c22), 0.35 + ring2 * 0.3 + (g - 0.5) * 0.6);
      if (y % 128 < 2 || y % 128 > 125) c = shade(c, 0.5);
      img.px.set(c.slice(0, 3), (y * S + x) * 4);
      img.px[(y * S + x) * 4 + 3] = 1;
    }
  writePng(join(OUT, 'table.png'), img, true);
}

// ── HUD icons: 0..4 abilities, 5 a trader, 6 an office, 7 a point (a laurel coin) ─────
function icons() {
  const img = image(2048, 256, [0, 0, 0, 0]);
  for (let k = 0; k < 5; k++) emblem(img, k, 128 + k * 256, 128, 96, hex(0xf3e2b0));
  { const cx = 128 + 5 * 256; poly(img, [[cx - 70, 100], [cx, 60], [cx + 70, 100], [cx + 70, 190], [cx, 230], [cx - 70, 190]], hex(0xf3ead2)); poly(img, [[cx - 70, 100], [cx, 140], [cx, 230], [cx - 70, 190]], hex(0xc8b890)); poly(img, [[cx + 70, 100], [cx, 140], [cx, 230], [cx + 70, 190]], hex(0xa89870)); }
  { const cx = 128 + 6 * 256; poly(img, [[cx - 80, 120], [cx, 50], [cx + 80, 120]], hex(0xf3ead2)); rbox(img, cx, 175, 66, 58, 6, hex(0xf3ead2)); rbox(img, cx, 195, 16, 38, 3, hex(0x3a2a1c)); }
  { const cx = 128 + 7 * 256; circle(img, cx, 128, 96, hex(0xe8c050)); ring(img, cx, 128, 76, 8, hex(0x8a6a20)); poly(img, [[cx, 70], [cx + 18, 112], [cx + 62, 112], [cx + 26, 138], [cx + 40, 182], [cx, 156], [cx - 40, 182], [cx - 26, 138], [cx - 62, 112], [cx - 18, 112]], hex(0x8a6a20)); }
  writePng(join(OUT, 'icons.png'), img, false);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  board();
  table();
  icons();
}
