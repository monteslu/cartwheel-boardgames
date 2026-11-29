#!/usr/bin/env node
// Saltmark art: every texture the game loads, drawn here from the board (data/map.json, made by tools/gen-map.mjs),
// Natural Earth's coastline, shapes and noise (Node only, no other inputs).
//
//   node games/saltmark/tools/make-textures.mjs      writes games/saltmark/assets/textures/*.png
//
// board.png   the sea chart: sea and land, the coast inked, the routes (roads on land, sea lanes over water), a socket for
//             every trading post, each town's seal, its row of office squares (pips: the rank each needs) and its
//             ability badge (world x -11..11, z -6.2..6.2 on 2048 x 1154 pixels; src/layout.h uses the same numbers)
// table.png   the oak of the table
// icons.png   the HUD's 2D art: the five ability emblems, a trader, an office (256 px cells; src/view.c names the cells)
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

function board() {
  const img = image(BW, BH, [0, 0, 0, 1]);
  // the land: Natural Earth's polygons filled by scanlines (even-odd per feature)
  const toPx = (lon, lat) => [(P.ox + (lon - P.lon0) * P.kx * P.scale + MAP.board.w / 2) * KX, (P.oz + (P.lat1 - lat) * P.scale + MAP.board.d / 2) * KZ];
  const grid = fillPolygons(BW, BH, loadData('land50'), toPx, () => 1);
  const mask = new Uint8Array(BW * BH);
  for (let i = 0; i < BW * BH; i++) mask[i] = grid[i] > 0 ? 1 : 0;
  // a softened copy for the coast and the shallows
  let soft = Float32Array.from(mask);
  for (let pass = 0; pass < 3; pass++) {
    const tmp = new Float32Array(BW * BH), R = 5;
    for (let y = 0; y < BH; y++) { let acc = 0; for (let x = -R; x < BW + R; x++) { if (x + R < BW) acc += soft[y * BW + x + R]; if (x - R - 1 >= 0) acc -= soft[y * BW + x - R - 1]; if (x >= 0 && x < BW) tmp[y * BW + x] = acc / (2 * R + 1); } }
    const out = new Float32Array(BW * BH);
    for (let x = 0; x < BW; x++) { let acc = 0; for (let y = -R; y < BH + R; y++) { if (y + R < BH) acc += tmp[(y + R) * BW + x]; if (y - R - 1 >= 0) acc -= tmp[(y - R - 1) * BW + x]; if (y >= 0 && y < BH) out[y * BW + x] = acc / (2 * R + 1); } }
    soft = out;
  }
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const i = y * BW + x, f = soft[i], n = fbm(x / 120, y / 120, 7, 5), g = fbm(x / 18, y / 18, 3, 3);
      let col;
      if (mask[i]) {
        col = mix(hex(0xd9c59a), hex(0xc4ab78), n * 0.9);
        col = mix(col, hex(0xb59a68), Math.max(0, g - 0.55) * 0.8);
        if (f < 0.8) col = mix(col, hex(0x8c6f48), ((0.8 - f) / 0.8) ** 2 * 0.7); // the coast inked
      } else {
        col = mix(hex(0x6f9aa3), hex(0x5d8590), n);
        col = mix(col, hex(0x9fbcb8), Math.min(1, f * 2.2) * 0.55); // shallows
        // engraved ripple lines along the coast
        const rip = Math.sin(f * 60) * 0.5 + 0.5;
        if (f > 0.04 && f < 0.5) col = mix(col, hex(0x4e7480), rip > 0.92 ? 0.35 : 0);
      }
      img.px[i * 4] = col[0], img.px[i * 4 + 1] = col[1], img.px[i * 4 + 2] = col[2], img.px[i * 4 + 3] = 1;
    }
  // a coastline stroke from the mask edge
  for (let y = 1; y < BH - 1; y++)
    for (let x = 1; x < BW - 1; x++) {
      const i = y * BW + x;
      if (mask[i] && (!mask[i - 1] || !mask[i + 1] || !mask[i - BW] || !mask[i + BW])) blend(img, x, y, hex(0x3f3424), 0.75);
    }
  // routes: a land road (a solid brown band) or a sea lane (a dashed dark-blue band), by where the line runs
  for (const r of MAP.routes) {
    const pts = r.poly.map(([x, z]) => [wx(x), wz(z)]);
    let landN = 0;
    for (const [x, y] of pts) landN += mask[Math.round(y) * BW + Math.round(x)] || 0;
    const sea = landN < pts.length * 0.5;
    if (sea) {
      const all = [];
      for (let i = 1; i < pts.length; i++) for (let k = 0; k < 8; k++) { const t = k / 8; all.push([pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * t, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * t]); }
      all.push(pts[pts.length - 1]);
      stroke(img, pts, 11, hex(0x24434f, 0.25));
      for (let i = 1; i < all.length; i += 1) if (Math.floor(i / 3) % 2 === 0) line(img, all[i - 1][0], all[i - 1][1], all[i][0], all[i][1], 4.2, hex(0x203c48, 0.9));
    } else {
      stroke(img, pts, 13, hex(0x4a3420, 0.35));
      stroke(img, pts, 7, hex(0x8a6a44, 0.95));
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
  // frame
  for (const [inset, th] of [[10, 6], [22, 2]]) {
    line(img, inset, inset, BW - inset, inset, th, hex(0x4a3420));
    line(img, inset, BH - inset, BW - inset, BH - inset, th, hex(0x4a3420));
    line(img, inset, inset, inset, BH - inset, th, hex(0x4a3420));
    line(img, BW - inset, inset, BW - inset, BH - inset, th, hex(0x4a3420));
  }
  // a compass rose in the open sea west of Norway
  const [cxr, cyr] = [wx(-7.2), wz(-3.6)];
  ring(img, cxr, cyr, 46, 2, hex(0x3a3024, 0.7));
  for (let k = 0; k < 8; k++) {
    const a = (k * Math.PI) / 4 - Math.PI / 2, L = k % 2 ? 34 : 60, c = Math.cos(a), s = Math.sin(a);
    poly(img, [[cxr + c * L, cyr + s * L], [cxr - s * 8, cyr + c * 8], [cxr + s * 8, cyr - c * 8]], hex(k === 0 ? 0x7a2a22 : 0x3a3024, 0.85));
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
