// Period-map painting shared by the games whose boards are real maps (Saltmark, Worsted): relief shading from a
// height grid, words set in a font (ImageMagick rasterises the glyphs), a compass rose, a cartouche, a graduated
// border and the small engraved marks (trees, marsh tufts, waves). Node only. Images are { w, h, px } with px a
// Float32Array of linear RGBA (the games' make-textures.mjs use the same layout).
import { execFileSync } from 'node:child_process';

export const srgb2lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
export const lin2srgb = (c) => { c = Math.max(0, Math.min(1, c)); return c <= 0.0031308 ? c * 12.92 : 1.055 * c ** (1 / 2.4) - 0.055; };
export const hex = (h, a = 1) => [srgb2lin(((h >> 16) & 255) / 255), srgb2lin(((h >> 8) & 255) / 255), srgb2lin((h & 255) / 255), a];
export const mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);
export const shade = (c, k) => [c[0] * k, c[1] * k, c[2] * k, c[3]];
/* WCAG relative luminance of a linear colour, and the contrast ratio of two */
export const lum = (c) => 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
export const contrast = (a, b) => { const x = lum(a), y = lum(b); return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05); };

// ── noise ───────────────────────────────────────────────────────────
export function hash2(x, y, seed) {
  let h = Math.imul(x | 0, 374761393) + Math.imul(y | 0, 668265263) + Math.imul(seed, 2147483647);
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}
export function vnoise(x, y, seed) {
  const xi = Math.floor(x), yi = Math.floor(y), xf = x - xi, yf = y - yi;
  const s = (t) => t * t * (3 - 2 * t);
  const a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed), c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
  return a + (b - a) * s(xf) + (c - a) * s(yf) + (a - b - c + d) * s(xf) * s(yf);
}
export function fbm(x, y, seed, oct = 5) {
  let v = 0, amp = 0.5, f = 1;
  for (let o = 0; o < oct; o++) { v += amp * vnoise(x * f, y * f, seed + o * 17); f *= 2; amp *= 0.5; }
  return v;
}

// ── drawing, antialiased by distance ────────────────────────────────
export function blend(img, x, y, c, a) {
  if (a <= 0 || x < 0 || y < 0 || x >= img.w || y >= img.h) return;
  const i = (y * img.w + x) * 4, p = img.px;
  const sa = c[3] * Math.min(1, a), da = p[i + 3], oa = sa + da * (1 - sa);
  for (let k = 0; k < 3; k++) p[i + k] = oa > 0 ? (c[k] * sa + p[i + k] * da * (1 - sa)) / oa : 0;
  p[i + 3] = oa;
}
export function paint(img, bbox, sdf, col, soft = 1) {
  const [x0, y0, x1, y1] = bbox.map(Math.round);
  for (let y = Math.max(0, y0 - 2); y < Math.min(img.h, y1 + 2); y++)
    for (let x = Math.max(0, x0 - 2); x < Math.min(img.w, x1 + 2); x++) {
      const d = sdf(x + 0.5, y + 0.5);
      const a = Math.max(0, Math.min(1, 0.5 - d / soft));
      if (a > 0) blend(img, x, y, typeof col === 'function' ? col(x + 0.5, y + 0.5) : col, a);
    }
}
export const circle = (img, cx, cy, r, col, soft) => paint(img, [cx - r, cy - r, cx + r, cy + r], (x, y) => Math.hypot(x - cx, y - cy) - r, col, soft);
export const ring = (img, cx, cy, r, t, col) => paint(img, [cx - r - t, cy - r - t, cx + r + t, cy + r + t], (x, y) => Math.abs(Math.hypot(x - cx, y - cy) - r) - t / 2, col);
export function rbox(img, cx, cy, hw, hh, r, col, soft = 1) {
  paint(img, [cx - hw, cy - hh, cx + hw, cy + hh], (x, y) => {
    const u = Math.abs(x - cx) - hw + r, v = Math.abs(y - cy) - hh + r;
    return Math.hypot(Math.max(u, 0), Math.max(v, 0)) + Math.min(Math.max(u, v), 0) - r;
  }, col, soft);
}
export function segDist(x, y, ax, ay, bx, by) {
  const px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay;
  const t = Math.max(0, Math.min(1, (px * dx + py * dy) / (dx * dx + dy * dy || 1)));
  return Math.hypot(px - dx * t, py - dy * t);
}
export const line = (img, ax, ay, bx, by, t, col) => paint(img, [Math.min(ax, bx) - t, Math.min(ay, by) - t, Math.max(ax, bx) + t, Math.max(ay, by) + t],
  (x, y) => segDist(x, y, ax, ay, bx, by) - t / 2, col);
export function poly(img, pts, col, soft) {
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
export const stroke = (img, pts, t, col) => { for (let i = 1; i < pts.length; i++) line(img, pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], t, col); };
/* a smooth path through points (Catmull-Rom), as a denser polyline */
export function smooth(pts, per = 8) {
  if (pts.length < 3) return pts;
  const out = [];
  for (let i = 0; i < pts.length - 1; i++) {
    const p0 = pts[Math.max(0, i - 1)], p1 = pts[i], p2 = pts[i + 1], p3 = pts[Math.min(pts.length - 1, i + 2)];
    for (let k = 0; k < per; k++) {
      const t = k / per, t2 = t * t, t3 = t2 * t;
      out.push([0, 1].map((j) => 0.5 * (2 * p1[j] + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3)));
    }
  }
  out.push(pts[pts.length - 1]);
  return out;
}

// ── relief ──────────────────────────────────────────────────────────
/* light on a height grid (metres, W x H, `mx`/`my` metres per pixel, a number or a function of the row): 1 on flat
 * ground, more on slopes facing the light (from the north-west, the mapmakers' convention), less on those turned away */
export function hillshade(W, H, z, mx, my, exag = 1) {
  const out = new Float32Array(W * H);
  const L = [-0.5, -0.5, 0.7071], ln = Math.hypot(...L);
  for (let y = 0; y < H; y++) {
    const ex = typeof mx === 'function' ? mx(y) : mx, ey = typeof my === 'function' ? my(y) : my;
    for (let x = 0; x < W; x++) {
      const i = y * W + x;
      const dzx = (z[y * W + Math.min(W - 1, x + 1)] - z[y * W + Math.max(0, x - 1)]) / (2 * ex) * exag;
      const dzy = (z[Math.min(H - 1, y + 1) * W + x] - z[Math.max(0, y - 1) * W + x]) / (2 * ey) * exag;
      const n = [-dzx, -dzy, 1], nn = Math.hypot(...n);
      const d = (n[0] * L[0] + n[1] * L[1] + n[2] * L[2]) / (nn * ln);
      out[i] = d / (L[2] / ln); // 1 on flat ground
    }
  }
  return out;
}
/* a box blur of a grid, `passes` times (three passes is close to a gaussian) */
export function blurGrid(W, H, g, R, passes = 3) {
  let a = Float32Array.from(g);
  for (let p = 0; p < passes; p++) {
    const t = new Float32Array(W * H), o = new Float32Array(W * H);
    for (let y = 0; y < H; y++) { let acc = 0, n = 0; for (let x = -R; x < W + R; x++) { if (x + R < W) acc += a[y * W + x + R], n++; if (x - R - 1 >= 0) acc -= a[y * W + x - R - 1], n--; if (x >= 0 && x < W) t[y * W + x] = acc / n; } }
    for (let x = 0; x < W; x++) { let acc = 0, n = 0; for (let y = -R; y < H + R; y++) { if (y + R < H) acc += t[(y + R) * W + x], n++; if (y - R - 1 >= 0) acc -= t[(y - R - 1) * W + x], n--; if (y >= 0 && y < H) o[y * W + x] = acc / n; } }
    a = o;
  }
  return a;
}

// ── words ───────────────────────────────────────────────────────────
/* a word's coverage (0..1, w x h) set in a TrueType font at a pixel size; `kerning` adds pixels between letters */
export function textMask(text, font, px, kerning = 0) {
  const pgm = execFileSync('magick', ['-background', 'black', '-fill', 'white', '-font', font, '-pointsize', String(px), '-kerning', String(kerning),
    `label:${text}`, '-colorspace', 'gray', '-depth', '8', 'pgm:-'], { maxBuffer: 1 << 26 });
  let pos = 0;
  const tok = () => { while (/\s/.test(String.fromCharCode(pgm[pos]))) pos++; let s = ''; while (!/\s/.test(String.fromCharCode(pgm[pos]))) s += String.fromCharCode(pgm[pos++]); return s; };
  if (tok() !== 'P5') throw new Error(`textMask ${text}: not a PGM`);
  const w = +tok(), h = +tok(), max = +tok();
  pos++;
  const a = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) a[i] = pgm[pos + i] / max;
  return { w, h, a };
}
/* a word centred at (cx, cy), with an optional halo (a soft pale ground `halo` pixels wide) for legibility */
export function drawText(img, text, font, px, cx, cy, col, { kerning = 0, halo = 0, haloCol = null } = {}) {
  const m = textMask(text, font, px, kerning), x0 = Math.round(cx - m.w / 2), y0 = Math.round(cy - m.h / 2);
  if (halo > 0 && haloCol) {
    const grown = blurGrid(m.w, m.h, m.a, Math.max(1, Math.round(halo / 2)), 2);
    for (let y = 0; y < m.h; y++) for (let x = 0; x < m.w; x++) blend(img, x0 + x, y0 + y, haloCol, Math.min(1, grown[y * m.w + x] * 3));
  }
  for (let y = 0; y < m.h; y++) for (let x = 0; x < m.w; x++) blend(img, x0 + x, y0 + y, col, m.a[y * m.w + x]);
  return { x0, y0, w: m.w, h: m.h };
}

// ── period ornaments ────────────────────────────────────────────────
/* a compass rose: 32 rhumb ticks, eight long points (north in red with a fleur), half lit and half shaded */
export function compassRose(img, cx, cy, R, ink, paper, red) {
  circle(img, cx, cy, R * 1.04, [...paper.slice(0, 3), 0.55], 3);
  ring(img, cx, cy, R, R * 0.035, ink);
  ring(img, cx, cy, R * 0.86, R * 0.02, ink);
  for (let k = 0; k < 32; k++) {
    const a = (k * Math.PI) / 16, c = Math.cos(a), s = Math.sin(a), L = k % 4 === 0 ? 0.74 : 0.8;
    line(img, cx + c * R * L, cy + s * R * L, cx + c * R * 0.86, cy + s * R * 0.86, R * (k % 2 ? 0.012 : 0.022), ink);
  }
  const point = (a, L, w, colA, colB) => {
    const c = Math.cos(a), s = Math.sin(a), tip = [cx + c * L, cy + s * L], l = [cx - s * w, cy + c * w], r = [cx + s * w, cy - c * w];
    poly(img, [tip, l, [cx, cy]], colA);
    poly(img, [tip, r, [cx, cy]], colB);
  };
  for (let k = 0; k < 8; k++) if (k % 2) point((k * Math.PI) / 4 - Math.PI / 2, R * 0.6, R * 0.09, ink, paper);
  for (let k = 0; k < 8; k++) if (!(k % 2)) point((k * Math.PI) / 4 - Math.PI / 2, k === 0 ? R * 0.97 : R * 0.86, R * 0.13, k === 0 ? red : ink, k === 0 ? shade(red, 0.55) : paper);
  circle(img, cx, cy, R * 0.07, ink);
  circle(img, cx, cy, R * 0.035, paper);
  // the fleur over north
  const fy = cy - R * 1.12;
  poly(img, [[cx, fy - R * 0.2], [cx + R * 0.06, fy - R * 0.06], [cx, fy + R * 0.05], [cx - R * 0.06, fy - R * 0.06]], red);
  for (const sgn of [-1, 1]) poly(img, [[cx + sgn * R * 0.04, fy - R * 0.02], [cx + sgn * R * 0.17, fy - R * 0.12], [cx + sgn * R * 0.13, fy + R * 0.04], [cx + sgn * R * 0.03, fy + R * 0.05]], red);
  line(img, cx - R * 0.12, fy + R * 0.07, cx + R * 0.12, fy + R * 0.07, R * 0.03, red);
}
/* a cartouche: a pale panel with a ruled double border, scrolled ends and corner rosettes; returns its box */
export function cartouche(img, cx, cy, hw, hh, ink, paper, accent) {
  rbox(img, cx + 5, cy + 7, hw + 6, hh + 6, 14, [0, 0, 0, 0.22], 10);
  // the scrolls: a curl at each end
  for (const sgn of [-1, 1]) {
    const ex = cx + sgn * (hw + 4);
    circle(img, ex, cy - hh * 0.55, hh * 0.32, paper);
    ring(img, ex, cy - hh * 0.55, hh * 0.32, 2.4, ink);
    ring(img, ex, cy - hh * 0.55, hh * 0.15, 2, ink);
    circle(img, ex, cy + hh * 0.55, hh * 0.32, paper);
    ring(img, ex, cy + hh * 0.55, hh * 0.32, 2.4, ink);
    ring(img, ex, cy + hh * 0.55, hh * 0.15, 2, ink);
  }
  rbox(img, cx, cy, hw, hh, 12, paper);
  rbox(img, cx, cy, hw - 6, hh - 6, 9, [0, 0, 0, 0], 1);
  // the double rule
  const frame = (inset, t, col) => paint(img, [cx - hw, cy - hh, cx + hw, cy + hh], (x, y) => {
    const u = Math.abs(x - cx) - (hw - inset) + 10, v = Math.abs(y - cy) - (hh - inset) + 10;
    return Math.abs(Math.hypot(Math.max(u, 0), Math.max(v, 0)) + Math.min(Math.max(u, v), 0) - 10) - t / 2;
  }, col);
  frame(5, 3.2, ink);
  frame(11, 1.4, accent);
  for (const [sx, sy] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) {
    const x = cx + sx * (hw - 11), y = cy + sy * (hh - 11);
    circle(img, x, y, 8, paper);
    ring(img, x, y, 6.5, 2, ink);
    circle(img, x, y, 2.6, accent);
  }
  return [cx - hw, cy - hh, cx + hw, cy + hh];
}
/* a graduated border band between two rules (inset a to b from the image edge): alternate dark and light cells, one a
 * degree, along each side; `lonAt(x)` and `latAt(y)` give the degree under a pixel on the band */
export function graduatedBorder(img, a, b, lonAt, latAt, ink, paper, step = 1) {
  const W = img.w, H = img.h;
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const e = Math.min(x, y, W - 1 - x, H - 1 - y);
      if (e < a || e >= b) continue;
      const horiz = Math.min(y, H - 1 - y) === e;
      const v = horiz ? lonAt(x + 0.5) : latAt(y + 0.5);
      const cellv = Math.floor(v / step);
      const i = (y * W + x) * 4, c = (cellv & 1) ? ink : paper;
      img.px[i] = c[0], img.px[i + 1] = c[1], img.px[i + 2] = c[2], img.px[i + 3] = 1;
    }
}
/* a small tree as engravers drew woods: a round crown on a short trunk with a shaded side */
export function tree(img, x, y, r, ink, light) {
  line(img, x, y + r * 0.6, x, y + r * 1.5, r * 0.32, ink);
  circle(img, x, y, r, light);
  paint(img, [x - r, y - r, x + r, y + r], (px, py) => {
    const d = Math.hypot(px - x, py - y) - r;
    return Math.max(d, -(px - x + (py - y) * 0.3) );
  }, ink);
  ring(img, x, y, r, Math.max(0.8, r * 0.22), ink);
}
/* a marsh tuft: a short line of water with three blades of reed */
export function marsh(img, x, y, s, ink) {
  line(img, x - s, y, x + s, y, s * 0.18, ink);
  line(img, x - s * 0.55, y + s * 0.45, x + s * 0.55, y + s * 0.45, s * 0.14, ink);
  for (const [dx, h] of [[-0.35, 0.7], [0, 1], [0.35, 0.7]]) line(img, x + dx * s, y - 0.05 * s, x + dx * s * 1.4, y - h * s, s * 0.13, ink);
}
/* an engraved wave: two shallow arcs side by side */
export function wave(img, x, y, s, ink) {
  for (const dx of [-0.5, 0.5]) {
    const pts = [];
    for (let k = 0; k <= 8; k++) { const t = k / 8; pts.push([x + (dx - 0.5 + t) * s, y - Math.sin(t * Math.PI) * s * 0.28]); }
    stroke(img, pts, Math.max(1, s * 0.09), ink);
  }
}
