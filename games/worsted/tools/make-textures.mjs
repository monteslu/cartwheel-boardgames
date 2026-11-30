#!/usr/bin/env node
// Worsted art: every texture the game loads, drawn here from the board (data/map.json, made by tools/gen-map.mjs),
// shapes and noise (Node only, no other inputs).
//
//   node games/worsted/tools/make-textures.mjs      writes games/worsted/assets/textures/*.png
//
// board.png   the map: Pennine moor in the west, the vale to the east, the real rivers, the canals (water between
//             towpaths) and railways (rails on sleepers) between the places, each town's block of build spaces with the
//             industries each takes, the brewing villages, the outside markets with their bonus (world x -8.2..8.2,
//             z -6.2..6.2 on 2048 x 1549 pixels; src/layout.h uses the same numbers)
// price.png   the price board: coal 1..7 and iron 1..5, two spaces a price
// table.png   the oak of the table
// icons.png   the 2D art: the six industries, coal, iron, beer, money, income, points, a link, a card (256 px cells; src/view_internal.h names them)
import { deflateSync } from 'node:zlib';
import { mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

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

function board() {
  const img = image(BW, BH, [0, 0, 0, 1]);
  // the land: the moor rises in the west (the Pennines, west of about 1.85 degrees west, and the Peak to the south-west),
  // the vale lies low and green to the east; paper and noise over it all
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const u = x / BW, v = y / BH, n = fbm(x / 160, y / 160, 7, 5), g = fbm(x / 22, y / 22, 3, 3);
      const lon = lonOf(x);
      const moor = Math.max(0, Math.min(1, (-1.72 - lon) / 0.35 + (n - 0.5) * 1.2 + (v > 0.7 ? (v - 0.7) * 1.5 * Math.max(0, -1.4 - lon) * 3 : 0)));
      let col = mix(hex(0xd8cfa4), hex(0xc6bf8a), n);           // the vale: pale meadow on paper
      col = mix(col, mix(hex(0xa89a6c), hex(0x8f7e5a), g), moor * 0.85); // the moor: heather brown
      col = mix(col, hex(0xb6a57a), Math.max(0, g - 0.6) * 0.5);
      // the paper's age toward the edges
      const e = Math.min(u, 1 - u, v, 1 - v);
      col = mix(col, hex(0x9c7d52), Math.max(0, 0.06 - e) / 0.06 * 0.45);
      img.px[(y * BW + x) * 4] = col[0], img.px[(y * BW + x) * 4 + 1] = col[1], img.px[(y * BW + x) * 4 + 2] = col[2], img.px[(y * BW + x) * 4 + 3] = 1;
    }
  // hatching on the moor: short strokes (heather), sparse
  for (let i = 0; i < 2600; i++) {
    const x = hash2(i, 1, 41) * BW, y = hash2(i, 2, 41) * BH;
    if (lonOf(x) > -1.8 + (hash2(i, 3, 41) - 0.5) * 0.15) continue;
    line(img, x, y, x + 9, y - 4, 1.6, hex(0x5e4e36, 0.35));
  }
  // rivers: soft blue with a darker edge
  for (const r of MAP.rivers) {
    /* a smooth course through its points (Catmull-Rom), meandering a little */
    const ctl = r.pts.map(([x, z]) => [wx(x), wz(z)]), pts = [];
    for (let i = 0; i < ctl.length - 1; i++) {
      const p0 = ctl[Math.max(0, i - 1)], p1 = ctl[i], p2 = ctl[i + 1], p3 = ctl[Math.min(ctl.length - 1, i + 2)];
      for (let k = 0; k < 24; k++) {
        const t = k / 24, t2 = t * t, t3 = t2 * t;
        const q = [0, 1].map((d) => 0.5 * (2 * p1[d] + (-p0[d] + p2[d]) * t + (2 * p0[d] - 5 * p1[d] + 4 * p2[d] - p3[d]) * t2 + (-p0[d] + 3 * p1[d] - 3 * p2[d] + p3[d]) * t3));
        const L = Math.hypot(p2[0] - p1[0], p2[1] - p1[1]) || 1, w = Math.sin(t * Math.PI) * 14 * (fbm(i * 3.1 + t * 4, 5, 9, 2) - 0.5) * 2;
        pts.push([q[0] - ((p2[1] - p1[1]) / L) * w, q[1] + ((p2[0] - p1[0]) / L) * w]);
      }
    }
    pts.push(ctl[ctl.length - 1]);
    stroke(img, pts, 9, hex(0x4f7488, 0.35));
    stroke(img, pts, 5.5, hex(0x88aec0, 0.95));
  }
  // lines: canals (water between towpaths), railways (rails on sleepers); a line that can be both shows both, side by side
  const drawCanal = (a, b) => {
    stroke(img, [a, b], 16, hex(0x6d5a3c, 0.9));
    stroke(img, [a, b], 10, hex(0x3d7896));
    stroke(img, [a, b], 3, hex(0x9cc6d8, 0.8));
  };
  const drawRail = (a, b) => {
    const L = Math.hypot(b[0] - a[0], b[1] - a[1]), ux = (b[0] - a[0]) / L, uy = (b[1] - a[1]) / L, nx = -uy, ny = ux;
    for (let s = 6; s < L - 3; s += 11) { const x = a[0] + ux * s, y = a[1] + uy * s; line(img, x - nx * 8, y - ny * 8, x + nx * 8, y + ny * 8, 3.2, hex(0x4a3828, 0.9)); }
    for (const o of [-4.5, 4.5]) line(img, a[0] + nx * o, a[1] + ny * o, b[0] + nx * o, b[1] + ny * o, 2.2, hex(0x2a2a2e));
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
  // each line's building spot: a pale disc where the boat or the train will stand
  for (const l of MAP.lines) {
    const [x, z] = l.mid;
    circle(img, wx(x), wz(z), 21, hex(0x2a1e14, 0.8));
    circle(img, wx(x), wz(z), 18, hex(0xefe3c2));
    ring(img, wx(x), wz(z), 12, 2, hex(l.canal && l.rail ? 0x5a4a3a : l.canal ? 0x3d7896 : 0x2a2a2e, 0.8));
  }
  const sw = (MAP.slot * KX) / 2;
  // towns and villages: a plate under the spaces; each space shows the industries it takes (a shared space split in two)
  for (const p of MAP.places) {
    const cx = wx(p.x), cy = wz(p.z), hw = (p.w * KX) / 2 + 10, hh = (p.h * KZ) / 2 + 10;
    rbox(img, cx + 3, cy + 5, hw, hh, 12, hex(0x000000, 0.28), 6);
    if (p.kind === 'm') {
      rbox(img, cx, cy, hw, hh, 12, hex(0x5a2e2a));
      rbox(img, cx, cy, hw - 4, hh - 4, 10, hex(0x7a3e36));
      p.at.forEach(([x, z], k) => {
        const sx = wx(x), sy = wz(z);
        const used = p.spaces.map((n) => n > k);
        rbox(img, sx, sy, sw - 2, sw - 2, 6, hex(used[2] ? 0xe8d8b4 : used[1] ? 0xd8c4a0 : 0xc4ae8c));
        // spaces in play only with more players: pips for 3 and 4 players
        const need = used[2] ? 2 : used[1] ? 3 : 4;
        if (need > 2) for (let i = 0; i < need; i++) circle(img, sx - sw * 0.6 + i * sw * 0.4, sy + sw * 0.7, 4.5, hex(0x5a2e2a, 0.9));
      });
      continue;
    }
    rbox(img, cx, cy, hw, hh, 12, hex(p.kind === 'v' ? 0x5a4426 : 0x3a2c22));
    p.slots.forEach((s, k) => {
      const sx = wx(p.at[k][0]), sy = wz(p.at[k][1]);
      rbox(img, sx, sy, sw - 2, sw - 2, 6, hex(0xf2e6c8));
      const inds = [...s].map((ch) => IND[ch]).sort((a, b) => a - b);
      if (inds.length === 1) {
        rbox(img, sx, sy + sw * 0.72, sw - 6, sw * 0.18, 3, hex(IND_RGB[inds[0]]));
        industry(img, inds[0], sx, sy - sw * 0.1, sw * 0.62, hex(INK), hex(0xf2e6c8));
      } else {
        line(img, sx, sy - sw + 6, sx, sy + sw - 6, 2.5, hex(0x8a7a5a));
        inds.forEach((d, h) => {
          const hx = sx + (h ? 1 : -1) * sw * 0.5;
          rbox(img, hx, sy + sw * 0.72, sw * 0.42, sw * 0.18, 3, hex(IND_RGB[d]));
          industry(img, d, hx, sy - sw * 0.1, sw * 0.38, hex(INK), hex(0xf2e6c8));
        });
      }
    });
  }
  // frame
  for (const [inset, th] of [[10, 6], [22, 2]]) {
    line(img, inset, inset, BW - inset, inset, th, hex(0x4a3420));
    line(img, inset, BH - inset, BW - inset, BH - inset, th, hex(0x4a3420));
    line(img, inset, inset, inset, BH - inset, th, hex(0x4a3420));
    line(img, BW - inset, inset, BW - inset, BH - inset, th, hex(0x4a3420));
  }
  // a compass rose on the open moor north of Todmorden
  const [cxr, cyr] = [wx(-6.9), wz(-2.6)];
  ring(img, cxr, cyr, 40, 2, hex(0x3a3024, 0.7));
  for (let k = 0; k < 8; k++) {
    const a = (k * Math.PI) / 4 - Math.PI / 2, L = k % 2 ? 28 : 52, c = Math.cos(a), s = Math.sin(a);
    poly(img, [[cxr + c * L, cyr + s * L], [cxr - s * 7, cyr + c * 7], [cxr + s * 7, cyr - c * 7]], hex(k === 0 ? 0x7a2a22 : 0x3a3024, 0.85));
  }
  writePng(join(OUT, 'board.png'), img, true);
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
function icons() {
  const N = 16, img = image(256 * N, 256, [0, 0, 0, 0]);
  const C = (k) => 128 + k * 256;
  for (let k = 0; k < 6; k++) industry(img, k, C(k), 132, 100, hex(0xf6ecd2), [0, 0, 0, 0]);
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
  writePng(join(OUT, 'icons.png'), img, false);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  board();
  prices();
  table();
  icons();
}
