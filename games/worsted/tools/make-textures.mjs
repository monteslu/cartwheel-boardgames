#!/usr/bin/env node
// Worsted art: every texture the game loads, drawn here from the board (data/map.json, made by tools/gen-map.mjs),
// ETOPO 2022's land height (games/common/geo/geo.mjs fetches it, checked by sha256), shapes and noise (Node only;
// ImageMagick sets the board's words in Alfa Slab One, tools/fonts, and Cinzel, games/saltmark/tools/fonts).
//
//   node games/worsted/tools/make-textures.mjs      writes games/worsted/assets/textures/*.png
//
// board.png   the map from the land's real height, shaded from the north-west: heather moor on the Pennine tops,
//             walled pasture in the dales, hedged fields in the vale, woods on the steep valley sides, the towns' streets
//             of stone terraces round their blocks, a compass rose and a cartouche; the real rivers, the canals (water
//             between towpaths) and railways (rails on sleepers) between the places, each on a pale verge, each town's
//             block of build spaces with the industries each takes, the brewing villages, the outside markets with their
//             bonus (world x -8.2..8.2, z -6.2..6.2 on 2048 x 1548 pixels for the land, written at twice that: src/layout.h uses the same world numbers)
// price.png   the price board: coal 1..7 and iron 1..5, two spaces a price
// table.png   the oak of the table
// icons.png   the 2D art: the six industries, coal, iron, beer, money, income, points, a link, a card (256 px cells; src/view_internal.h names them)
import { deflateSync } from 'node:zlib';
import { mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadRelief, lineDistance } from '../../common/geo/geo.mjs';
import { hillshade, blurGrid, smooth, drawText, compassRose, cartouche, tree } from '../../common/geo/mapart.mjs';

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

// ── the industries' emblems (src/view_internal.h WO_ICON_* and the board use the same order) ─────
// 0 mill: a long mill of many windows with its chimney; 1 works: a saw-tooth shed and a cog; 2 pottery: a bottle kiln;
// 3 colliery: a pit's winding tower and wheel; 4 ironworks: a blast furnace and an ingot; 5 brewery: a cask
export function industry(img, k, cx, cy, s, col, hole) {
  if (k === 0) {
    poly(img, [[cx - s * 0.95, cy + s * 0.75], [cx - s * 0.95, cy - s * 0.2], [cx + s * 0.45, cy - s * 0.2], [cx + s * 0.45, cy + s * 0.75]], col);
    poly(img, [[cx - s * 1.0, cy - s * 0.2], [cx - s * 0.25, cy - s * 0.52], [cx + s * 0.5, cy - s * 0.2]], col);
    poly(img, [[cx + s * 0.58, cy + s * 0.75], [cx + s * 0.62, cy - s * 0.95], [cx + s * 0.86, cy - s * 0.95], [cx + s * 0.9, cy + s * 0.75]], col);
    for (let r = 0; r < 2; r++) for (let c = 0; c < 4; c++) rbox(img, cx - s * 0.76 + c * s * 0.34, cy + s * 0.05 + r * s * 0.36, s * 0.08, s * 0.1, s * 0.02, hole);
  } else if (k === 1) {
    poly(img, [[cx - s * 0.95, cy + s * 0.75], [cx - s * 0.95, cy - s * 0.1], [cx - s * 0.55, cy - s * 0.5], [cx - s * 0.55, cy - s * 0.1], [cx - s * 0.15, cy - s * 0.5],
      [cx - s * 0.15, cy - s * 0.1], [cx + s * 0.25, cy - s * 0.5], [cx + s * 0.25, cy + s * 0.75]], col);
    const gx = cx + s * 0.55, gy = cy + s * 0.25, R = s * 0.42;
    const pts = [];
    for (let i = 0; i < 32; i++) { const a = (i / 32) * Math.PI * 2, r = R * (Math.floor(i / 2) % 2 ? 0.78 : 1); pts.push([gx + Math.cos(a) * r, gy + Math.sin(a) * r]); }
    poly(img, pts, col);
    circle(img, gx, gy, R * 0.32, hole);
  } else if (k === 2) {
    const pts = [];
    for (let i = 0; i <= 20; i++) { const t = i / 20, y = cy + s * 0.8 - t * s * 1.7, w = s * (0.18 + 0.62 * Math.sin(Math.min(1, t * 1.25) * Math.PI) ** 0.8 * (t < 0.8 ? 1 : 0.3)); pts.push([cx + w, y]); }
    const left = pts.map(([x, y]) => [2 * cx - x, y]).reverse();
    poly(img, [...pts, ...left], col);
    rbox(img, cx, cy + s * 0.55, s * 0.14, s * 0.2, s * 0.05, hole);
  } else if (k === 3) {
    line(img, cx - s * 0.7, cy + s * 0.8, cx - s * 0.1, cy - s * 0.55, s * 0.16, col);
    line(img, cx + s * 0.5, cy + s * 0.8, cx - s * 0.1, cy - s * 0.55, s * 0.16, col);
    line(img, cx - s * 0.45, cy + s * 0.25, cx + s * 0.25, cy + s * 0.25, s * 0.12, col);
    ring(img, cx - s * 0.1, cy - s * 0.55, s * 0.34, s * 0.12, col);
    for (let i = 0; i < 4; i++) { const a = (i / 4) * Math.PI; line(img, cx - s * 0.1 - Math.cos(a) * s * 0.34, cy - s * 0.55 - Math.sin(a) * s * 0.34, cx - s * 0.1 + Math.cos(a) * s * 0.34, cy - s * 0.55 + Math.sin(a) * s * 0.34, s * 0.06, col); }
    poly(img, [[cx + s * 0.35, cy + s * 0.85], [cx + s * 0.75, cy + s * 0.35], [cx + s * 1.0, cy + s * 0.85]], col);
  } else if (k === 4) {
    poly(img, [[cx - s * 0.6, cy + s * 0.8], [cx - s * 0.38, cy - s * 0.75], [cx + s * 0.18, cy - s * 0.75], [cx + s * 0.4, cy + s * 0.8]], col);
    rbox(img, cx - s * 0.1, cy + s * 0.35, s * 0.16, s * 0.2, s * 0.06, hole);
    poly(img, [[cx + s * 0.45, cy + s * 0.85], [cx + s * 0.55, cy + s * 0.5], [cx + s * 0.98, cy + s * 0.5], [cx + s * 1.05, cy + s * 0.85]], col);
    poly(img, [[cx - s * 0.22, cy - s * 0.78], [cx - s * 0.1, cy - s * 1.0], [cx + s * 0.02, cy - s * 0.78]], col);
  } else {
    const pts = [];
    for (let i = 0; i <= 24; i++) { const a = (i / 24) * Math.PI * 2; pts.push([cx + Math.cos(a) * s * 0.92 * (0.8 + 0.2 * Math.abs(Math.sin(a))), cy + Math.sin(a) * s * 0.66]); }
    poly(img, pts, col);
    for (const dx of [-0.5, 0.5]) line(img, cx + dx * s, cy - s * 0.6, cx + dx * s, cy + s * 0.6, s * 0.1, hole);
    circle(img, cx, cy, s * 0.11, hole);
  }
}
// industries by the letters gen-map.mjs uses
const IND = { m: 0, w: 1, p: 2, c: 3, i: 4, b: 5 };
export const IND_RGB = [0x8e6fb0, 0x3f86a8, 0xc77a3a, 0x3c3c3c, 0xb0502c, 0xc79a2c]; /* a band of colour per industry, as on the cards */

// ── the board ──────────────────────────────────────────────────────
const BW = 2048, BH = Math.round((2048 * MAP.board.d) / MAP.board.w), KX = BW / MAP.board.w, KZ = BH / MAP.board.d;
const wx = (x) => (x + MAP.board.w / 2) * KX, wz = (z) => (z + MAP.board.d / 2) * KZ;
const P = MAP.proj;
const lonOf = (x) => P.lon0 + (x / KX - MAP.board.w / 2 - P.ox) / (P.kx * P.scale);
const INK = 0x2e2218;

// the relief grid (ETOPO 2022 at 15 arc-seconds), the fonts the map's words are set in
const RELIEF = { lon: [-2.8, -0.4], lat: [53.0, 54.25], stride: 1, sha: 'e71a96cef4ccc46f61cce25d8937bf9e0119f6ed36745cfff86d472552822f0e' };
const SLAB = join(HERE, 'fonts', 'AlfaSlabOne-Regular.ttf'), SERIF = join(HERE, '..', '..', 'saltmark', 'tools', 'fonts', 'Cinzel.ttf');
const ramp = (stops, v) => {
  if (v <= stops[0][0]) return hex(stops[0][1]);
  for (let k = 1; k < stops.length; k++) if (v <= stops[k][0]) return mix(hex(stops[k - 1][1]), hex(stops[k][1]), (v - stops[k - 1][0]) / (stops[k][0] - stops[k - 1][0]));
  return hex(stops[stops.length - 1][1]);
};
// the ground by height: the vale's fields, the dales' walled pasture, the moor's heather and the peat on the tops
const GROUND = [[0, 0xd2cc8e], [40, 0xc6c684], [120, 0xbfbf7e], [200, 0xbfb67e], [250, 0xbea97e], [330, 0xb49a80], [430, 0xa68b76], [560, 0x9a806c]];
// the board was laid out by hand from the real places (gen-map.mjs): each place sits where it is pushed to, and the
// land between is pulled along with them (each place's shift, weighted by nearness, as the rivers are moved). The map
// under a board point is the real ground at that point less the shift there.
const BONUS_LEN = { money: 16, develop: 22, points: 17, income: 17 }; // the letters in each market's bonus line
const SHIFTED = MAP.places.filter((p) => p.kind !== 'm');
function realAt(x, z) {
  let sx = 0, sz = 0, sw = 0;
  for (const p of SHIFTED) {
    const w = 1 / ((x - p.x) ** 2 + (z - p.z) ** 2 + 0.15);
    sx += w * (p.x - p.x0), sz += w * (p.z - p.z0), sw += w;
  }
  const x0 = x - sx / sw, z0 = z - sz / sw;
  return [P.lon0 + (x0 - P.ox) / (P.kx * P.scale), P.lat1 - (z0 - P.oz) / P.scale];
}

function board() {
  const img = image(BW, BH, [0, 0, 0, 1]);
  const relief = loadRelief(RELIEF);
  // height at every pixel through the layout's pull, softened (the grid is coarser than the board) with a little
  // fine relief of our own so the shading reads as rough ground, not facets
  let Z = new Float32Array(BW * BH);
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const [lo, la] = realAt(x / KX - MAP.board.w / 2, y / KZ - MAP.board.d / 2);
      Z[y * BW + x] = relief.at(lo, la);
    }
  Z = blurGrid(BW, BH, Z, 3, 3);
  for (let y = 0; y < BH; y++) for (let x = 0; x < BW; x++) Z[y * BW + x] += (fbm(x / 26, y / 26, 13, 4) - 0.5) * 14 * Math.min(1, Math.max(0.2, Z[y * BW + x] / 200));
  const lit = hillshade(BW, BH, Z, 45, 45, 1.4);
  // the rivers (moved with the places) as smooth meandering courses; the valley floor follows them
  const riverPx = MAP.rivers.map((r) => {
    const ctl = r.pts.map(([x, z]) => [wx(x), wz(z)]), pts = smooth(ctl, 24);
    return pts.map((q, k) => {
      const a = pts[Math.max(0, k - 1)], b = pts[Math.min(pts.length - 1, k + 1)], L = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
      const w = 12 * (fbm(k / 30, 5 + r.name.length, 9, 2) - 0.5) * 2 * Math.min(1, k / 20, (pts.length - 1 - k) / 20);
      return [q[0] - ((b[1] - a[1]) / L) * w, q[1] + ((b[0] - a[0]) / L) * w];
    });
  });
  const riverD = lineDistance(BW, BH, riverPx, 70);
  // how far each pixel is from the game's own marks: lines, build spots, blocks and the names over them
  const lineSegs = MAP.lines.map((l) => [[wx(MAP.places[l.a].x), wz(MAP.places[l.a].z)], [wx(MAP.places[l.b].x), wz(MAP.places[l.b].z)]]);
  const clear = lineDistance(BW, BH, lineSegs, 70);
  const blocks = MAP.places.map((p) => {
    const lw = Math.max(p.w, p.name.length * 0.155 + 0.1);
    return { p, b: [wx(p.x) - (p.w * KX) / 2 - 10, wz(p.z) - (p.h * KZ) / 2 - 10, wx(p.x) + (p.w * KX) / 2 + 10, wz(p.z) + (p.h * KZ) / 2 + 10],
      label: [wx(p.x) - (lw * KX) / 2, wz(p.z) - (p.h * KZ) / 2 - 0.46 * KZ, wx(p.x) + (lw * KX) / 2, wz(p.z) - (p.h * KZ) / 2 + 4],
      // a market's bonus line under its block (src/hud.c draw_labels: about 0.165 board units a letter)
      below: p.kind === 'm' ? [wx(p.x) - (BONUS_LEN[p.bonus[0]] * 0.165 * KX) / 2, wz(p.z) + (p.h * KZ) / 2 + 4, wx(p.x) + (BONUS_LEN[p.bonus[0]] * 0.165 * KX) / 2, wz(p.z) + (p.h / 2 + 0.5) * KZ] : null };
  });
  const boxD = (x, y, b) => Math.hypot(Math.max(b[0] - x, 0, x - b[2]), Math.max(b[1] - y, 0, y - b[3]));
  // the paper left pale under every name and market line, as engravers kept the ground clear under lettering
  const labelD = new Float32Array(BW * BH).fill(1e9);
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++)
      for (const { label, below } of blocks) {
        labelD[y * BW + x] = Math.min(labelD[y * BW + x], boxD(x, y, label));
        if (below) labelD[y * BW + x] = Math.min(labelD[y * BW + x], boxD(x, y, below));
      }
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const i = y * BW + x;
      for (const { b, label } of blocks) clear[i] = Math.min(clear[i], boxD(x, y, b), boxD(x, y, label));
      for (const l of MAP.lines) clear[i] = Math.min(clear[i], Math.max(0, Math.hypot(x - wx(l.mid[0]), y - wz(l.mid[1])) - 22));
    }
  // fields: rectangular enclosures, their lines turning slowly across the map; hedges in the vale, stone walls in the dales
  // a patch of fields (a farm, a township's enclosure) is the nearest of seeds about 170 pixels apart; its fields lie in
  // rows like courses of brick, turned its own way; the patch's own edge is a wall or a lane too
  const patchOf = (x, y) => {
    const G = 170, gi = Math.floor(x / G), gj = Math.floor(y / G);
    let best = 1e9, second = 1e9, id = 0;
    for (let a = -1; a <= 1; a++)
      for (let b = -1; b <= 1; b++) {
        const sx = (gi + a + 0.15 + hash2(gi + a, gj + b, 401) * 0.7) * G, sy = (gj + b + 0.15 + hash2(gi + a, gj + b, 403) * 0.7) * G;
        const d = Math.hypot(x - sx, y - sy);
        if (d < best) second = best, best = d, id = (gi + a) * 7919 + (gj + b);
        else if (d < second) second = d;
      }
    return { id, edge: (second - best) / 2 };
  };
  const field = (x, y, size, seed) => {
    const pt = patchOf(x, y), ang = (hash2(pt.id, 1, seed) - 0.5) * 1.2, c = Math.cos(ang), sn = Math.sin(ang);
    const sz = size * (0.8 + hash2(pt.id, 2, seed) * 0.5);
    const u = (x * c + y * sn) / sz, v = (-x * sn + y * c) / (sz * 0.75);
    const vi = Math.floor(v), uu = u + hash2(vi, pt.id, seed) * 7.3, ui = Math.floor(uu);
    const fu = uu - ui, fv = v - vi, split = hash2(ui, vi, seed + 5) < 0.35;
    let edge = Math.min(fu, 1 - fu) * sz, ev = Math.min(fv, 1 - fv) * sz * 0.75;
    if (split) edge = Math.min(edge, Math.abs(fu - 0.5) * sz);
    return { edge: Math.min(edge, ev, pt.edge), id: hash2(ui * 2 + (split && fu > 0.5 ? 1 : 0), vi * 31 + pt.id, seed + 2) };
  };
  // the built-up ground of each town: how far each pixel is from the nearest town's block, and that town's size
  const townD = new Float32Array(BW * BH).fill(1e9), townN = new Uint8Array(BW * BH);
  for (const { p, b } of blocks) {
    if (p.kind === 'm') continue;
    const n = p.kind === 'v' ? 1 : p.slots.length, R = 16 + 11 * n;
    for (let y = Math.max(0, Math.floor(b[1] - R)); y < Math.min(BH, b[3] + R); y++)
      for (let x = Math.max(0, Math.floor(b[0] - R)); x < Math.min(BW, b[2] + R); x++) {
        const d = boxD(x, y, b) / R, i = y * BW + x;
        if (d < townD[i]) townD[i] = d, townN[i] = n;
      }
  }
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const i = y * BW + x, h = Math.max(0, Z[i]), paper = 0.96 + 0.08 * fbm(x / 150, y / 150, 7, 5) + 0.03 * (fbm(x / 5, y / 5, 3, 2) - 0.5);
      let col = ramp(GROUND, h + (fbm(x / 90, y / 90, 17, 3) - 0.5) * 60);
      const moor = Math.max(0, Math.min(1, (h - 225) / 80)), quiet = Math.max(0, 1 - clear[i] / 40);
      // heather and bilberry in patches on the moor, cotton-grass pale on the wet tops
      if (moor > 0) {
        const hn = fbm(x / 34, y / 34, 31, 4);
        col = mix(col, hex(hn > 0.55 ? 0x9a7a80 : 0xb7a274), moor * 0.45 * Math.abs(hn - 0.5) * 2.2);
        col = mix(col, hex(0x7d6a5a), moor * Math.max(0, fbm(x / 7, y / 7, 37, 2) - 0.58) * 1.4); // tussocks
        col = shade(col, 1 + moor * (fbm(x / 2.5, y / 2.5, 39, 2) - 0.5) * 0.16);                // the heather's grain
        if (hash2(x, y, 41) < 0.012 * moor) col = mix(col, hex(0x6e5866), 0.5);                // a darker sprig
      }
      // the field pattern under the moor line, quieter near the game's marks
      if (moor < 1) {
        const low = h < 45, f = field(x, y, low ? 46 : 36, low ? 51 : 57);
        const tint = low ? [0xdccb86, 0xc2c884, 0xcdb27e, 0xb8c27c, 0xd8cf94][Math.floor(f.id * 5)] : [0xbcc27e, 0xb1b97a, 0xc6c28a, 0xc0b680][Math.floor(f.id * 4)];
        col = mix(col, hex(tint), 0.38 * (1 - moor) * (1 - 0.5 * quiet));
        const wall = Math.max(0, 1 - f.edge / (low ? 1.7 : 1.2)) * (1 - moor) * (1 - quiet);
        if (wall > 0) col = mix(col, hex(low ? 0x6a7a42 : 0x857c6a), wall * (low ? 0.42 : 0.5));
      }
      // the town: streets and blocks of stone terraces, thinning out from the middle
      if (townD[i] < 1 && moor < 1) {
        const tf = field(x + 13, y + 7, 15, 61), keep = hash2(Math.floor(tf.id * 1e4), townN[i], 63) < 1.05 - townD[i] * 1.15;
        if (keep && riverD[i] > 6) {
          if (tf.edge < 1.3) col = mix(col, hex(0xe2d6b8), 0.5);              // the street
          else if (tf.edge < 4.6) col = mix(col, hex(tf.id < 0.15 ? 0x93604c : 0x7a6c5c), 0.62 * (1 - 0.6 * Math.max(0, 1 - clear[i] / 8))); // the houses
          else col = mix(col, hex(0xb9b088), 0.35);                          // yards and gardens
        }
      }
      // the valley floors along the rivers: water-meadow green
      const rd = riverD[i];
      if (rd < 40) col = mix(col, hex(0xb2c98a), (1 - rd / 40) ** 1.5 * 0.45);
      // relief light, eased near the game's marks
      const k = 1 + Math.max(-0.3, Math.min(0.2, (lit[i] - 1) * 1.6)) * (1 - 0.6 * quiet);
      col = shade(col, k);
      col = mix(col, hex(0xefe6c8), quiet * 0.38);
      if (labelD[i] < 24) col = mix(col, hex(0xf0e8cc), 0.5 * Math.min(1, ((24 - labelD[i]) / 20) ** 1.5));
      const e = Math.min(x, y, BW - 1 - x, BH - 1 - y) / 150, v = e < 1 ? 0.9 + 0.1 * e : 1;
      img.px[i * 4] = col[0] * paper * v, img.px[i * 4 + 1] = col[1] * paper * v, img.px[i * 4 + 2] = col[2] * paper * v, img.px[i * 4 + 3] = 1;
    }
  // woods in the cloughs: on the steep valley sides below the moor
  for (let gy = 0; gy < BH; gy += 9)
    for (let gx = 0; gx < BW; gx += 9) {
      const x = Math.round(gx + hash2(gx, gy, 71) * 9), y = Math.round(gy + hash2(gx, gy, 73) * 9);
      if (x < 30 || y < 30 || x >= BW - 30 || y >= BH - 30) continue;
      const i = y * BW + x, h = Z[i];
      if (clear[i] < 14 || riverD[i] < 9 || h > 300) continue;
      const slope = Math.hypot(Z[i + 1] - Z[i - 1], Z[i + BW] - Z[i - BW]) / 90;
      const dens = slope * 2.2 + (fbm(x / 80, y / 80, 77, 3) - 0.6) * 1.6;
      if (hash2(gx, gy, 79) < dens) tree(img, x, y, 3.4 + hash2(gx, gy, 83), hex(0x45512e, 0.55), hex(0x86965a, 0.85));
    }
  // rivers: soft blue with a darker edge
  for (const pts of riverPx) {
    stroke(img, pts, 9, hex(0x4f7488, 0.35));
    stroke(img, pts, 5.5, hex(0x7fa9c0, 0.95));
  }
  // the country named in quiet capitals, the compass rose on the moor north of Todmorden, the cartouche in the
  // south-west (the Peak's edge, where no line runs)
  const word = (t, x, z, px, kern) => drawText(img, t, SERIF, px, wx(x), wz(z), hex(0x4e3c2c, 0.5), { kerning: kern });
  word('PENNINE MOORS', -3.72, 5.41, 22, 6);
  word('VALE OF YORK', 1.8, -5.62, 22, 6);
  const [cxr, cyr] = [wx(-6.9), wz(-2.6)];
  compassRose(img, cxr, cyr, 50, hex(0x3a3024, 0.9), hex(0xefe3c2, 0.95), hex(0x8a2c22, 0.95));
  {
    const CX = wx(-5.85), CY = wz(4.0);
    cartouche(img, CX, CY, 205, 78, hex(0x3a2414), hex(0xf1e6c6), hex(0x2f5d74));
    drawText(img, 'THE WEST RIDING', SLAB, 31, CX, CY - 26, hex(0x3a2414), { kerning: 3 });
    drawText(img, 'OF YORKSHIRE', SERIF, 17, CX, CY + 8, hex(0x5a3a22), { kerning: 4 });
    drawText(img, 'CANALS AND RAILWAYS', SERIF, 13, CX, CY + 34, hex(0x2f5d74), { kerning: 3 });
  }
  // lines: canals (water between towpaths), railways (rails on sleepers); a line that can be both shows both, side by
  // side; each on a pale verge so it reads before the fields and moor under it
  const drawCanal = (a, b) => {
    stroke(img, [a, b], 22, hex(0xf0e6c8, 0.45));
    stroke(img, [a, b], 16, hex(0x45341f, 0.95));
    stroke(img, [a, b], 10, hex(0x3a7594));
    stroke(img, [a, b], 3, hex(0x9cc6d8, 0.8));
  };
  const drawRail = (a, b) => {
    stroke(img, [a, b], 22, hex(0xf0e6c8, 0.45));
    const L = Math.hypot(b[0] - a[0], b[1] - a[1]), ux = (b[0] - a[0]) / L, uy = (b[1] - a[1]) / L, nx = -uy, ny = ux;
    for (let s = 6; s < L - 3; s += 11) { const x = a[0] + ux * s, y = a[1] + uy * s; line(img, x - nx * 8, y - ny * 8, x + nx * 8, y + ny * 8, 3.2, hex(0x4a3828, 0.92)); }
    for (const o of [-4.5, 4.5]) line(img, a[0] + nx * o, a[1] + ny * o, b[0] + nx * o, b[1] + ny * o, 2.4, hex(0x24242a));
  };
  for (const l of MAP.lines) {
    const A = MAP.places[l.a], B = MAP.places[l.b];
    let a = [wx(A.x), wz(A.z)], b = [wx(B.x), wz(B.z)];
    const L = Math.hypot(b[0] - a[0], b[1] - a[1]), nx = -(b[1] - a[1]) / L, ny = (b[0] - a[0]) / L, off = 12;
    if (l.canal && l.rail) {
      drawCanal([a[0] + nx * off, a[1] + ny * off], [b[0] + nx * off, b[1] + ny * off]);
      drawRail([a[0] - nx * off, a[1] - ny * off], [b[0] - nx * off, b[1] - ny * off]);
    } else if (l.canal) drawCanal(a, b);
    else drawRail(a, b);
  }
  // The land is drawn at BW x BH; the pieces drawn from here on (the building spots, the towns' spaces and their
  // emblems, the frame) are drawn on it enlarged S times, so the emblems stay sharp on a 4K screen and, filtered
  // along the board's slant, at 1080p.
  const S = 2, big = upscale(img, S), BX = (x) => wx(x) * S, BZ = (z) => wz(z) * S;
  // each line's building spot: a pale disc where the boat or the train will stand
  for (const l of MAP.lines) {
    const [x, z] = l.mid;
    circle(big, BX(x), BZ(z), 21 * S, hex(0x2a1e14, 0.8));
    circle(big, BX(x), BZ(z), 18 * S, hex(0xefe3c2));
    ring(big, BX(x), BZ(z), 12 * S, 2 * S, hex(l.canal && l.rail ? 0x5a4a3a : l.canal ? 0x3d7896 : 0x2a2a2e, 0.8));
  }
  const sw = (MAP.slot * KX * S) / 2;
  // towns and villages: a plate under the spaces; each space shows the industries it takes (a shared space split in two)
  for (const p of MAP.places) {
    const cx = BX(p.x), cy = BZ(p.z), hw = (p.w * KX * S) / 2 + 10 * S, hh = (p.h * KZ * S) / 2 + 10 * S;
    rbox(big, cx + 3 * S, cy + 5 * S, hw, hh, 12 * S, hex(0x000000, 0.28), 6 * S);
    if (p.kind === 'm') {
      rbox(big, cx, cy, hw, hh, 12 * S, hex(0x5a2e2a));
      rbox(big, cx, cy, hw - 4 * S, hh - 4 * S, 10 * S, hex(0x7a3e36));
      p.at.forEach(([x, z], k) => {
        const sx = BX(x), sy = BZ(z);
        const used = p.spaces.map((n) => n > k);
        rbox(big, sx, sy, sw - 2 * S, sw - 2 * S, 6 * S, hex(used[2] ? 0xe8d8b4 : used[1] ? 0xd8c4a0 : 0xc4ae8c));
        // spaces in play only with more players: pips for 3 and 4 players
        const need = used[2] ? 2 : used[1] ? 3 : 4;
        if (need > 2) for (let i = 0; i < need; i++) circle(big, sx - sw * 0.6 + i * sw * 0.4, sy + sw * 0.7, 4.5 * S, hex(0x5a2e2a, 0.9));
      });
      continue;
    }
    rbox(big, cx, cy, hw, hh, 12 * S, hex(p.kind === 'v' ? 0x5a4426 : 0x3a2c22));
    p.slots.forEach((sl, k) => {
      const sx = BX(p.at[k][0]), sy = BZ(p.at[k][1]);
      rbox(big, sx, sy, sw - 2 * S, sw - 2 * S, 6 * S, hex(0xf2e6c8));
      const inds = [...sl].map((ch) => IND[ch]).sort((a, b) => a - b);
      if (inds.length === 1) {
        rbox(big, sx, sy + sw * 0.72, sw - 6 * S, sw * 0.18, 3 * S, hex(IND_RGB[inds[0]]));
        industry(big, inds[0], sx, sy - sw * 0.13, sw * 0.72, hex(INK), hex(0xf2e6c8)); // as large as the space allows
      } else {
        line(big, sx, sy - sw + 6 * S, sx, sy + sw - 6 * S, 2.5 * S, hex(0x8a7a5a));
        inds.forEach((d, h) => {
          const hx = sx + (h ? 1 : -1) * sw * 0.5;
          rbox(big, hx, sy + sw * 0.72, sw * 0.42, sw * 0.18, 3 * S, hex(IND_RGB[d]));
          industry(big, d, hx - sw * 0.02, sy - sw * 0.12, sw * 0.4, hex(INK), hex(0xf2e6c8));
        });
      }
    });
  }
  // the frame: a ruled edge round a band of moorland green, a square at each corner
  const W2 = BW * S, H2 = BH * S, band = hex(0x4f5a3c), rule = hex(0x3a2a18);
  for (let y = 0; y < H2; y++)
    for (let x = 0; x < W2; x++) {
      const e = Math.min(x, y, W2 - 1 - x, H2 - 1 - y);
      if (e >= 12 * S && e < 22 * S) blend(big, x, y, band, 0.92);
    }
  for (const [inset, th] of [[10 * S, 4.5 * S], [22 * S, 2 * S], [12 * S, 1 * S]]) {
    line(big, inset, inset, W2 - inset, inset, th, rule);
    line(big, inset, H2 - inset, W2 - inset, H2 - inset, th, rule);
    line(big, inset, inset, inset, H2 - inset, th, rule);
    line(big, W2 - inset, inset, W2 - inset, H2 - inset, th, rule);
  }
  for (const [x, y] of [[17 * S, 17 * S], [W2 - 17 * S, 17 * S], [17 * S, H2 - 17 * S], [W2 - 17 * S, H2 - 17 * S]]) { rbox(big, x, y, 11 * S, 11 * S, 1, rule); rbox(big, x, y, 6 * S, 6 * S, 1, hex(0xd8b060)); }
  writePng(join(OUT, 'board.png'), big, true);
}
// an image s times larger, bilinear in linear light (the land under the sharp pieces)
function upscale(img, s) {
  const out = image(img.w * s, img.h * s);
  for (let y = 0; y < out.h; y++) {
    const fy = Math.min(img.h - 1, Math.max(0, (y + 0.5) / s - 0.5)), y0 = Math.floor(fy), y1 = Math.min(img.h - 1, y0 + 1), ty = fy - y0;
    for (let x = 0; x < out.w; x++) {
      const fx = Math.min(img.w - 1, Math.max(0, (x + 0.5) / s - 0.5)), x0 = Math.floor(fx), x1 = Math.min(img.w - 1, x0 + 1), tx = fx - x0;
      for (let c = 0; c < 4; c++) {
        const a = img.px[(y0 * img.w + x0) * 4 + c], b = img.px[(y0 * img.w + x1) * 4 + c], d = img.px[(y1 * img.w + x0) * 4 + c], e = img.px[(y1 * img.w + x1) * 4 + c];
        out.px[(y * out.w + x) * 4 + c] = (a * (1 - tx) + b * tx) * (1 - ty) + (d * (1 - tx) + e * tx) * ty;
      }
    }
  }
  return out;
}

// ── the price board: coal (seven prices) and iron (five), two spaces each, the price under each pair ─────
// (world: 4.4 x 3.6 units centred at src/layout.h LY_COL_X, LY_PRICE_Z; 1024 x 838 pixels)
function prices() {
  const W = 1024, H = 838, KU = W / 4.4;
  const img = image(W, H, [0, 0, 0, 1]);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const n = fbm(x / 90, y / 90, 11, 4);
      const c = mix(hex(0xe2d2ae), hex(0xd4c29a), n);
      img.px.set(c.slice(0, 3), (y * W + x) * 4);
      img.px[(y * W + x) * 4 + 3] = 1;
    }
  rbox(img, W / 2, H / 2, W / 2 - 14, H / 2 - 14, 18, hex(0xc9a45a), 1);
  rbox(img, W / 2, H / 2, W / 2 - 22, H / 2 - 22, 14, hex(0xe8dab8), 1);
  const px = (x) => (x + 2.2) * KU, pz = (z) => (z + 1.8) * KU;
  // spaces: coal rows at z -0.85, -0.43 from the board's middle; iron at 0.65, 1.07 (layout.h)
  for (let j = 0; j < 14; j++) {
    const x = -1.8 + 0.6 * Math.floor(j / 2), z = -0.85 + 0.42 * (j % 2);
    rbox(img, px(x), pz(z), 0.17 * KU, 0.17 * KU, 6, hex(0xbcae90));
    ring(img, px(x), pz(z), 0.12 * KU, 2, hex(0x8a7a60, 0.6));
  }
  for (let j = 0; j < 10; j++) {
    const x = -1.8 + 0.6 * Math.floor(j / 2), z = 0.65 + 0.42 * (j % 2);
    rbox(img, px(x), pz(z), 0.17 * KU, 0.17 * KU, 6, hex(0xd8b8a0));
    ring(img, px(x), pz(z), 0.12 * KU, 2, hex(0x9a6a50, 0.6));
  }
  // the coal and iron emblems at the left edge of each block
  industry(img, 3, px(-2.0) + 8, pz(-1.42), 0.17 * KU, hex(0x2e2218), hex(0xe8dab8));
  industry(img, 4, px(-2.0) + 8, pz(0.1), 0.17 * KU, hex(0x8a3a1a), hex(0xe8dab8));
  writePng(join(OUT, 'price.png'), img, true);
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

// ── 2D icons: 0..5 the industries, 6 coal, 7 iron, 8 beer, 9 money, 10 income, 11 points, 12 a link, 13 a card,
//    14 a wild card, 15 a market ─────
//    Each cell gets a dark rim round its shapes (a light one round the dark coal) so the emblem keeps a hard,
//    high-contrast edge on any colour it is drawn on, and the industries are drawn large in their cells.
function outline(img, cell, t, col) {
  const x0 = cell * 256, S = 256, a = new Float32Array(S * S);
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) a[y * S + x] = img.px[(y * img.w + x0 + x) * 4 + 3];
  const offs = [];
  for (let dy = -Math.ceil(t); dy <= Math.ceil(t); dy++) for (let dx = -Math.ceil(t); dx <= Math.ceil(t); dx++) { const d = Math.hypot(dx, dy); if (d <= t + 0.5) offs.push([dx, dy, Math.min(1, t + 0.5 - d)]); }
  const rim = new Float32Array(S * S);
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) {
      let m = 0;
      for (const [dx, dy, w] of offs) { const xx = x + dx, yy = y + dy; if (xx >= 0 && yy >= 0 && xx < S && yy < S) { const v = a[yy * S + xx] * w; if (v > m) { m = v; if (m >= 1) break; } } }
      rim[y * S + x] = m;
    }
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) { // the rim goes UNDER the shapes: shape over rim
      const i = (y * img.w + x0 + x) * 4, p = img.px, sa = p[i + 3], ra = rim[y * S + x] * col[3];
      const oa = sa + ra * (1 - sa);
      for (let k = 0; k < 3; k++) p[i + k] = oa > 0 ? (p[i + k] * sa + col[k] * ra * (1 - sa)) / oa : 0;
      p[i + 3] = oa;
    }
}
function icons() {
  const N = 16, img = image(256 * N, 256, [0, 0, 0, 0]);
  const C = (k) => 128 + k * 256;
  for (let k = 0; k < 6; k++) industry(img, k, C(k) - (k === 0 || k === 1 || k === 3 ? 8 : 0), 132, 104, hex(0xfff6e0), hex(0x140c06));
  { const cx = C(6); poly(img, [[cx - 70, 100], [cx, 60], [cx + 70, 100], [cx + 70, 190], [cx, 230], [cx - 70, 190]], hex(0x3a3a3e)); poly(img, [[cx - 70, 100], [cx, 140], [cx, 230], [cx - 70, 190]], hex(0x26262a)); poly(img, [[cx - 70, 100], [cx, 60], [cx + 70, 100], [cx, 140]], hex(0x55555a)); }
  { const cx = C(7); poly(img, [[cx - 70, 100], [cx, 60], [cx + 70, 100], [cx + 70, 190], [cx, 230], [cx - 70, 190]], hex(0xd8743a)); poly(img, [[cx - 70, 100], [cx, 140], [cx, 230], [cx - 70, 190]], hex(0xa85424)); poly(img, [[cx - 70, 100], [cx, 60], [cx + 70, 100], [cx, 140]], hex(0xf09a60)); }
  { const cx = C(8); industry(img, 5, cx, 128, 104, hex(0xb07a3a), hex(0x5a3a1a)); }
  { const cx = C(9); circle(img, cx, 128, 96, hex(0xe8c050)); ring(img, cx, 128, 74, 8, hex(0x8a6a20)); rbox(img, cx, 128, 12, 48, 4, hex(0x8a6a20)); }
  { const cx = C(10); poly(img, [[cx - 80, 170], [cx - 20, 110], [cx + 10, 140], [cx + 60, 80], [cx + 40, 70], [cx + 95, 55], [cx + 85, 110], [cx + 72, 92], [cx + 10, 165], [cx - 20, 135], [cx - 68, 185]], hex(0x8ad070)); }
  { const cx = C(11); const pts = []; for (let i = 0; i < 10; i++) { const a = -Math.PI / 2 + (i / 10) * Math.PI * 2, r = i % 2 ? 44 : 104; pts.push([cx + Math.cos(a) * r, 136 + Math.sin(a) * r]); } poly(img, pts, hex(0xf0d060)); }
  { const cx = C(12); line(img, cx - 90, 160, cx + 90, 100, 26, hex(0x6aa6c8)); circle(img, cx - 90, 160, 26, hex(0xf6ecd2)); circle(img, cx + 90, 100, 26, hex(0xf6ecd2)); }
  { const cx = C(13); rbox(img, cx + 10, 136, 62, 90, 14, hex(0x000000, 0.35)); rbox(img, cx, 128, 62, 90, 14, hex(0xf6ecd2)); rbox(img, cx, 80, 50, 22, 6, hex(0x8a6a44)); }
  { const cx = C(14); rbox(img, cx, 128, 62, 90, 14, hex(0xf0d060)); const pts = []; for (let i = 0; i < 10; i++) { const a = -Math.PI / 2 + (i / 10) * Math.PI * 2, r = i % 2 ? 18 : 44; pts.push([cx + Math.cos(a) * r, 128 + Math.sin(a) * r]); } poly(img, pts, hex(0x6a4a14)); }
  { const cx = C(15); poly(img, [[cx - 90, 110], [cx, 50], [cx + 90, 110]], hex(0xd0806a)); rbox(img, cx, 170, 78, 62, 6, hex(0xd0806a)); rbox(img, cx, 192, 18, 40, 3, hex(0x3a2a1c)); }
  for (let k = 0; k < N; k++) outline(img, k, 14, k === 6 ? hex(0xf2e6c8) : hex(0x140c06));
  writePng(join(OUT, 'icons.png'), img, false);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  board();
  prices();
  table();
  icons();
}
