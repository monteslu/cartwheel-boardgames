#!/usr/bin/env node
// Kitamae art: every texture the game loads, drawn here from the board (data/map.json, made by tools/gen-map.mjs),
// Natural Earth's coastline, shapes and noise (Node only, no other inputs).
//
//   node games/kitamae/tools/make-textures.mjs      writes games/kitamae/assets/textures/*.png
//
// board.png   the map: indigo sea with a wave pattern and paper land washed by province, the coast inked, the roads
//             (solid) and sea lanes (dashed), a spot in the middle of each, every town's ring of four house spots and
//             its goods socket, each province's seal, and the open-sea areas the table uses for cards (the market row
//             with each slot's extra cost, the four discard piles, the hand) (world x -11..11, z -6.2..6.2 on 2048 x
//             1154 pixels; src/layout.h and src/map_data.h use the same numbers)
// table.png   the cedar of the table
// icons.png   the 2D art the HUD and the card faces use (256 px cells, 8 x 4; src/icons.h names the cells)
import { deflateSync } from 'node:zlib';
import { mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadData, fillPolygons } from '../../common/geo/geo.mjs';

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
  if (c[3] < 0) { p[i + 3] *= 1 - Math.min(1, a) * -c[3]; return; } /* an eraser: cuts the shape out (alpha) */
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

// ── colours shared with the game (src/icons.h) ─────────────────────
export const GOOD_RGB = [0x9a6a3a, 0xe0c068, 0x7f8c98, 0xc8d8e0, 0xc0507a]; // timber rice iron sake silk
export const PATRON_RGB = [0xd9a520, 0xb8402e, 0x4f8a3c, 0x2f6fa8, 0x8a5a2b, 0x7a4a9a]; // coin town province trade road craft
const INK = 0x2a2018, PAPER = 0xf1e4c4;

// ── icons: one silhouette per cell, drawn in `col` (a second tone where the shape needs one) ─────
export function icon(img, k, cx, cy, s, col, dark = hex(0x000000, 0.35)) {
  const L = (ax, ay, bx, by, t, c = col) => line(img, cx + ax * s, cy + ay * s, cx + bx * s, cy + by * s, t * s, c);
  const C = (x, y, r, c = col) => circle(img, cx + x * s, cy + y * s, r * s, c);
  const R = (x, y, hw, hh, r, c = col) => rbox(img, cx + x * s, cy + y * s, hw * s, hh * s, r * s, c);
  const P = (pts, c = col) => poly(img, pts.map(([x, y]) => [cx + x * s, cy + y * s]), c);
  const O = (x, y, r, t, c = col) => ring(img, cx + x * s, cy + y * s, r * s, t * s, c);
  switch (k) {
  case 0: // timber: three logs
    for (const [x, y] of [[-0.42, 0.3], [0.42, 0.3], [0, -0.38]]) { C(x, y, 0.4); O(x, y, 0.22, 0.06, dark); C(x, y, 0.06, dark); }
    break;
  case 1: // rice: a straw bale tied twice
    R(0, 0.05, 0.85, 0.62, 0.45); L(-0.35, -0.55, -0.35, 0.65, 0.1, dark); L(0.35, -0.55, 0.35, 0.65, 0.1, dark);
    break;
  case 2: // iron: an ingot
    P([[-0.85, 0.5], [0.85, 0.5], [0.55, -0.35], [-0.55, -0.35]]); P([[-0.55, -0.35], [0.55, -0.35], [0.45, -0.55], [-0.45, -0.55]], dark);
    break;
  case 3: // sake: a flask
    C(0, 0.3, 0.55); R(0, -0.35, 0.2, 0.35, 0.08); R(0, -0.75, 0.28, 0.08, 0.04); L(-0.5, 0.25, 0.5, 0.25, 0.08, dark);
    break;
  case 4: // silk: a bolt of cloth
    R(0, 0, 0.82, 0.48, 0.12); O(-0.82, 0, 0.12, 0.08, dark); for (const x of [-0.4, 0, 0.4]) L(x, -0.48, x + 0.15, 0.48, 0.07, dark);
    P([[0.6, 0.48], [0.95, 0.48], [0.8, 0.9], [0.55, 0.75]]);
    break;
  case 5: // a coin with a square hole
    C(0, 0, 0.9); O(0, 0, 0.72, 0.06, dark); R(0, 0, 0.2, 0.2, 0.02, dark);
    break;
  case 6: // a house
    P([[-0.85, -0.05], [0, -0.8], [0.85, -0.05]]); R(0, 0.4, 0.62, 0.45, 0.05); R(0, 0.55, 0.16, 0.3, 0.03, dark);
    break;
  case 7: // a traveller on foot: a straw hat over a cloak
    P([[-0.75, -0.25], [0, -0.85], [0.75, -0.25]]); P([[-0.45, -0.2], [0.45, -0.2], [0.65, 0.9], [-0.65, 0.9]]); L(0.35, -0.1, 0.85, 0.85, 0.09, dark);
    break;
  case 8: // a boat: a hull and a square sail
    P([[-0.9, 0.35], [0.9, 0.35], [0.6, 0.8], [-0.6, 0.8]]); R(0.05, -0.25, 0.55, 0.45, 0.06); L(0.05, -0.8, 0.05, 0.4, 0.08, dark);
    break;
  case 9: { // points: a star in a ring
    O(0, 0, 0.85, 0.12); const pts = [];
    for (let i = 0; i < 10; i++) { const a = -Math.PI / 2 + (i * Math.PI) / 5, r = i % 2 ? 0.27 : 0.62; pts.push([Math.cos(a) * r, Math.sin(a) * r]); }
    P(pts); break;
  }
  case 10: // patron Coin: a purse
    C(0, 0.25, 0.65); P([[-0.35, -0.3], [0.35, -0.3], [0.55, -0.8], [-0.55, -0.8]]); L(-0.4, -0.35, 0.4, -0.35, 0.12, dark);
    break;
  case 11: // patron Town: a castle keep, three roofs
    R(0, 0.65, 0.75, 0.22, 0.03); for (const [y, w] of [[0.38, 0.8], [0.05, 0.62], [-0.3, 0.45]]) { P([[-w, y], [w, y], [w * 0.7, y - 0.22], [-w * 0.7, y - 0.22]]); R(0, y + 0.1, w * 0.6, 0.1, 0.01); }
    P([[-0.25, -0.52], [0.25, -0.52], [0, -0.85]]);
    break;
  case 12: // patron Province: a swallow-tailed banner on a pole, two bands across it
    L(-0.6, -0.9, -0.6, 0.9, 0.12); P([[-0.55, -0.85], [0.8, -0.85], [0.5, -0.35], [0.8, 0.15], [-0.55, 0.15]]);
    L(-0.5, -0.55, 0.5, -0.55, 0.08, dark); L(-0.5, -0.15, 0.5, -0.15, 0.08, dark);
    break;
  case 13: // patron Trade: scales
    L(0, -0.75, 0, 0.75, 0.1); L(-0.8, -0.45, 0.8, -0.45, 0.1); R(0, 0.8, 0.4, 0.08, 0.03);
    for (const x of [-0.65, 0.65]) { L(x, -0.45, x - 0.25, 0.15, 0.05); L(x, -0.45, x + 0.25, 0.15, 0.05); P([[x - 0.35, 0.12], [x + 0.35, 0.12], [x + 0.2, 0.35], [x - 0.2, 0.35]]); }
    break;
  case 14: // patron Road: a signpost
    L(0, -0.6, 0, 0.9, 0.16); P([[-0.75, -0.75], [0.55, -0.75], [0.8, -0.55], [0.55, -0.35], [-0.75, -0.35]]); P([[0.75, -0.15], [-0.55, -0.15], [-0.8, 0.05], [-0.55, 0.25], [0.75, 0.25]]);
    break;
  case 15: // patron Craft: a hammer
    P([[-0.65, -0.75], [0.45, -0.75], [0.45, -0.25], [-0.65, -0.25]]); L(-0.1, -0.25, 0.45, 0.85, 0.18);
    break;
  case 16: // Builder: a carpenter's square over a house frame
    P([[-0.8, 0.0], [0, -0.75], [0.8, 0.0]]); O(0, 0.1, 0.01, 0.01); R(0, 0.45, 0.55, 0.42, 0.04, dark); L(-0.55, 0.0, -0.55, 0.87, 0.1); L(0.55, 0.0, 0.55, 0.87, 0.1); L(-0.6, 0.87, 0.6, 0.87, 0.1);
    L(-0.3, 0.2, 0.35, 0.2, 0.09); L(0.35, 0.2, 0.35, 0.75, 0.09);
    break;
  case 17: // Steward: a storehouse, white walls and a dark roof
    P([[-0.9, -0.2], [0, -0.85], [0.9, -0.2]]); R(0, 0.35, 0.7, 0.55, 0.04); R(0, 0.45, 0.22, 0.3, 0.03, dark); L(-0.7, 0.0, 0.7, 0.0, 0.07, dark);
    break;
  case 18: // Merchant: an abacus
    R(0, 0, 0.9, 0.65, 0.06); R(0, 0, 0.75, 0.5, 0.03, dark); L(-0.75, -0.15, 0.75, -0.15, 0.06);
    for (let i = 0; i < 5; i++) { const x = -0.6 + i * 0.3; C(x, -0.33, 0.1); C(x, 0.12 + (i % 2) * 0.12, 0.1); C(x, 0.36, 0.1); }
    break;
  case 19: // Envoy: a scroll
    R(0, 0, 0.62, 0.55, 0.04); R(0, -0.6, 0.78, 0.12, 0.1); R(0, 0.6, 0.78, 0.12, 0.1); for (const y of [-0.25, 0, 0.25]) L(-0.4, y, 0.4, y, 0.06, dark);
    break;
  case 20: // Broker: two cards and a plus
    R(-0.25, 0.1, 0.4, 0.58, 0.08); R(0.2, -0.05, 0.4, 0.58, 0.08, dark); R(0.25, -0.1, 0.36, 0.54, 0.07); L(0.25, -0.35, 0.25, 0.15, 0.1, dark); L(0, -0.1, 0.5, -0.1, 0.1, dark);
    break;
  case 21: // Agent: one card and a plus
    R(0, 0.05, 0.48, 0.7, 0.08); L(0, -0.25, 0, 0.35, 0.12, dark); L(-0.3, 0.05, 0.3, 0.05, 0.12, dark);
    break;
  case 22: { // Magistrate: a round arrow over a card
    O(0, 0, 0.72, 0.13); R(0, 0, 0.3, 0.42, 0.05); P([[0.55, -0.75], [0.95, -0.4], [0.5, -0.25]]);
    break;
  }
  case 23: // Settler: a traveller and a plus
    P([[-0.7, -0.2], [-0.1, -0.75], [0.5, -0.2]]); P([[-0.45, -0.15], [0.25, -0.15], [0.45, 0.85], [-0.65, 0.85]]); L(0.65, 0.1, 0.65, 0.7, 0.13); L(0.35, 0.4, 0.95, 0.4, 0.13);
    break;
  case 24: { // the bonus card: a sun crest
    C(0, 0, 0.5); for (let i = 0; i < 12; i++) { const a = (i * Math.PI) / 6; P([[Math.cos(a - 0.12) * 0.58, Math.sin(a - 0.12) * 0.58], [Math.cos(a) * 0.92, Math.sin(a) * 0.92], [Math.cos(a + 0.12) * 0.58, Math.sin(a + 0.12) * 0.58]]); }
    break;
  }
  case 25: // the chief's seal: a stamp
    R(0, -0.35, 0.3, 0.45, 0.12); R(0, 0.45, 0.75, 0.3, 0.06); R(0, 0.45, 0.5, 0.16, 0.03, dark);
    break;
  default: break;
  }
}

// ── the board ──────────────────────────────────────────────────────
const BW = 2048, BH = Math.round((2048 * MAP.board.d) / MAP.board.w), KX = BW / MAP.board.w, KZ = BH / MAP.board.d;
const wx = (x) => (x + MAP.board.w / 2) * KX, wz = (z) => (z + MAP.board.d / 2) * KZ;
const P = MAP.proj;
// the extra good each market slot costs (-1 none); src/rules.c KI_SLOT_EXTRA keeps the same list
export const SLOT_EXTRA = [-1, 1, 2, 2, 3, 4, 4];
// five washes for the provinces' land, picked so no two neighbouring provinces share one
const WASH = [0xe9d6a8, 0xd9dcae, 0xe8c9a6, 0xcfd9b8, 0xe2cfb8];
const PROV_WASH = [0, 1, 2, 3, 0, 2, 4, 1, 3, 0, 2, 1, 4];

function board() {
  const img = image(BW, BH, [0, 0, 0, 1]);
  const toPx = (lon, lat) => [(P.ox + (lon - P.lon0) * P.kx * P.scale + MAP.board.w / 2) * KX, (P.oz + (P.lat1 - lat) * P.scale + MAP.board.d / 2) * KZ];
  const grid = fillPolygons(BW, BH, loadData('land50'), toPx, () => 1);
  const mask = new Uint8Array(BW * BH);
  for (let i = 0; i < BW * BH; i++) mask[i] = grid[i] > 0 ? 1 : 0;
  let soft = Float32Array.from(mask);
  for (let pass = 0; pass < 3; pass++) {
    const tmp = new Float32Array(BW * BH), R = 5;
    for (let y = 0; y < BH; y++) { let acc = 0; for (let x = -R; x < BW + R; x++) { if (x + R < BW) acc += soft[y * BW + x + R]; if (x - R - 1 >= 0) acc -= soft[y * BW + x - R - 1]; if (x >= 0 && x < BW) tmp[y * BW + x] = acc / (2 * R + 1); } }
    const out = new Float32Array(BW * BH);
    for (let x = 0; x < BW; x++) { let acc = 0; for (let y = -R; y < BH + R; y++) { if (y + R < BH) acc += tmp[(y + R) * BW + x]; if (y - R - 1 >= 0) acc -= tmp[(y - R - 1) * BW + x]; if (y >= 0 && y < BH) out[y * BW + x] = acc / (2 * R + 1); } }
    soft = out;
  }
  // the province of each land pixel: the nearest town's, when it is near enough (else unclaimed land)
  const towns = MAP.towns.map((t) => [wx(t.x), wz(t.z), t.prov]);
  const prov = new Int8Array(BW * BH).fill(-1);
  const REACH = 1.9 * KX;
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const i = y * BW + x;
      if (!mask[i]) continue;
      let best = -1, bd = REACH;
      for (const [tx, ty, p] of towns) { const d = Math.hypot(x - tx, y - ty); if (d < bd) bd = d, best = p; }
      prov[i] = best;
    }
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const i = y * BW + x, f = soft[i], n = fbm(x / 140, y / 140, 7, 5), g = fbm(x / 16, y / 16, 3, 3);
      let col;
      if (mask[i]) {
        const p = prov[i];
        const base = p >= 0 ? hex(WASH[PROV_WASH[p]]) : hex(0xcbbf9f);
        col = mix(base, shade(base, 0.9), n * 0.8);
        col = mix(col, hex(0xb8a27a), Math.max(0, g - 0.6) * 0.6); // paper fibre
        if (f < 0.8) col = mix(col, hex(0x6f5a3c), ((0.8 - f) / 0.8) ** 2 * 0.65); // the coast inked
      } else {
        col = mix(hex(0x2c4a6e), hex(0x24405f), n);
        col = mix(col, hex(0x55789a), Math.min(1, f * 2.2) * 0.5); // shallows
        // waves: rows of overlapping arcs, faint
        const S = 26, row = Math.floor(y / (S * 0.5)), ox = (row % 2) * S * 0.5, cxw = Math.floor((x - ox) / S) * S + ox + S / 2, cyw = (row + 1) * S * 0.5;
        const d = Math.hypot(x - cxw, y - cyw), rr = d % (S * 0.17);
        if (y < cyw && d < S * 0.5 && rr < 1.6) col = mix(col, hex(0x7f9cbc), 0.22);
      }
      img.px[i * 4] = col[0], img.px[i * 4 + 1] = col[1], img.px[i * 4 + 2] = col[2], img.px[i * 4 + 3] = 1;
    }
  for (let y = 1; y < BH - 1; y++)
    for (let x = 1; x < BW - 1; x++) {
      const i = y * BW + x;
      if (mask[i] && (!mask[i - 1] || !mask[i + 1] || !mask[i - BW] || !mask[i + BW])) blend(img, x, y, hex(0x2e261c), 0.8);
      // province borders: a dotted ink line where the province changes on land
      else if (mask[i] && prov[i] >= 0 && ((prov[i + 1] !== prov[i] && mask[i + 1] && prov[i + 1] >= 0) || (prov[i + BW] !== prov[i] && mask[i + BW] && prov[i + BW] >= 0)) && ((x + y) >> 2) % 2 === 0) blend(img, x, y, hex(0x6a4a30), 0.6);
    }
  // links: a road (solid, brown) or a sea lane (dashed, pale)
  for (const r of MAP.links) {
    const pts = r.poly.map(([x, z]) => [wx(x), wz(z)]);
    if (r.sea) {
      stroke(img, pts, 12, hex(0x10233a, 0.35));
      const all = [];
      for (let i = 1; i < pts.length; i++) for (let k = 0; k < 4; k++) { const t = k / 4; all.push([pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * t, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * t]); }
      all.push(pts[pts.length - 1]);
      for (let i = 1; i < all.length; i++) if (Math.floor(i / 3) % 2 === 0) line(img, all[i - 1][0], all[i - 1][1], all[i][0], all[i][1], 5, hex(0xe8eef2, 0.9));
    } else {
      stroke(img, pts, 14, hex(0x3a2614, 0.35));
      stroke(img, pts, 8, hex(0x7a5430, 0.95));
      stroke(img, pts, 2.4, hex(0xe2c898, 0.75));
    }
  }
  // the spots: a socket in the middle of each link (ringed pale blue on a sea lane)
  for (const r of MAP.links) {
    const [x, z] = r.spot;
    circle(img, wx(x), wz(z), 19, hex(0x1e1610, 0.9));
    circle(img, wx(x), wz(z), 15.5, hex(r.sea ? 0xd8e6ee : 0xf0e2bc));
    ring(img, wx(x), wz(z), 11, 2, hex(r.sea ? 0x2c4a6e : 0x7a5430, 0.7));
  }
  // towns: a round plaza with four house spots and the goods socket in the middle; the capital in vermilion
  const HR = MAP.houseR * KX, TR = MAP.townR * KX;
  for (const t of MAP.towns) {
    const cx = wx(t.x), cy = wz(t.z), cap = t.prov < 0;
    circle(img, cx + 4, cy + 5, TR + 3, hex(0x000000, 0.28), 6);
    circle(img, cx, cy, TR, hex(cap ? 0x9a2a1e : 0x3a2c22));
    ring(img, cx, cy, TR - 6, 3, hex(cap ? 0xf0c860 : 0xe0c890, 0.9));
    if (cap) { icon(img, 11, cx, cy, TR * 0.55, hex(0xf6e2b0)); continue; }
    for (let k = 0; k < 4; k++) {
      const a = Math.PI / 4 + (k * Math.PI) / 2, hx = cx + Math.cos(a) * HR, hy = cy + Math.sin(a) * HR;
      rbox(img, hx, hy, 9, 9, 2, hex(0xe8dcc0, 0.9));
    }
    circle(img, cx, cy, 15, hex(0x1e1610));
  }
  // province seals: a round socket with the province's name under it
  for (const p of MAP.provinces) {
    circle(img, wx(p.x), wz(p.z), 30, hex(0x5a1a14, 0.85));
    ring(img, wx(p.x), wz(p.z), 25, 2.5, hex(0xf0d8a0, 0.9));
  }
  // the card areas: framed panels on the open sea, the market's slots with each slot's extra cost
  const panel = (a) => {
    const x0 = wx(a[0]), y0 = wz(a[1]), x1 = wx(a[2]), y1 = wz(a[3]);
    rbox(img, (x0 + x1) / 2 + 5, (y0 + y1) / 2 + 6, (x1 - x0) / 2, (y1 - y0) / 2, 14, hex(0x000000, 0.3), 8);
    rbox(img, (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2, 14, hex(0x1c2c40, 0.92));
    rbox(img, (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 - 8, (y1 - y0) / 2 - 8, 10, hex(0x22364e));
    for (const [ins, th] of [[8, 3]]) {
      const c = hex(0xc8a660, 0.8);
      line(img, x0 + ins, y0 + ins, x1 - ins, y0 + ins, th, c); line(img, x0 + ins, y1 - ins, x1 - ins, y1 - ins, th, c);
      line(img, x0 + ins, y0 + ins, x0 + ins, y1 - ins, th, c); line(img, x1 - ins, y0 + ins, x1 - ins, y1 - ins, th, c);
    }
  };
  for (const k of ['market', 'piles', 'hand']) panel(MAP.areas[k]);
  const cw = (MAP.card.w * KX) / 2, ch = (MAP.card.h * KZ) / 2;
  MAP.market.x.forEach((x, i) => {
    const cx = wx(x), cy = wz(MAP.market.z);
    rbox(img, cx, cy, cw + 4, ch + 4, 10, hex(0x152233));
    rbox(img, cx, cy, cw, ch, 8, hex(0x2c4460));
    // the extra cost: nothing, or one good's icon on a pale disc
    const ey = wz(MAP.market.extraZ);
    if (SLOT_EXTRA[i] < 0) { line(img, cx - 16, ey, cx + 16, ey, 5, hex(0xc8a660, 0.7)); }
    else {
      circle(img, cx, ey, 22, hex(PAPER));
      icon(img, SLOT_EXTRA[i], cx, ey, 15, hex(GOOD_RGB[SLOT_EXTRA[i]]), hex(INK, 0.55));
      line(img, cx - 40, ey - 2, cx - 28, ey - 2, 4, hex(0xf0e2bc)); line(img, cx - 34, ey - 8, cx - 34, ey + 4, 4, hex(0xf0e2bc)); // "+"
    }
  });
  MAP.piles.x.forEach((x) => {
    const cx = wx(x), cy = wz(MAP.piles.z);
    rbox(img, cx, cy, cw + 4, ch + 4, 10, hex(0x152233));
    rbox(img, cx, cy, cw, ch, 8, hex(0x2c4460));
  });
  // frame
  for (const [inset, th] of [[10, 7], [24, 2]]) {
    const c = hex(0x1a120c);
    line(img, inset, inset, BW - inset, inset, th, c); line(img, inset, BH - inset, BW - inset, BH - inset, th, c);
    line(img, inset, inset, inset, BH - inset, th, c); line(img, BW - inset, inset, BW - inset, BH - inset, th, c);
  }
  writePng(join(OUT, 'board.png'), img, true);
}

// ── the table: cedar ───────────────────────────────────────────────
function table() {
  const S = 512, img = image(S, S, [0, 0, 0, 1]);
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) {
      const plank = Math.floor(y / 128), u = x / S, v = y / S;
      const g = fbm(u * 40, v * 3 + plank * 7.1, 5, 5), ring2 = Math.sin((u * 50 + g * 9 + plank * 3) * 1.0) * 0.5 + 0.5;
      let c = mix(hex(0x4a2a18), hex(0x6e4228), 0.35 + ring2 * 0.3 + (g - 0.5) * 0.6);
      if (y % 128 < 2 || y % 128 > 125) c = shade(c, 0.5);
      img.px.set(c.slice(0, 3), (y * S + x) * 4);
      img.px[(y * S + x) * 4 + 3] = 1;
    }
  writePng(join(OUT, 'table.png'), img, true);
}

// ── HUD and card icons: 8 x 4 cells of 256 px, white silhouettes (the game tints them) ─────
function icons() {
  const img = image(2048, 1024, [0, 0, 0, 0]);
  // the second tone is cut out, so an icon drawn in ink on a card shows the card through its details
  for (let k = 0; k < 26; k++) icon(img, k, 128 + (k % 8) * 256, 128 + Math.floor(k / 8) * 256, 108, hex(0xffffff), [0, 0, 0, -0.85]);
  writePng(join(OUT, 'icons.png'), img, false);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const only = process.argv[2];
  if (!only || only === 'board') board();
  if (!only || only === 'table') table();
  if (!only || only === 'icons') icons();
}
