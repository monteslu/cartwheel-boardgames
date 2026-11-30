#!/usr/bin/env node
// Vinewright's table textures, drawn here (no inputs, no dependencies beyond Node): an oak table top, estate turf
// and field soil, all tiling. The cards, the board, the vines and the buildings are drawn by the game's code (src/view.c).
//
//   node games/vinewright/tools/make-textures.mjs      writes games/vinewright/assets/textures/*.png
import { deflateSync } from 'node:zlib';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'textures');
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
function writePng(name, w, h, rgb) {
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) {
    raw[y * (w * 3 + 1)] = 0;
    for (let i = 0; i < w * 3; i++) raw[y * (w * 3 + 1) + 1 + i] = Math.max(0, Math.min(255, Math.round(rgb[y * w * 3 + i])));
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
  const png = Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
  writeFileSync(join(OUT, name), png);
  writeFileSync(join(OUT, `${name}.cwimport`), 'texture.format = ktx2\ntexture.mode = uastc\ntexture.color = srgb\n');
  console.log(`${name} ${w}x${h} ${png.length} bytes`);
}

// tiling value noise
const hash2 = (x, y, seed) => {
  let h = (x * 374761393 + y * 668265263 + seed * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
};
function vnoise(x, y, p, seed) {
  const xi = Math.floor(x), yi = Math.floor(y), xf = x - xi, yf = y - yi;
  const s = (t) => t * t * (3 - 2 * t);
  const g = (a, b) => hash2(((a % p) + p) % p, ((b % p) + p) % p, seed);
  const a = g(xi, yi), b = g(xi + 1, yi), c = g(xi, yi + 1), d = g(xi + 1, yi + 1);
  return a + (b - a) * s(xf) + (c - a) * s(yf) + (a - b - c + d) * s(xf) * s(yf);
}
const fbm = (x, y, p, seed, oct = 5) => {
  let v = 0, amp = 0.5, tot = 0;
  for (let o = 0; o < oct; o++) { v += amp * vnoise(x * (1 << o), y * (1 << o), p * (1 << o), seed + o); tot += amp; amp *= 0.5; }
  return v / tot;
};
const mix = (a, b, t) => a + (b - a) * t;

// oak: long grain along x, rays, a warm honey colour
{
  const N = 512, rgb = new Float32Array(N * N * 3);
  const a = [96, 62, 36], b = [146, 102, 62], c2 = [70, 44, 24];
  for (let y = 0; y < N; y++)
    for (let x = 0; x < N; x++) {
      const warp = fbm((x / N) * 2, (y / N) * 6, 2, 9) * 6;
      const ring = 0.5 + 0.5 * Math.sin(((y / N) * 40 + warp) * Math.PI * 2 / 4);
      const fine = fbm((x / N) * 64, (y / N) * 4, 64, 5, 3);
      const t = 0.6 * ring + 0.4 * fine;
      const ray = fbm((x / N) * 16, (y / N) * 48, 16, 7, 2) > 0.72 ? 0.15 : 0;
      for (let k = 0; k < 3; k++) rgb[(y * N + x) * 3 + k] = mix(mix(c2[k], a[k], t), b[k], Math.max(0, t - 0.55) * 1.4 + ray);
    }
  writePng('oak.png', N, N, rgb);
}

// turf: short matte grass, mottled green with a few dry patches
{
  const N = 512, rgb = new Float32Array(N * N * 3);
  const dark = [52, 84, 36], mid = [84, 122, 52], dry = [128, 130, 70];
  for (let y = 0; y < N; y++)
    for (let x = 0; x < N; x++) {
      const blade = fbm((x / N) * 96, (y / N) * 96, 96, 11, 2);
      const patch = fbm((x / N) * 4, (y / N) * 4, 4, 13);
      const t = 0.55 * blade + 0.45 * patch;
      const d = Math.max(0, patch - 0.62) * 2.2;
      for (let k = 0; k < 3; k++) rgb[(y * N + x) * 3 + k] = mix(mix(dark[k], mid[k], Math.min(1, t * 1.5)), dry[k], Math.min(1, d));
    }
  writePng('grass.png', N, N, rgb);
}

// soil: tilled rows of brown earth, clods and small stones
{
  const N = 512, rgb = new Float32Array(N * N * 3);
  const deep = [62, 40, 26], earth = [104, 72, 46], stone = [150, 140, 124];
  for (let y = 0; y < N; y++)
    for (let x = 0; x < N; x++) {
      const row = 0.5 + 0.5 * Math.sin((x / N) * Math.PI * 2 * 8 + fbm((x / N) * 4, (y / N) * 4, 4, 17) * 2);
      const clod = fbm((x / N) * 32, (y / N) * 32, 32, 19, 3);
      const t = 0.6 * row + 0.4 * clod;
      const st = fbm((x / N) * 64, (y / N) * 64, 64, 23, 2) > 0.74 ? 0.6 : 0;
      for (let k = 0; k < 3; k++) rgb[(y * N + x) * 3 + k] = mix(mix(deep[k], earth[k], t), stone[k], st);
    }
  writePng('soil.png', N, N, rgb);
}
