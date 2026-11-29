#!/usr/bin/env node
// Larchmere's table textures, drawn here (no inputs, no dependencies beyond Node): a matte wool cloth and an oak
// table top, both tiling. The tiles, the estate boards and the middle board are drawn by the game's code (src/view.c).
//
//   node games/larchmere/tools/make-textures.mjs      writes games/larchmere/assets/textures/*.png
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

// wool: a deep slate-green twill, matte, a soft weave and a little mottling
{
  const N = 512, rgb = new Float32Array(N * N * 3);
  const base = [46, 70, 62], dark = [30, 48, 43], light = [62, 90, 80];
  for (let y = 0; y < N; y++)
    for (let x = 0; x < N; x++) {
      const twill = 0.5 + 0.5 * Math.sin(((x + y) / N) * Math.PI * 2 * 96);
      const thread = 0.5 + 0.5 * Math.sin((x / N) * Math.PI * 2 * 192) * Math.sin((y / N) * Math.PI * 2 * 192);
      const mottle = fbm((x / N) * 8, (y / N) * 8, 8, 3);
      const t = 0.35 * twill + 0.15 * thread + 0.5 * mottle;
      for (let c = 0; c < 3; c++) rgb[(y * N + x) * 3 + c] = mix(mix(dark[c], base[c], Math.min(1, t * 1.6)), light[c], Math.max(0, t - 0.62) * 1.5);
    }
  writePng('wool.png', N, N, rgb);
}

// oak: long grain along x, rays, a warm honey colour
{
  const N = 512, rgb = new Float32Array(N * N * 3);
  const a = [92, 60, 34], b = [140, 98, 58], c2 = [70, 44, 24];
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
