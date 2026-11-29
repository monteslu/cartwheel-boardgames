#!/usr/bin/env node
// Cinder Run's particle textures (Node only, deterministic): the puffs the dust, the smoke and the ash wall are made of,
// and the tongue of flame the fires and the blasts are made of. Each is a 4 x 4 flipbook of 64 px frames that a particle
// plays over its life (the puff billows out and thins; the flame flickers and shrinks), white so the particles' colour
// ramps tint them.
//
//   node games/cinderrun/tools/make-fx-textures.mjs     writes games/cinderrun/assets/fx/{puff,flame,scorch}.png
import { deflateSync } from 'node:zlib';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'fx');
mkdirSync(OUT, { recursive: true });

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
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
function writePng(name, w, h, px) { // px: Float32Array rgba 0..1 (stored as is: white puffs, the alpha is the shape)
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = 0; y < h; y++) {
    raw[y * (w * 4 + 1)] = 0;
    for (let i = 0; i < w * 4; i++) raw[y * (w * 4 + 1) + 1 + i] = Math.round(clamp(px[y * w * 4 + i], 0, 1) * 255);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0), ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8, ihdr[9] = 6;
  const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
  writeFileSync(join(OUT, name), png);
  console.log(`${name} ${w}x${h} ${png.length} bytes`);
}

// value noise (integer hash), tiling-free, deterministic
const hash = (x, y, s) => {
  let h = (Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(s, 2246822519)) >>> 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177) >>> 0;
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
};
const sm = (t) => t * t * (3 - 2 * t);
const vnoise = (x, y, s) => {
  const xi = Math.floor(x), yi = Math.floor(y), fx = sm(x - xi), fy = sm(y - yi);
  const a = hash(xi, yi, s), b = hash(xi + 1, yi, s), c = hash(xi, yi + 1, s), d = hash(xi + 1, yi + 1, s);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
};
const fbm = (x, y, s, o = 4) => { let v = 0, a = 0.5, f = 1; for (let i = 0; i < o; i++) v += vnoise(x * f, y * f, s + i * 17) * a, a *= 0.5, f *= 2.03; return v; };

const F = 64, N = 4; // frame size, frames a side
function sheet(name, frame) {
  const W = F * N, px = new Float32Array(W * W * 4);
  for (let k = 0; k < N * N; k++) {
    const t = k / (N * N - 1), ox = (k % N) * F, oy = Math.floor(k / N) * F;
    for (let j = 0; j < F; j++)
      for (let i = 0; i < F; i++) {
        const u = (i + 0.5) / F * 2 - 1, v = (j + 0.5) / F * 2 - 1;
        const [r, g, b, a] = frame(u, v, t, k);
        const o = ((oy + j) * W + ox + i) * 4;
        px[o] = r, px[o + 1] = g, px[o + 2] = b, px[o + 3] = a;
      }
  }
  writePng(name, W, W, px);
}

// a billow of smoke or dust: lumpy edge, denser core, a lighter top; it swells and thins with t
sheet('puff.png', (u, v, t) => {
  const warp = fbm(u * 2.2 + 3, v * 2.2 + 3 + t * 1.5, 11) - 0.5;
  const r = Math.hypot(u, v * 1.05) + warp * (0.35 + 0.25 * t);
  const edge = clamp((0.92 - r) / (0.35 + 0.2 * t), 0, 1);
  const body = 0.55 + 0.45 * fbm(u * 3.5 + t * 2, v * 3.5 - t, 23);
  const a = edge * edge * body * (1 - 0.35 * t);
  const shade = 0.78 + 0.22 * clamp(-v * 0.6 + 0.5, 0, 1) - 0.12 * (fbm(u * 5, v * 5, 41) - 0.5);
  return [shade, shade, shade, a];
});
// a tongue of flame: a rising teardrop with a ragged top, flickering; it shrinks and breaks up with t
sheet('flame.png', (u, v, t, k) => {
  const y = -v; // up
  const flick = fbm(u * 3 + k * 0.7, y * 2 - k * 0.9, 53) - 0.5;
  const w = 0.55 * (1 - 0.35 * t) * clamp(1 - (y + 0.6) / 1.6, 0, 1) + 0.05;
  const d = Math.abs(u + flick * 0.35 * (y + 0.7)) / Math.max(w, 0.02);
  const top = clamp((0.85 - 0.3 * t - y) / 0.4, 0, 1), bottom = clamp((y + 0.85) / 0.25, 0, 1);
  const a = clamp(1 - d, 0, 1) ** 1.5 * top * bottom * (1 - 0.4 * t);
  const core = clamp(1 - d * 1.6, 0, 1) * clamp(1 - (y + 0.3), 0, 1); // hotter at the base and the middle: whiter
  const c = 0.75 + 0.25 * core;
  return [c, c, c, a];
});
// the scorch a blast leaves on the road (the explosion kit's decal): a soot ring, darkest in the middle, its edge ragged
// (single frame, 128 px: rgb black, the alpha the soot)
{
  const W = 128, px = new Float32Array(W * W * 4);
  for (let j = 0; j < W; j++)
    for (let i = 0; i < W; i++) {
      const u = (i + 0.5) / W * 2 - 1, v = (j + 0.5) / W * 2 - 1;
      const r = Math.hypot(u, v) + (fbm(u * 3 + 9, v * 3 + 9, 61) - 0.5) * 0.35;
      const a = clamp((0.95 - r) / 0.5, 0, 1) ** 1.4 * (0.75 + 0.25 * fbm(u * 6, v * 6, 67));
      const o = (j * W + i) * 4;
      px[o] = px[o + 1] = px[o + 2] = 0.02, px[o + 3] = a;
    }
  writePng('scorch.png', W, W, px);
}
