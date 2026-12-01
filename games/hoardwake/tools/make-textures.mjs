#!/usr/bin/env node
// Hoardwake art: the textures the game loads, drawn here from shapes and noise (Node only, no other inputs but the
// game's own warren data in src/warren.c).
//
//   node games/hoardwake/tools/make-textures.mjs      writes games/hoardwake/assets/textures/*.png
//
// table.png   the dark wooden table
// board.png   the warren board: rooms, tunnels with their footprints, fangs, locks and one-way arrows, the deep line
// art.png     2D icons the cards and the HUD draw (256 px cells, 8 to a row; src/view.c names the cells ART_*).
//             Loaded as a 2D picture, so no .cwimport.
import { deflateSync } from 'node:zlib';
import { mkdirSync, writeFileSync, rmSync, readFileSync } from 'node:fs';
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
function writePng(name, img, ktx = true) {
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
  writeFileSync(join(OUT, name), png);
  if (ktx) writeFileSync(join(OUT, `${name}.cwimport`), "texture.format = ktx2\ntexture.mode = uastc\ntexture.color = srgb\n");
  else rmSync(join(OUT, `${name}.cwimport`), { force: true });
  console.log(`${name} ${w}x${h} ${png.length} bytes`);
}
// colours are painted in linear light and stored as sRGB
const srgb2lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
const lin2srgb = (c) => { c = Math.max(0, Math.min(1, c)); return c <= 0.0031308 ? c * 12.92 : 1.055 * c ** (1 / 2.4) - 0.055; };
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
function rng(seed) {
  let s = seed >>> 0;
  return () => { s = (s + 0x6d2b79f5) >>> 0; let t = s; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

// ── an image with SDF shape painting (antialiased by distance) ─────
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
// paint where sdf(x, y) < 0 (pixel centres, distance in pixels); col may be a function of (x, y)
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
const ellipse = (img, cx, cy, rx, ry, col, rot = 0) => paint(img, [cx - Math.max(rx, ry), cy - Math.max(rx, ry), cx + Math.max(rx, ry), cy + Math.max(rx, ry)], (x, y) => {
  const c = Math.cos(rot), s = Math.sin(rot), dx = x - cx, dy = y - cy, u = dx * c + dy * s, v = -dx * s + dy * c;
  const k = Math.hypot(u / rx, v / ry);
  return (k - 1) * Math.min(rx, ry);
}, col);
function rbox(img, cx, cy, hw, hh, r, col, rot = 0, soft = 1) {
  const R = Math.hypot(hw, hh);
  paint(img, [cx - R, cy - R, cx + R, cy + R], (x, y) => {
    const c = Math.cos(rot), s = Math.sin(rot), dx = x - cx, dy = y - cy;
    const u = Math.abs(dx * c + dy * s) - hw + r, v = Math.abs(-dx * s + dy * c) - hh + r;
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
// a polyline drawn as round-capped segments
const stroke = (img, pts, t, col) => { for (let i = 1; i < pts.length; i++) line(img, pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], t, col); };


// ── the warren, read from the game's own data (src/warren.c), so the board always matches the rules ─────────
const WARREN = readFileSync(join(HERE, '..', 'src', 'warren.c'), 'utf8');
const ROOMS = [...WARREN.matchAll(/\[(\d+)\] = \{ "([^"]+)", ([\d.]+)f, ([\d.]+)f, (RM_\w+), (\d), (\d+) \}/g)]
  .map((m) => ({ i: +m[1], name: m[2], gx: +m[3], gz: +m[4], kind: m[5], deep: +m[6], value: +m[7] }));
const EDGES = [...WARREN.matchAll(/\{ (\d+|HW_OUTSIDE), (\d+|HW_OUTSIDE), (\d), (\d), (\d), (\d) \}/g)]
  .map((m) => ({ a: m[1] === 'HW_OUTSIDE' ? 29 : +m[1], b: m[2] === 'HW_OUTSIDE' ? 29 : +m[2], boots: +m[3], fangs: +m[4], locked: +m[5], oneway: +m[6] }));
if (ROOMS.length !== 29 || EDGES.length < 40) throw new Error(`make-textures: read ${ROOMS.length} rooms and ${EDGES.length} tunnels from warren.c`);
const OUTSIDE = { gx: 0.2, gz: -0.7 }; // beyond the gate (src/layout.h ly_room)
const roomAt = (i) => (i === 29 ? OUTSIDE : ROOMS.find((r) => r.i === i));

// the board picture covers these grid bounds (src/layout.h keeps the same numbers)
const GX0 = -1.6, GX1 = 13.6, GZ0 = -1.7, GZ1 = 9.3, DEEP = 4.05;
const BW = 2048, BH = 1484;
const PX = (gx) => ((gx - GX0) / (GX1 - GX0)) * BW;
const PY = (gz) => ((gz - GZ0) / (GZ1 - GZ0)) * BH; // the gate at the top of the picture, the depths at the bottom (the plane lies with the depths away from the players)
const U = BW / (GX1 - GX0); // pixels per grid unit

// ── icons (also used on the board) ─────────────────────────────────
const INK = hex(0x1c1610), PALE = hex(0xfdf6e6);
function diamond(img, cx, cy, s, col) { // skill
  poly(img, [[cx, cy - s * 0.95], [cx + s * 0.72, cy - s * 0.15], [cx, cy + s * 0.95], [cx - s * 0.72, cy - s * 0.15]], col);
  poly(img, [[cx, cy - s * 0.95], [cx + s * 0.72, cy - s * 0.15], [cx, cy - s * 0.15]], mix(col, PALE, 0.45));
  poly(img, [[cx - s * 0.72, cy - s * 0.15], [cx, cy - s * 0.15], [cx, cy + s * 0.95]], shade(col, 0.7));
  circle(img, cx - s * 0.18, cy - s * 0.4, s * 0.09, PALE);
}
function sword(img, cx, cy, s, col) {
  poly(img, [[cx + s * 0.78, cy - s * 0.82], [cx + s * 0.62, cy - s * 0.48], [cx - s * 0.25, cy + s * 0.4], [cx - s * 0.4, cy + s * 0.25], [cx + s * 0.48, cy - s * 0.62]], col);
  line(img, cx + s * 0.7, cy - s * 0.74, cx - s * 0.3, cy + s * 0.3, s * 0.05, mix(col, PALE, 0.6));
  line(img, cx - s * 0.6, cy + s * 0.08, cx - s * 0.08, cy + s * 0.6, s * 0.14, hex(0xc89a40));
  line(img, cx - s * 0.32, cy + s * 0.32, cx - s * 0.72, cy + s * 0.72, s * 0.16, hex(0x6a4428));
  circle(img, cx - s * 0.78, cy + s * 0.78, s * 0.12, hex(0xc89a40));
}
function boot(img, cx, cy, s, col) {
  poly(img, [[cx - s * 0.45, cy - s * 0.85], [cx + s * 0.15, cy - s * 0.85], [cx + s * 0.18, cy + s * 0.2], [cx + s * 0.8, cy + s * 0.38], [cx + s * 0.82, cy + s * 0.75], [cx - s * 0.5, cy + s * 0.75]], col);
  rbox(img, cx - s * 0.15, cy - s * 0.78, s * 0.34, s * 0.1, s * 0.03, shade(col, 0.65));
  rbox(img, cx + s * 0.15, cy + s * 0.72, s * 0.68, s * 0.08, s * 0.03, shade(col, 0.5));
  line(img, cx - s * 0.1, cy - s * 0.45, cx + s * 0.12, cy - s * 0.45, s * 0.05, shade(col, 0.6));
  line(img, cx - s * 0.1, cy - s * 0.2, cx + s * 0.12, cy - s * 0.2, s * 0.05, shade(col, 0.6));
}
function bellShape(img, cx, cy, s, col) {
  poly(img, [[cx - s * 0.18, cy - s * 0.62], [cx + s * 0.18, cy - s * 0.62], [cx + s * 0.36, cy - s * 0.2], [cx + s * 0.42, cy + s * 0.3], [cx + s * 0.58, cy + s * 0.48], [cx - s * 0.58, cy + s * 0.48], [cx - s * 0.42, cy + s * 0.3], [cx - s * 0.36, cy - s * 0.2]], col);
  circle(img, cx, cy - s * 0.66, s * 0.1, shade(col, 0.7));
  circle(img, cx, cy + s * 0.6, s * 0.13, shade(col, 0.7));
}
function noise(img, cx, cy, s, col) { // a bell ringing
  bellShape(img, cx - s * 0.2, cy, s * 0.95, col);
  for (const r of [0.55, 0.82]) {
    const pts = [];
    for (let i = 0; i <= 12; i++) { const a = -0.7 + (i / 12) * 1.4; pts.push([cx + s * 0.05 + Math.cos(a) * r * s, cy - s * 0.05 + Math.sin(a) * r * s]); }
    stroke(img, pts, s * 0.09, col);
  }
}
function hush(img, cx, cy, s, col) { // a bell held still: a bell under a crescent moon
  bellShape(img, cx, cy + s * 0.12, s * 0.85, shade(col, 0.9));
  const pts = [], mx = cx + s * 0.42, my = cy - s * 0.52;
  for (let i = 0; i <= 16; i++) { const a = Math.PI * 0.35 + (i / 16) * Math.PI * 1.3; pts.push([mx + Math.cos(a) * s * 0.36, my + Math.sin(a) * s * 0.36]); }
  for (let i = 16; i >= 0; i--) { const a = Math.PI * 0.45 + (i / 16) * Math.PI * 1.1; pts.push([mx + s * 0.14 + Math.cos(a) * s * 0.28, my - s * 0.04 + Math.sin(a) * s * 0.28]); }
  poly(img, pts, hex(0xf6e8b0));
}
function coin(img, cx, cy, s, col) { // gold
  circle(img, cx + s * 0.22, cy - s * 0.2, s * 0.55, shade(col, 0.7));
  circle(img, cx - s * 0.1, cy + s * 0.1, s * 0.62, shade(col, 0.75));
  circle(img, cx - s * 0.1, cy + s * 0.1, s * 0.54, col);
  ring(img, cx - s * 0.1, cy + s * 0.1, s * 0.4, s * 0.06, shade(col, 0.7));
  rbox(img, cx - s * 0.1, cy + s * 0.1, s * 0.08, s * 0.24, s * 0.03, shade(col, 0.65));
}
function cards(img, cx, cy, s, col) { // draw a card
  rbox(img, cx - s * 0.15, cy + s * 0.05, s * 0.45, s * 0.65, s * 0.08, shade(col, 0.6), -0.18);
  rbox(img, cx + s * 0.05, cy, s * 0.45, s * 0.65, s * 0.08, PALE);
  line(img, cx + s * 0.05, cy - s * 0.3, cx + s * 0.05, cy + s * 0.3, s * 0.15, col);
  line(img, cx - s * 0.25, cy, cx + s * 0.35, cy, s * 0.15, col);
}
function heart(img, cx, cy, s, col) {
  circle(img, cx - s * 0.32, cy - s * 0.25, s * 0.38, col);
  circle(img, cx + s * 0.32, cy - s * 0.25, s * 0.38, col);
  poly(img, [[cx - s * 0.68, cy - s * 0.12], [cx + s * 0.68, cy - s * 0.12], [cx, cy + s * 0.78]], col);
  circle(img, cx - s * 0.4, cy - s * 0.38, s * 0.1, mix(col, PALE, 0.6));
}
function rune(img, cx, cy, s, col) { // a rune step: a glyph in a ring
  ring(img, cx, cy, s * 0.72, s * 0.12, col);
  const pts = [];
  for (let i = 0; i < 8; i++) { const a = -Math.PI / 2 + (i / 8) * Math.PI * 2, r = i % 2 ? s * 0.16 : s * 0.52; pts.push([cx + Math.cos(a) * r, cy + Math.sin(a) * r]); }
  poly(img, pts, col);
  for (let i = 0; i < 4; i++) { const a = i * Math.PI / 2 + Math.PI / 4; circle(img, cx + Math.cos(a) * s * 0.92, cy + Math.sin(a) * s * 0.92, s * 0.08, col); }
}
function removeCard(img, cx, cy, s, col) { // remove a card: a card in a flame
  rbox(img, cx, cy + s * 0.1, s * 0.42, s * 0.6, s * 0.08, PALE, 0.2);
  poly(img, [[cx - s * 0.6, cy + s * 0.8], [cx - s * 0.5, cy + s * 0.1], [cx - s * 0.2, cy + s * 0.4], [cx, cy - s * 0.25], [cx + s * 0.25, cy + s * 0.35], [cx + s * 0.5, cy], [cx + s * 0.6, cy + s * 0.8]], col);
  poly(img, [[cx - s * 0.3, cy + s * 0.8], [cx - s * 0.15, cy + s * 0.45], [cx, cy + s * 0.6], [cx + s * 0.15, cy + s * 0.35], [cx + s * 0.3, cy + s * 0.8]], hex(0xffe070));
}
function star(img, cx, cy, s, col) { // points
  const pts = [];
  for (let i = 0; i < 10; i++) { const a = -Math.PI / 2 + (i / 10) * Math.PI * 2, r = i % 2 ? s * 0.42 : s * 0.95; pts.push([cx + Math.cos(a) * r, cy + Math.sin(a) * r]); }
  poly(img, pts, col);
  circle(img, cx, cy, s * 0.22, mix(col, PALE, 0.5));
}
function claws(img, cx, cy, s, col) { // danger
  for (let k = -1; k <= 1; k++) {
    const pts = [];
    for (let i = 0; i <= 10; i++) { const t = i / 10; pts.push([cx + k * s * 0.42 + Math.sin(t * 1.4) * s * 0.25 - s * 0.1, cy - s * 0.8 + t * s * 1.6]); }
    for (let i = 1; i < pts.length; i++) line(img, pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], s * (0.24 - Math.abs(i - 5) * 0.035), col);
  }
}
function eye(img, cx, cy, s, col) { // the dragon's mark: a slit eye
  ellipse(img, cx, cy, s * 0.95, s * 0.55, col);
  ellipse(img, cx, cy, s * 0.8, s * 0.42, hex(0xffd040));
  ellipse(img, cx, cy, s * 0.12, s * 0.4, INK);
  circle(img, cx - s * 0.25, cy - s * 0.15, s * 0.07, PALE);
}
function gem(img, cx, cy, s, col) { // a treasure
  poly(img, [[cx - s * 0.7, cy - s * 0.25], [cx - s * 0.35, cy - s * 0.7], [cx + s * 0.35, cy - s * 0.7], [cx + s * 0.7, cy - s * 0.25], [cx, cy + s * 0.85]], col);
  poly(img, [[cx - s * 0.7, cy - s * 0.25], [cx + s * 0.7, cy - s * 0.25], [cx, cy + s * 0.85]], shade(col, 0.75));
  poly(img, [[cx - s * 0.35, cy - s * 0.7], [cx + s * 0.35, cy - s * 0.7], [cx + s * 0.18, cy - s * 0.25], [cx - s * 0.18, cy - s * 0.25]], mix(col, PALE, 0.5));
}
function key(img, cx, cy, s, col) {
  ring(img, cx - s * 0.42, cy - s * 0.38, s * 0.3, s * 0.16, col);
  line(img, cx - s * 0.2, cy - s * 0.16, cx + s * 0.7, cy + s * 0.74, s * 0.16, col);
  line(img, cx + s * 0.38, cy + s * 0.42, cx + s * 0.6, cy + s * 0.2, s * 0.14, col);
  line(img, cx + s * 0.56, cy + s * 0.6, cx + s * 0.76, cy + s * 0.4, s * 0.14, col);
}
function satchel(img, cx, cy, s, col) {
  ring(img, cx, cy - s * 0.35, s * 0.38, s * 0.1, shade(col, 0.7));
  rbox(img, cx, cy + s * 0.25, s * 0.78, s * 0.55, s * 0.18, col);
  rbox(img, cx, cy - s * 0.05, s * 0.8, s * 0.22, s * 0.1, shade(col, 0.8));
  rbox(img, cx, cy + s * 0.12, s * 0.12, s * 0.12, s * 0.03, hex(0xe0c060));
}
function crown(img, cx, cy, s, col) {
  poly(img, [[cx - s * 0.8, cy + s * 0.5], [cx - s * 0.85, cy - s * 0.45], [cx - s * 0.4, cy - s * 0.05], [cx, cy - s * 0.7], [cx + s * 0.4, cy - s * 0.05], [cx + s * 0.85, cy - s * 0.45], [cx + s * 0.8, cy + s * 0.5]], col);
  rbox(img, cx, cy + s * 0.55, s * 0.82, s * 0.14, s * 0.04, shade(col, 0.75));
  for (const x of [-0.85, 0, 0.85]) circle(img, cx + x * s, cy + (x ? -0.5 : -0.75) * s, s * 0.11, hex(0xe04050));
}
function chest(img, cx, cy, s, col) { // a cache
  rbox(img, cx, cy + s * 0.25, s * 0.82, s * 0.48, s * 0.06, col);
  rbox(img, cx, cy - s * 0.32, s * 0.82, s * 0.3, s * 0.2, mix(col, PALE, 0.15));
  rbox(img, cx, cy - s * 0.02, s * 0.86, s * 0.07, s * 0.02, hex(0xd0a040));
  rbox(img, cx, cy + s * 0.05, s * 0.13, s * 0.17, s * 0.03, hex(0xd0a040));
  line(img, cx - s * 0.5, cy - s * 0.55, cx - s * 0.5, cy + s * 0.7, s * 0.07, hex(0xd0a040));
  line(img, cx + s * 0.5, cy - s * 0.55, cx + s * 0.5, cy + s * 0.7, s * 0.07, hex(0xd0a040));
}
function crystal(img, cx, cy, s, col) {
  for (const [dx, h, w, r] of [[-0.42, 0.7, 0.2, -0.3], [0.42, 0.75, 0.2, 0.3], [0, 1.0, 0.26, 0]]) {
    const bx = cx + dx * s, by = cy + s * 0.8, c = Math.cos(r), sn = Math.sin(r), tip = [bx + sn * h * s * 1.6, by - c * h * s * 1.6];
    poly(img, [[bx - w * s, by], [bx - w * s + sn * h * s * 1.2, by - c * h * s * 1.2], tip, [bx + w * s + sn * h * s * 1.2, by - c * h * s * 1.2], [bx + w * s, by]], dx ? shade(col, 0.85) : col);
    poly(img, [[bx, by], [bx + sn * h * s * 1.2, by - c * h * s * 1.2], tip, [bx + w * s + sn * h * s * 1.2, by - c * h * s * 1.2], [bx + w * s, by]], mix(col, PALE, 0.35));
  }
}
function lantern(img, cx, cy, s, col) { // a shop
  ring(img, cx, cy - s * 0.75, s * 0.14, s * 0.07, INK);
  poly(img, [[cx - s * 0.42, cy - s * 0.42], [cx, cy - s * 0.66], [cx + s * 0.42, cy - s * 0.42]], INK);
  rbox(img, cx, cy + s * 0.12, s * 0.38, s * 0.52, s * 0.08, hex(0xffd060));
  rbox(img, cx, cy + s * 0.12, s * 0.18, s * 0.3, s * 0.05, hex(0xfff4c0));
  for (const x of [-0.4, 0.4]) line(img, cx + x * s, cy - s * 0.42, cx + x * s, cy + s * 0.65, s * 0.08, INK);
  rbox(img, cx, cy + s * 0.68, s * 0.5, s * 0.08, s * 0.03, INK);
}
function fang(img, cx, cy, s, col) { // a monster in a tunnel: two fangs
  for (const x of [-0.35, 0.35]) poly(img, [[cx + x * s - s * 0.3, cy - s * 0.6], [cx + x * s + s * 0.3, cy - s * 0.6], [cx + x * s + s * 0.05, cy + s * 0.8]], col);
  rbox(img, cx, cy - s * 0.68, s * 0.8, s * 0.14, s * 0.06, hex(0x9a1a22));
}
function lock(img, cx, cy, s, col) {
  ring(img, cx, cy - s * 0.3, s * 0.34, s * 0.14, shade(col, 0.8));
  rbox(img, cx, cy + s * 0.3, s * 0.62, s * 0.5, s * 0.1, col);
  circle(img, cx, cy + s * 0.2, s * 0.12, INK);
  line(img, cx, cy + s * 0.22, cx, cy + s * 0.5, s * 0.1, INK);
}
function dragon(img, cx, cy, s, col) { // the dragon's head, side on
  poly(img, [[cx - s * 0.85, cy + s * 0.55], [cx - s * 0.6, cy - s * 0.2], [cx - s * 0.1, cy - s * 0.55], [cx + s * 0.55, cy - s * 0.35], [cx + s * 0.92, cy - s * 0.05], [cx + s * 0.9, cy + s * 0.1], [cx + s * 0.3, cy + s * 0.12], [cx + s * 0.75, cy + s * 0.35], [cx + s * 0.2, cy + s * 0.42], [cx - s * 0.3, cy + s * 0.7]], col);
  poly(img, [[cx - s * 0.25, cy - s * 0.48], [cx - s * 0.7, cy - s * 0.95], [cx - s * 0.05, cy - s * 0.52]], shade(col, 0.7));
  poly(img, [[cx + s * 0.05, cy - s * 0.5], [cx - s * 0.2, cy - s * 0.92], [cx + s * 0.25, cy - s * 0.45]], shade(col, 0.7));
  ellipse(img, cx + s * 0.18, cy - s * 0.2, s * 0.13, s * 0.08, hex(0xffd040), -0.3);
  for (let i = 0; i < 3; i++) poly(img, [[cx + s * (0.4 + i * 0.15), cy + s * 0.11], [cx + s * (0.47 + i * 0.15), cy + s * 0.11], [cx + s * (0.44 + i * 0.15), cy + s * 0.24]], PALE);
}
function burglar(img, cx, cy, s, col) { // a hooded burglar
  poly(img, [[cx - s * 0.62, cy + s * 0.9], [cx - s * 0.5, cy - s * 0.1], [cx, cy - s * 0.88], [cx + s * 0.5, cy - s * 0.1], [cx + s * 0.62, cy + s * 0.9]], col);
  ellipse(img, cx, cy - s * 0.2, s * 0.26, s * 0.3, shade(col, 0.35));
  rbox(img, cx, cy - s * 0.26, s * 0.24, s * 0.07, s * 0.03, INK);
  circle(img, cx - s * 0.1, cy - s * 0.26, s * 0.04, PALE);
  circle(img, cx + s * 0.1, cy - s * 0.26, s * 0.04, PALE);
}
function cube(img, cx, cy, s, col) { // a noise cube
  poly(img, [[cx, cy - s * 0.75], [cx + s * 0.7, cy - s * 0.38], [cx, cy], [cx - s * 0.7, cy - s * 0.38]], mix(col, PALE, 0.3));
  poly(img, [[cx - s * 0.7, cy - s * 0.38], [cx, cy], [cx, cy + s * 0.8], [cx - s * 0.7, cy + s * 0.42]], col);
  poly(img, [[cx + s * 0.7, cy - s * 0.38], [cx, cy], [cx, cy + s * 0.8], [cx + s * 0.7, cy + s * 0.42]], shade(col, 0.7));
}
function footprint(img, cx, cy, s, col) { // one boot of a tunnel
  ellipse(img, cx, cy + s * 0.2, s * 0.32, s * 0.55, col);
  ellipse(img, cx + s * 0.05, cy - s * 0.62, s * 0.26, s * 0.22, col);
}
function wound(img, cx, cy, s, col) { // a wound: a drop
  poly(img, [[cx, cy - s * 0.9], [cx + s * 0.5, cy + s * 0.05], [cx - s * 0.5, cy + s * 0.05]], col);
  circle(img, cx, cy + s * 0.25, s * 0.52, col);
  circle(img, cx - s * 0.18, cy + s * 0.15, s * 0.12, mix(col, PALE, 0.5));
}
function arch(img, cx, cy, s, col) { // the gate
  rbox(img, cx - s * 0.62, cy + s * 0.15, s * 0.18, s * 0.72, s * 0.04, col);
  rbox(img, cx + s * 0.62, cy + s * 0.15, s * 0.18, s * 0.72, s * 0.04, col);
  ring(img, cx, cy - s * 0.42, s * 0.62, s * 0.36, col);
  rbox(img, cx, cy + s * 0.25, s * 0.42, s * 0.62, s * 0.03, INK);
  circle(img, cx, cy - s * 0.32, s * 0.42, INK);
}
function skull(img, cx, cy, s, col) { // a monster card: a horned skull
  poly(img, [[cx - s * 0.45, cy - s * 0.4], [cx - s * 0.95, cy - s * 0.95], [cx - s * 0.55, cy - s * 0.2]], shade(col, 0.8));
  poly(img, [[cx + s * 0.45, cy - s * 0.4], [cx + s * 0.95, cy - s * 0.95], [cx + s * 0.55, cy - s * 0.2]], shade(col, 0.8));
  circle(img, cx, cy - s * 0.1, s * 0.6, col);
  rbox(img, cx, cy + s * 0.5, s * 0.36, s * 0.26, s * 0.08, col);
  circle(img, cx - s * 0.24, cy - s * 0.08, s * 0.17, INK);
  circle(img, cx + s * 0.24, cy - s * 0.08, s * 0.17, INK);
  for (const x of [-0.18, 0, 0.18]) line(img, cx + x * s, cy + s * 0.42, cx + x * s, cy + s * 0.7, s * 0.05, INK);
}
function gear(img, cx, cy, s, col) { // a device
  const pts = [];
  for (let i = 0; i < 32; i++) { const a = (i / 32) * Math.PI * 2, r = (i % 4 < 2 ? 0.88 : 0.66) * s; pts.push([cx + Math.cos(a) * r, cy + Math.sin(a) * r]); }
  poly(img, pts, col);
  circle(img, cx, cy, s * 0.3, INK);
  circle(img, cx, cy, s * 0.16, hex(0x7ae8ff));
}

// cell order: src/view.c names them (ART_*)
const ICONS = [
  [diamond, 0x3a8ae8], [sword, 0xd8dce4], [boot, 0x9a6a3a], [noise, 0xf08a30], [hush, 0x6a7ab8], [coin, 0xf0c040], [cards, 0x3ab890], [heart, 0xe04858],
  [rune, 0xb070f0], [removeCard, 0xff7a3a], [star, 0xf6d060], [claws, 0xe03a2a], [eye, 0xb02a1a], [gem, 0x5ae0c0], [key, 0xe8c050], [satchel, 0xa8703a],
  [crown, 0xf0c848], [chest, 0x8a5a30], [crystal, 0x7ae8ff], [lantern, 0xffd060], [fang, 0xf4f0e0], [lock, 0xe0b040], [dragon, 0xb83a24], [burglar, 0xf4ecd8],
  [cube, 0xe8e4dc], [footprint, 0xe8dcc0], [wound, 0xd02a3a], [arch, 0x9a948a], [skull, 0xe8e0cc], [gear, 0x9a9488],
];
function atlas() {
  const C = 256, cols = 8, rows = Math.ceil(ICONS.length / cols), img = image(C * cols, C * rows);
  ICONS.forEach(([fn, col], i) => fn(img, (i % cols) * C + C / 2, Math.floor(i / cols) * C + C / 2, C * 0.4, hex(col)));
  writePng('art.png', img, false);
}

// ── the table ──────────────────────────────────────────────────────
function table() {
  const S = 512, img = image(S, S, [0, 0, 0, 1]);
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) {
      const plank = Math.floor(y / 128), u = x / S, v = y / S;
      const g = fbm(u * 40 + plank * 5.3, v * 3, 23, 5), grain = Math.sin((u * 64 + g * 8 + plank * 2) * 1.0) * 0.5 + 0.5;
      // a calm grain: a busy one is all weak edges round the board and its pieces
      let c = mix(hex(0x1e140e), hex(0x4a3020), 0.42 + grain * 0.14 + (g - 0.5) * 0.32);
      if (y % 128 < 2 || y % 128 > 125) c = shade(c, 0.78);
      img.px.set(c.slice(0, 3), (y * S + x) * 4);
      img.px[(y * S + x) * 4 + 3] = 1;
    }
  writePng('table.png', img);
}

// ── the board ──────────────────────────────────────────────────────
function board() {
  const img = image(BW, BH, [0, 0, 0, 1]);
  const deepY = PY(DEEP);
  // stone: warm earth above the deep line, dark basalt with a red undertone below it
  for (let y = 0; y < BH; y++)
    for (let x = 0; x < BW; x++) {
      const u = x / BW, v = y / BH;
      const n = fbm(u * 9, v * 7, 5, 5), m = fbm(u * 40, v * 30, 9, 3), cr = Math.abs(fbm(u * 6, v * 5, 13, 4) - 0.5);
      const deep = Math.max(0, Math.min(1, (y - deepY) / 80 + 0.5));
      const upper = mix(hex(0x5a4a38), hex(0x7a6650), n), lower = mix(hex(0x2e2224), hex(0x4a3030), n);
      let c = mix(upper, lower, deep);
      c = shade(c, 0.85 + 0.3 * m);
      if (cr < 0.012) c = shade(c, 0.6); // cracks
      img.px.set(c.slice(0, 3), (y * BW + x) * 4);
    }
  // the deep line: a band of embers across the board
  for (let x = 0; x < BW; x += 2) {
    const w = 0.5 + 0.5 * Math.sin(x * 0.02) * fbm(x * 0.01, 1, 3, 2);
    paint(img, [x - 2, deepY - 12, x + 4, deepY + 12], (px, py) => Math.abs(py - deepY - Math.sin(px * 0.013) * 5) - 3.5 - w, hex(0xe0602a, 0.85), 2);
  }
  // tunnels: carved channels, then their marks
  for (const e of EDGES) {
    const A = roomAt(e.a), B = roomAt(e.b);
    const ax = PX(A.gx), ay = PY(A.gz), bx = PX(B.gx), by = PY(B.gz);
    line(img, ax, ay, bx, by, U * 0.5, hex(0x1a1310, 0.9));
    line(img, ax, ay, bx, by, U * 0.36, e.locked ? hex(0x3a3018) : hex(0x2a201a));
  }
  for (const e of EDGES) {
    const A = roomAt(e.a), B = roomAt(e.b);
    const ax = PX(A.gx), ay = PY(A.gz), bx = PX(B.gx), by = PY(B.gz);
    const len = Math.hypot(bx - ax, by - ay), dx = (bx - ax) / len, dy = (by - ay) / len, nx = -dy, ny = dx;
    const mx = (ax + bx) / 2, my = (ay + by) / 2;
    // marks along the middle: footprints, fangs, a lock; arrows for one way
    const marks = [];
    for (let i = 0; i < e.boots; i++) marks.push('boot');
    for (let i = 0; i < e.fangs; i++) marks.push('fang');
    if (e.locked) marks.push('lock');
    const step = U * 0.36, s0 = -((marks.length - 1) * step) / 2;
    marks.forEach((m, i) => {
      const t = s0 + i * step, x = mx + dx * t, y = my + dy * t;
      if (m === 'boot') { circle(img, x, y, U * 0.15, hex(0x2a1a10)); circle(img, x, y, U * 0.12, hex(0xf0e4c8)); }
      if (m === 'fang') { circle(img, x, y, U * 0.16, hex(0x8a1a1a)); fang(img, x, y + U * 0.01, U * 0.11, hex(0xf8f0e0)); }
      if (m === 'lock') { circle(img, x, y, U * 0.16, hex(0x2a2010)); lock(img, x, y, U * 0.12, hex(0xf0c040)); }
    });
    if (e.oneway)
      for (const t of [-0.32, 0.32]) {
        const x = mx + dx * t * len, y = my + dy * t * len, s = U * 0.2;
        poly(img, [[x + dx * s * 1.5, y + dy * s * 1.5], [x - dx * s * 1.2 + nx * s * 1.25, y - dy * s * 1.2 + ny * s * 1.25], [x - dx * s * 1.2 - nx * s * 1.25, y - dy * s * 1.2 - ny * s * 1.25]], hex(0x1a1008));
        poly(img, [[x + dx * s * 1.2, y + dy * s * 1.2], [x - dx * s + nx * s, y - dy * s + ny * s], [x - dx * s - nx * s, y - dy * s - ny * s]], hex(0xf0e0b0));
      }
  }
  // rooms: round flagstone plazas, a kind colour on the rim
  const RIM = { RM_PLAIN: 0x8a7a66, RM_CRYSTAL: 0x5ac8e8, RM_SHOP: 0xf0b040, RM_TREASURE: 0xe8d070, RM_MINOR: 0xb08a58, RM_MAJOR: 0xd07a40 };
  for (const r of ROOMS) {
    const x = PX(r.gx), y = PY(r.gz), R = U * 0.56;
    circle(img, x + 4, y + 6, R + 6, hex(0x0a0806, 0.6), 6);
    circle(img, x, y, R + 4, hex(RIM[r.kind]));
    circle(img, x, y, R - 2, (px, py) => {
      const n = fbm(px * 0.03, py * 0.03, 31, 3);
      return mix(r.deep ? hex(0x64524c) : hex(0xa89880), r.deep ? hex(0x7a6458) : hex(0xc8b494), n); // pale floors: the rooms stand off the rock
    });
    ring(img, x, y, R * 0.7, 2, hex(0x000000, 0.25));
  }
  // the gate: an arch on the way out
  const G = OUTSIDE, gx = PX(G.gx), gy = PY(G.gz);
  circle(img, gx, gy, U * 0.62, hex(0x6a8a4a));
  // a carved frame
  for (let t = 0; t < 26; t++) {
    const c = shade(hex(0x3a3028), 0.6 + 0.4 * (t / 26));
    paint(img, [0, 0, BW, BH], (px, py) => { const d = Math.min(px, py, BW - px, BH - py); return Math.abs(d - t) - 0.6; }, c, 1);
  }
  writePng('board.png', img);
}

table();
atlas();
board();
