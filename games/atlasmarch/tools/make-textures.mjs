#!/usr/bin/env node
// Atlas March art: every texture the game loads, drawn here from the board (tools/gen-map.mjs rasters and
// data/map.json), Natural Earth's countries, shapes and noise (Node only, no other inputs).
//
//   node games/atlasmarch/tools/make-textures.mjs      writes games/atlasmarch/assets/textures/*.png
//
// board.png   the world map: a sea of old blue-green with a faint graticule, each continent's land in its own matte
//             colour (neighbouring regions a shade apart), the coast inked with a pale shallow-water rim, region
//             borders in fine ink, the sea lanes dashed over the water (2048 px across the board's 24 world units)
// table.png   the walnut of the table
// icons.png   the HUD's and the cards' 2D art (256 px cells; src/view_internal.h names them): 0 foot, 1 horse,
//             2 cannon (the three card designs), 3 wild, 4 capital, 5 a troop, 6 a card, 7 a die
import { deflateSync } from 'node:zlib';
import { mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'textures');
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

import { edgeDistance } from '../../common/geo/geo.mjs';
import { rasterize, proj, LON0 } from './gen-map.mjs';
const MAP = JSON.parse(readFileSync(join(HERE, '..', 'data', 'map.json'), 'utf8'));

// ── the board ──────────────────────────────────────────────────────
const BW = 2048;
const SEA_DEEP = 0x163a46, SEA_SHALLOW = 0x2f5e68, INK = 0x231a12; // a deep sea, so the pale lands stand off it at 3:1 along every coast
export function board(path = join(OUT, 'board.png')) {
  const R = rasterize(BW);
  const { rw, rh, region, country } = R;
  const K = rw / MAP.boardW;
  const img = image(rw, rh, [0, 0, 0, 1]);
  const land = new Int8Array(rw * rh);
  for (let i = 0; i < rw * rh; i++) land[i] = country[i] >= 0 ? 1 : 0;
  const coast = edgeDistance(rw, rh, land, 24);
  const borders = edgeDistance(rw, rh, region, 8, (a, b) => a >= 0 && b >= 0);
  // shades: neighbouring regions of one continent a step apart (greedy colouring over the board's own neighbours)
  const shadeOf = new Array(MAP.regions.length).fill(0);
  for (let r = 0; r < MAP.regions.length; r++) {
    const used = new Set(MAP.adj[r].filter((j) => j < r && MAP.regions[j].cont === MAP.regions[r].cont).map((j) => shadeOf[j]));
    let k = 0;
    while (used.has(k)) k++;
    shadeOf[r] = k;
  }
  const SH = [1.0, 0.88, 1.1, 0.94];
  const LAND_LIFT = 1.3; // pale lands over the deep sea: 3:1 along the coasts at the table camera
  for (let y = 0; y < rh; y++)
    for (let x = 0; x < rw; x++) {
      const i = y * rw + x, u = x / rw, v = y / rh;
      const n = fbm(u * 18, v * 9, 3, 5), fine = vnoise(x * 0.9, y * 0.9, 11);
      let c;
      if (!land[i]) {
        const t = Math.max(0, 1 - coast[i] / 12);
        c = mix(hex(SEA_DEEP), hex(SEA_SHALLOW), t * t * 0.5);
        c = shade(c, 0.9 + n * 0.22 + (fine - 0.5) * 0.04);
        // old-map ripple lines following the coast
        const rip = coast[i] > 3 && coast[i] < 20 && Math.abs(((coast[i] - 3) % 6) - 3) < 0.6 ? 0.1 * (1 - coast[i] / 20) : 0;
        c = mix(c, hex(0xd8e4d4), rip);
      } else {
        const r = region[i];
        const base = r >= 0 ? hex(MAP.conts[MAP.regions[r].cont].rgb) : hex(0xa89c86);
        c = shade(base, LAND_LIFT * (r >= 0 ? SH[shadeOf[r] % 4] : 0.9) * (0.86 + n * 0.28 + (fine - 0.5) * 0.05));
        // a touch lighter inland, darker by the coast
        c = shade(c, 0.93 + 0.07 * Math.min(1, coast[i] / 16));
      }
      img.px.set(c.slice(0, 3), i * 4);
      img.px[i * 4 + 3] = 1;
    }
  // graticule: every 30 degrees, faint, over the sea only
  for (let lon = LON0 + 19; lon < LON0 + 360; lon += 30)
    for (let lat = -56; lat <= 84; lat += 0.05) {
      const [bx, by] = proj(lon, lat), px = Math.floor(bx * K), py = Math.floor(by * K);
      if (px >= 0 && py >= 0 && px < rw && py < rh && !land[py * rw + px]) blend(img, px, py, hex(0xe8efe0), 0.12);
    }
  for (let lat = -30; lat <= 60; lat += 30)
    for (let lon = LON0; lon < LON0 + 360; lon += 0.05) {
      const [bx, by] = proj(lon, lat), px = Math.floor(bx * K), py = Math.floor(by * K);
      if (px >= 0 && py >= 0 && px < rw && py < rh && !land[py * rw + px]) blend(img, px, py, hex(0xe8efe0), lat === 0 ? 0.2 : 0.12);
    }
  // ink: the coast (strong) and the region borders (fine)
  for (let i = 0; i < rw * rh; i++) {
    const x = i % rw, y = (i - x) / rw;
    if (land[i]) blend(img, x, y, hex(INK), Math.max(0, Math.min(1, 1.9 - coast[i] * 1.0)) * 0.85);
    else blend(img, x, y, hex(INK), Math.max(0, Math.min(1, 1.2 - coast[i])) * 0.5);
    if (land[i] && borders[i] < 2) blend(img, x, y, hex(INK), Math.max(0, Math.min(1, 1.7 - borders[i])) * 0.75);
  }
  // sea lanes: dashes over the water between the two armies (the edge strait: each half runs off its side)
  const wpx = (g) => [(g.x + MAP.boardW / 2) * K, (g.z + MAP.boardD / 2) * K];
  const dash = (ax, ay, bx, by) => {
    const L = Math.hypot(bx - ax, by - ay), steps = Math.ceil(L / 2);
    for (let s = 0; s <= steps; s++) {
      const t = s / steps, x = ax + (bx - ax) * t, y = ay + (by - ay) * t, along = t * L;
      if (along % 22 > 13) continue;
      const xi = Math.floor(x), yi = Math.floor(y);
      if (xi < 0 || yi < 0 || xi >= rw || yi >= rh || land[yi * rw + xi]) continue;
      circle(img, x, y, 2.2, hex(0xf3ead2, 0.85), 1.2);
    }
  };
  for (const [k, [a, b]] of MAP.sea.entries()) {
    const [ax, ay] = wpx(MAP.regions[a]), [bx, by] = wpx(MAP.regions[b]);
    if (k === 0) { const my = (ay + by) / 2 - 20; dash(ax, ay, -10, my); dash(bx, by, rw + 10, my); }
    else dash(ax, ay, bx, by);
  }
  writePng(path, img, true);
}

// ── the table: walnut ──────────────────────────────────────────────
function table() {
  const S = 512, img = image(S, S, [0, 0, 0, 1]);
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) {
      const plank = Math.floor(y / 128), u = x / S, v = y / S;
      const g = fbm(u * 40, v * 3 + plank * 7.1, 5, 5), ring2 = Math.sin((u * 50 + g * 9 + plank * 3) * 1.0) * 0.5 + 0.5;
      // a calm grain: a busy one is all weak edges round the board
      let c = mix(hex(0x2a1a10), hex(0x4a3020), 0.4 + ring2 * 0.16 + (g - 0.5) * 0.3);
      if (y % 128 < 2 || y % 128 > 125) c = shade(c, 0.75);
      img.px.set(c.slice(0, 3), (y * S + x) * 4);
      img.px[(y * S + x) * 4 + 3] = 1;
    }
  writePng(join(OUT, 'table.png'), img, true);
}

// ── icons: 0 foot, 1 horse, 2 cannon, 3 wild, 4 capital, 5 troop, 6 card, 7 die ─────
export function design(img, k, cx, cy, s, col) {
  if (k === 0) { // a foot soldier: helmet, shoulders, a spear
    circle(img, cx - s * 0.1, cy - s * 0.48, s * 0.22, col);
    poly(img, [[cx - s * 0.38, cy - s * 0.62], [cx + s * 0.18, cy - s * 0.62], [cx + s * 0.1, cy - s * 0.48], [cx - s * 0.32, cy - s * 0.48]], col);
    poly(img, [[cx - s * 0.5, cy + s * 0.85], [cx - s * 0.42, cy - s * 0.15], [cx - s * 0.1, cy - s * 0.25], [cx + s * 0.22, cy - s * 0.15], [cx + s * 0.3, cy + s * 0.85]], col);
    line(img, cx + s * 0.5, cy - s * 0.95, cx + s * 0.5, cy + s * 0.9, s * 0.1, col);
    poly(img, [[cx + s * 0.5, cy - s * 1.0], [cx + s * 0.62, cy - s * 0.72], [cx + s * 0.38, cy - s * 0.72]], col);
  } else if (k === 1) { // a horse's head and neck
    poly(img, [[cx - s * 0.55, cy + s * 0.9], [cx - s * 0.5, cy + s * 0.1], [cx - s * 0.3, cy - s * 0.45], [cx - s * 0.05, cy - s * 0.75], [cx + s * 0.02, cy - s * 0.98],
      [cx + s * 0.14, cy - s * 0.72], [cx + s * 0.45, cy - s * 0.48], [cx + s * 0.7, cy - s * 0.12], [cx + s * 0.62, cy + s * 0.05], [cx + s * 0.35, cy - s * 0.02],
      [cx + s * 0.15, cy + s * 0.1], [cx + s * 0.25, cy + s * 0.5], [cx + s * 0.4, cy + s * 0.9]], col);
    circle(img, cx + s * 0.1, cy - s * 0.45, s * 0.07, hex(0x000000, 0.45));
  } else if (k === 2) { // a cannon: a barrel on a wheel
    const a = -0.42, ca = Math.cos(a), sa = Math.sin(a), L = s * 0.95, Wd = s * 0.2;
    const bx = cx - s * 0.55, by = cy + s * 0.25;
    poly(img, [[bx - sa * Wd * 1.3, by + ca * Wd * 1.3], [bx + sa * Wd * 1.3, by - ca * Wd * 1.3], [bx + ca * L * 1.45 + sa * Wd * 0.8, by + sa * L * 1.45 - ca * Wd * 0.8],
      [bx + ca * L * 1.45 - sa * Wd * 0.8, by + sa * L * 1.45 + ca * Wd * 0.8]], col);
    ring(img, cx - s * 0.15, cy + s * 0.45, s * 0.36, s * 0.13, col);
    circle(img, cx - s * 0.15, cy + s * 0.45, s * 0.09, col);
    for (let i = 0; i < 6; i++) { const t = (i / 6) * Math.PI * 2; line(img, cx - s * 0.15, cy + s * 0.45, cx - s * 0.15 + Math.cos(t) * s * 0.34, cy + s * 0.45 + Math.sin(t) * s * 0.34, s * 0.06, col); }
  } else if (k === 3) { // wild: a four-point star in a ring
    ring(img, cx, cy, s * 0.82, s * 0.12, col);
    poly(img, [[cx, cy - s * 0.66], [cx + s * 0.16, cy - s * 0.16], [cx + s * 0.66, cy], [cx + s * 0.16, cy + s * 0.16], [cx, cy + s * 0.66], [cx - s * 0.16, cy + s * 0.16], [cx - s * 0.66, cy], [cx - s * 0.16, cy - s * 0.16]], col);
  } else if (k === 4) { // a capital: a keep with a pennant
    rbox(img, cx, cy + s * 0.3, s * 0.48, s * 0.55, s * 0.04, col);
    for (let i = -1; i <= 1; i++) rbox(img, cx + i * s * 0.34, cy - s * 0.32, s * 0.11, s * 0.12, s * 0.02, col);
    rbox(img, cx, cy + s * 0.55, s * 0.14, s * 0.28, s * 0.12, hex(0x000000, 0.45));
    line(img, cx, cy - s * 0.4, cx, cy - s * 1.0, s * 0.06, col);
    poly(img, [[cx, cy - s * 1.0], [cx + s * 0.42, cy - s * 0.88], [cx, cy - s * 0.74]], col);
  } else if (k === 5) { // a troop: a wooden pawn
    circle(img, cx, cy - s * 0.5, s * 0.3, col);
    poly(img, [[cx - s * 0.18, cy - s * 0.25], [cx + s * 0.18, cy - s * 0.25], [cx + s * 0.45, cy + s * 0.7], [cx - s * 0.45, cy + s * 0.7]], col);
    rbox(img, cx, cy + s * 0.78, s * 0.6, s * 0.14, s * 0.06, col);
  } else if (k === 6) { // a card
    rbox(img, cx, cy, s * 0.55, s * 0.8, s * 0.1, col);
    rbox(img, cx, cy, s * 0.42, s * 0.67, s * 0.06, hex(0x000000, 0.3));
  } else { // a die
    rbox(img, cx, cy, s * 0.72, s * 0.72, s * 0.16, col);
    for (const [dx, dy] of [[-0.36, -0.36], [0.36, 0.36], [0, 0], [0.36, -0.36], [-0.36, 0.36]]) circle(img, cx + dx * s, cy + dy * s, s * 0.11, hex(0x000000, 0.7));
  }
}
function icons() {
  const img = image(2048, 256, [0, 0, 0, 0]);
  for (let k = 0; k < 8; k++) design(img, k, 128 + k * 256, 128, 100, hex(0xffffff));
  writePng(join(OUT, 'icons.png'), img, false);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const only = process.argv[2];
  if (only === '--preview') { board(process.argv[3]); process.exit(0); }
  board();
  table();
  icons();
}
