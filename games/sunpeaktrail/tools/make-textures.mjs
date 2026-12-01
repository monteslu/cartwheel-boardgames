#!/usr/bin/env node
// Sunpeak Trail art: the textures the game loads, drawn here from shapes and noise (no other inputs, Node only).
//
//   node games/sunpeaktrail/tools/make-textures.mjs      writes games/sunpeaktrail/assets/textures/*.png
//
// table.png   the teak table the map lies on
// art.png     2D icons the cards and the HUD draw (256 px cells, 8 to a row; src/view.c names the cells): jungle,
//             water, coins, any terrain, the five actions, a cave find, rubble, a camp, the goal sun, a cave, a
//             barrier, the explorer, removing a card, drawing a card. Loaded as a 2D picture, so no .cwimport.
import { deflateSync } from 'node:zlib';
import { mkdirSync, writeFileSync, rmSync } from 'node:fs';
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

// ── the table ──────────────────────────────────────────────────────
function table() {
  const S = 512, img = image(S, S, [0, 0, 0, 1]);
  for (let y = 0; y < S; y++)
    for (let x = 0; x < S; x++) {
      const plank = Math.floor(y / 128), u = x / S, v = y / S;
      const g = fbm(u * 40 + plank * 5.3, v * 3, 11, 5), grainLine = Math.sin((u * 70 + g * 8 + plank * 2) * 1.0) * 0.5 + 0.5;
      // a calm grain: a busy one is all weak edges round the map and its pieces
      let c = mix(hex(0x160d07), hex(0x452a18), 0.4 + grainLine * 0.14 + (g - 0.5) * 0.32);
      if (y % 128 < 2 || y % 128 > 125) c = shade(c, 0.78);
      img.px.set(c.slice(0, 3), (y * S + x) * 4);
      img.px[(y * S + x) * 4 + 3] = 1;
    }
  writePng('table.png', img);
}

// ── icons ──────────────────────────────────────────────────────────
const INK = hex(0x1c1610), PALE = hex(0xfdf6e6);
function leaf(img, cx, cy, s, col) { // jungle: a broad leaf over a blade
  line(img, cx - s * 0.75, cy + s * 0.75, cx + s * 0.55, cy - s * 0.55, s * 0.16, hex(0xd8d4cc));
  line(img, cx - s * 0.8, cy + s * 0.8, cx - s * 0.45, cy + s * 0.45, s * 0.24, hex(0x6a4428));
  ellipse(img, cx + s * 0.05, cy - s * 0.05, s * 0.7, s * 0.34, col, -0.8);
  line(img, cx - s * 0.45, cy + s * 0.42, cx + s * 0.5, cy - s * 0.5, s * 0.06, shade(col, 0.55));
  for (let k = -2; k <= 2; k++) {
    const t = k * 0.18;
    line(img, cx + t * s, cy - t * s, cx + t * s + s * 0.22, cy - t * s + s * 0.12, s * 0.035, shade(col, 0.6));
    line(img, cx + t * s, cy - t * s, cx + t * s - s * 0.12, cy - t * s - s * 0.22, s * 0.035, shade(col, 0.6));
  }
}
function paddle(img, cx, cy, s, col) { // water: a paddle over two swells
  line(img, cx - s * 0.6, cy - s * 0.7, cx + s * 0.25, cy + s * 0.2, s * 0.12, hex(0x8a5a32));
  ellipse(img, cx + s * 0.38, cy + s * 0.34, s * 0.3, s * 0.15, hex(0xc08a52), 0.79);
  for (const dy of [0.45, 0.72]) {
    const pts = [];
    for (let i = 0; i <= 24; i++) { const x = cx - s * 0.9 + (i / 24) * s * 1.8; pts.push([x, cy + dy * s + Math.sin(i / 24 * Math.PI * 4) * s * 0.07]); }
    stroke(img, pts, s * 0.1, col);
  }
}
function coin(img, cx, cy, s, col) { // coins: a stacked pair
  circle(img, cx + s * 0.25, cy - s * 0.18, s * 0.55, shade(col, 0.7));
  circle(img, cx - s * 0.1, cy + s * 0.1, s * 0.62, shade(col, 0.75));
  circle(img, cx - s * 0.1, cy + s * 0.1, s * 0.54, col);
  ring(img, cx - s * 0.1, cy + s * 0.1, s * 0.4, s * 0.06, shade(col, 0.7));
  poly(img, [[cx - s * 0.1, cy - s * 0.2], [cx + s * 0.12, cy + s * 0.1], [cx - s * 0.1, cy + s * 0.4], [cx - s * 0.32, cy + s * 0.1]], shade(col, 0.65));
}
function compass(img, cx, cy, s, col) { // any terrain: a compass star
  const pts = [];
  for (let i = 0; i < 16; i++) { const a = (i / 16) * Math.PI * 2 - Math.PI / 2, r = i % 4 === 0 ? s : i % 2 === 0 ? s * 0.5 : s * 0.22; pts.push([cx + Math.cos(a) * r, cy + Math.sin(a) * r]); }
  poly(img, pts, col);
  ring(img, cx, cy, s * 0.62, s * 0.06, shade(col, 0.7));
  circle(img, cx, cy, s * 0.14, PALE);
}
function spyglass(img, cx, cy, s, col) { // lookout
  line(img, cx - s * 0.75, cy + s * 0.45, cx + s * 0.6, cy - s * 0.35, s * 0.36, col);
  line(img, cx - s * 0.2, cy + s * 0.13, cx + s * 0.6, cy - s * 0.35, s * 0.46, shade(col, 0.8));
  ring(img, cx + s * 0.62, cy - s * 0.36, s * 0.22, s * 0.08, hex(0xf0c850));
  line(img, cx - s * 0.1, cy + s * 0.3, cx - s * 0.35, cy + s * 0.85, s * 0.08, INK);
  line(img, cx - s * 0.1, cy + s * 0.3, cx + s * 0.2, cy + s * 0.85, s * 0.08, INK);
}
function book(img, cx, cy, s, col) { // almanac
  rbox(img, cx, cy, s * 0.7, s * 0.8, s * 0.08, shade(col, 0.7));
  rbox(img, cx + s * 0.05, cy - s * 0.03, s * 0.6, s * 0.72, s * 0.06, PALE);
  rbox(img, cx - s * 0.05, cy, s * 0.6, s * 0.75, s * 0.06, col);
  circle(img, cx - s * 0.05, cy - s * 0.15, s * 0.22, hex(0xf0c850));
  for (let i = 0; i < 8; i++) { const a = (i / 8) * Math.PI * 2; line(img, cx - s * 0.05 + Math.cos(a) * s * 0.28, cy - s * 0.15 + Math.sin(a) * s * 0.28, cx - s * 0.05 + Math.cos(a) * s * 0.4, cy - s * 0.15 + Math.sin(a) * s * 0.4, s * 0.05, hex(0xf0c850)); }
  line(img, cx - s * 0.4, cy + s * 0.4, cx + s * 0.3, cy + s * 0.4, s * 0.06, PALE);
}
function flower(img, cx, cy, s, col) { // botanist
  line(img, cx, cy + s * 0.9, cx, cy - s * 0.1, s * 0.08, hex(0x3a7a2a));
  ellipse(img, cx + s * 0.22, cy + s * 0.45, s * 0.25, s * 0.1, hex(0x4a9a36), -0.6);
  for (let i = 0; i < 6; i++) { const a = (i / 6) * Math.PI * 2; ellipse(img, cx + Math.cos(a) * s * 0.3, cy - s * 0.25 + Math.sin(a) * s * 0.3, s * 0.24, s * 0.13, col, a); }
  circle(img, cx, cy - s * 0.25, s * 0.16, hex(0xf0c850));
}
function journal(img, cx, cy, s, col) { // field diary
  rbox(img, cx - s * 0.1, cy + s * 0.05, s * 0.58, s * 0.75, s * 0.06, col, -0.12);
  rbox(img, cx - s * 0.05, cy + s * 0.02, s * 0.46, s * 0.62, s * 0.05, PALE, -0.12);
  for (let i = 0; i < 4; i++) line(img, cx - s * 0.4, cy - s * 0.3 + i * s * 0.2, cx + s * 0.2, cy - s * 0.37 + i * s * 0.2, s * 0.04, shade(INK, 2));
  line(img, cx + s * 0.75, cy - s * 0.85, cx + s * 0.15, cy + s * 0.45, s * 0.1, hex(0xe8e0d0));
  ellipse(img, cx + s * 0.6, cy - s * 0.55, s * 0.32, s * 0.1, hex(0xd8d0c0), -1.15);
}
function footprints(img, cx, cy, s, col) { // the guide
  for (let i = 0; i < 3; i++) {
    const x = cx + (i % 2 ? s * 0.25 : -s * 0.25), y = cy + s * 0.6 - i * s * 0.6;
    ellipse(img, x, y, s * 0.17, s * 0.28, col);
    for (let k = 0; k < 4; k++) circle(img, x - s * 0.13 + k * s * 0.09, y - s * 0.36, s * 0.05, col);
  }
}
function gem(img, cx, cy, s, col) { // a cave find
  poly(img, [[cx - s * 0.6, cy - s * 0.2], [cx - s * 0.3, cy - s * 0.6], [cx + s * 0.3, cy - s * 0.6], [cx + s * 0.6, cy - s * 0.2], [cx, cy + s * 0.75]], col);
  poly(img, [[cx - s * 0.6, cy - s * 0.2], [cx + s * 0.6, cy - s * 0.2], [cx, cy + s * 0.75]], shade(col, 0.78));
  poly(img, [[cx - s * 0.3, cy - s * 0.6], [cx + s * 0.3, cy - s * 0.6], [cx + s * 0.15, cy - s * 0.2], [cx - s * 0.15, cy - s * 0.2]], mix(col, PALE, 0.5));
}
function rocks(img, cx, cy, s, col) { // rubble
  for (const [dx, dy, r] of [[-0.35, 0.3, 0.38], [0.35, 0.32, 0.34], [0, -0.15, 0.4]]) {
    poly(img, Array.from({ length: 7 }, (_, i) => { const a = (i / 7) * Math.PI * 2 + dx, rr = r * s * (0.85 + 0.25 * Math.sin(i * 2.3 + dy * 9)); return [cx + dx * s + Math.cos(a) * rr, cy + dy * s + Math.sin(a) * rr]; }), shade(col, 0.85 + dx * 0.3));
  }
}
function tent(img, cx, cy, s, col) { // a camp
  poly(img, [[cx - s * 0.85, cy + s * 0.65], [cx, cy - s * 0.75], [cx + s * 0.85, cy + s * 0.65]], col);
  poly(img, [[cx - s * 0.25, cy + s * 0.65], [cx, cy - s * 0.05], [cx + s * 0.25, cy + s * 0.65]], INK);
  line(img, cx, cy - s * 0.75, cx, cy - s * 0.95, s * 0.06, INK);
}
function sun(img, cx, cy, s, col) { // the goal
  for (let i = 0; i < 12; i++) { const a = (i / 12) * Math.PI * 2; poly(img, [[cx + Math.cos(a - 0.12) * s * 0.55, cy + Math.sin(a - 0.12) * s * 0.55], [cx + Math.cos(a) * s * 0.95, cy + Math.sin(a) * s * 0.95], [cx + Math.cos(a + 0.12) * s * 0.55, cy + Math.sin(a + 0.12) * s * 0.55]], col); }
  circle(img, cx, cy, s * 0.5, col);
  circle(img, cx, cy, s * 0.38, mix(col, PALE, 0.45));
}
function cave(img, cx, cy, s, col) {
  poly(img, [[cx - s * 0.9, cy + s * 0.7], [cx - s * 0.6, cy - s * 0.3], [cx - s * 0.1, cy - s * 0.7], [cx + s * 0.5, cy - s * 0.45], [cx + s * 0.9, cy + s * 0.7]], col);
  ellipse(img, cx, cy + s * 0.45, s * 0.36, s * 0.42, INK);
  gem(img, cx + s * 0.05, cy + s * 0.45, s * 0.2, hex(0x7ae8ff));
}
function gate(img, cx, cy, s, col) { // a barrier
  rbox(img, cx - s * 0.65, cy + s * 0.1, s * 0.1, s * 0.75, s * 0.03, col);
  rbox(img, cx + s * 0.65, cy + s * 0.1, s * 0.1, s * 0.75, s * 0.03, col);
  rbox(img, cx, cy - s * 0.15, s * 0.8, s * 0.11, s * 0.03, shade(col, 1.15), -0.12);
  rbox(img, cx, cy + s * 0.25, s * 0.8, s * 0.11, s * 0.03, shade(col, 1.15), 0.12);
}
function explorer(img, cx, cy, s, col) {
  ellipse(img, cx, cy + s * 0.35, s * 0.42, s * 0.55, col);
  circle(img, cx, cy - s * 0.35, s * 0.26, col);
  ellipse(img, cx, cy - s * 0.52, s * 0.5, s * 0.1, shade(col, 0.7));
  rbox(img, cx, cy - s * 0.65, s * 0.22, s * 0.14, s * 0.06, shade(col, 0.7));
}
function remove(img, cx, cy, s, col) { // removing a card: a card in a flame
  rbox(img, cx, cy + s * 0.1, s * 0.42, s * 0.6, s * 0.08, PALE, 0.2);
  poly(img, [[cx - s * 0.6, cy + s * 0.8], [cx - s * 0.5, cy + s * 0.1], [cx - s * 0.2, cy + s * 0.4], [cx, cy - s * 0.2], [cx + s * 0.25, cy + s * 0.35], [cx + s * 0.5, cy], [cx + s * 0.6, cy + s * 0.8]], col);
  poly(img, [[cx - s * 0.3, cy + s * 0.8], [cx - s * 0.15, cy + s * 0.45], [cx, cy + s * 0.6], [cx + s * 0.15, cy + s * 0.35], [cx + s * 0.3, cy + s * 0.8]], hex(0xffe070));
}
function draw(img, cx, cy, s, col) { // drawing a card: a card and a plus
  rbox(img, cx - s * 0.12, cy + s * 0.05, s * 0.45, s * 0.65, s * 0.08, shade(col, 0.6), -0.15);
  rbox(img, cx + s * 0.05, cy, s * 0.45, s * 0.65, s * 0.08, PALE);
  line(img, cx + s * 0.05, cy - s * 0.3, cx + s * 0.05, cy + s * 0.3, s * 0.14, col);
  line(img, cx - s * 0.25, cy, cx + s * 0.35, cy, s * 0.14, col);
}

const ICONS = [
  [leaf, 0x5aa83a], [paddle, 0x3aa0e0], [coin, 0xf0c040], [compass, 0xc070f0], [spyglass, 0x5a8aa0], [book, 0xb05a3a],
  [flower, 0xf07aa0], [journal, 0x7a5a3a], [footprints, 0x8a6440], [gem, 0x7ae8ff], [rocks, 0x9a8e82], [tent, 0xe0d0a8],
  [sun, 0xffc840], [cave, 0x7a726a], [gate, 0xa07a4a], [explorer, 0xf4ecd8], [remove, 0xff7a3a], [draw, 0x4ab8a0],
];
function atlas() {
  const C = 256, cols = 8, rows = Math.ceil(ICONS.length / cols), img = image(C * cols, C * rows);
  ICONS.forEach(([fn, col], i) => fn(img, (i % cols) * C + C / 2, Math.floor(i / cols) * C + C / 2, C * 0.4, hex(col)));
  writePng('art.png', img, false);
}

table();
atlas();
