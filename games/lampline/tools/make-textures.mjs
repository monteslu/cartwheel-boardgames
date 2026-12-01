#!/usr/bin/env node
// Lampline art: every texture the game loads, drawn here from the maps (data/maps.json, made by tools/gen-maps.mjs),
// Natural Earth's public-domain layers, shapes and noise (Node only).
//
//   node games/lampline/tools/make-textures.mjs [map ...]    writes games/lampline/assets/textures/*.png
//
// board_<map>.png  each board by day, an enamelled railway map: countries in soft tints, the sea drawn with
//                  water lines along the coasts, rivers, lakes, mountain ranges hatched, then the routes' car slots
//                  in their colours (tunnels with a dashed edge, ferries with their engines marked) and the cities
//                  (the board x -13..13, z -7..7 on 2184 x 1176 pixels; src/layout.h uses the same numbers and the
//                  same slot rule: slots start 0.36 from each city's centre, gaps of 0.08, a double's tracks 0.19
//                  either side of the line)
//                  The Southwest, a map of one country, is drawn by its ground instead: the land tinted by its height
//                  (ETOPO 2022, public domain, NOAA NCEI) from pale low desert to the tan plateaus and the high ranges,
//                  lit from the north-west, Natural Earth's deserts stippled with sand and the state lines dashed
// table.png        the pale oak of the table
import { deflateSync } from 'node:zlib';
import { mkdirSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { edgeDistance, fillPolygons, lineDistance, lines, loadData, loadRelief, seedDistance } from '../../common/geo/geo.mjs';
import { blurGrid, hillshade } from '../../common/geo/mapart.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'textures');
const MAPS = JSON.parse(readFileSync(join(HERE, '..', 'data', 'maps.json'), 'utf8'));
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
function writePng(name, img) {
  const { w, h, px } = img;
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) {
    raw[y * (w * 3 + 1)] = 0;
    for (let x = 0; x < w; x++)
      for (let k = 0; k < 3; k++) raw[y * (w * 3 + 1) + 1 + x * 3 + k] = Math.round(lin2srgb(px[(y * w + x) * 3 + k]) * 255);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; ihdr[9] = 2;
  const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
  writeFileSync(join(OUT, name), png);
  writeFileSync(join(OUT, `${name}.cwimport`), 'texture.format = ktx2\ntexture.mode = uastc\ntexture.color = srgb\n');
  console.log(`${name} ${w}x${h} ${png.length} bytes`);
}
const hex = (h) => [srgb2lin(((h >> 16) & 255) / 255), srgb2lin(((h >> 8) & 255) / 255), srgb2lin((h & 255) / 255)];
const mix = (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];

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
function fbm(x, y, seed, oct = 4) {
  let v = 0, amp = 0.5, f = 1;
  for (let o = 0; o < oct; o++) { v += amp * vnoise(x * f, y * f, seed + o * 17); f *= 2; amp *= 0.5; }
  return v;
}

// ── an RGB image in linear light, painted by signed distance (antialiased) ─────
const image = (w, h, c) => { const px = new Float32Array(w * h * 3); for (let i = 0; i < w * h; i++) px.set(c, i * 3); return { w, h, px }; };
function blend(img, x, y, c, a) {
  if (a <= 0 || x < 0 || y < 0 || x >= img.w || y >= img.h) return;
  const i = (y * img.w + x) * 3;
  for (let k = 0; k < 3; k++) img.px[i + k] += (c[k] - img.px[i + k]) * Math.min(1, a);
}
function paint(img, bbox, sdf, col, alpha = 1) {
  const [x0, y0, x1, y1] = bbox.map(Math.round);
  for (let y = Math.max(0, y0 - 2); y < Math.min(img.h, y1 + 2); y++)
    for (let x = Math.max(0, x0 - 2); x < Math.min(img.w, x1 + 2); x++) {
      const d = sdf(x + 0.5, y + 0.5), a = Math.max(0, Math.min(1, 0.5 - d));
      if (a > 0) blend(img, x, y, typeof col === 'function' ? col(x + 0.5, y + 0.5) : col, a * alpha);
    }
}
const circle = (img, cx, cy, r, col, alpha = 1) => paint(img, [cx - r, cy - r, cx + r, cy + r], (x, y) => Math.hypot(x - cx, y - cy) - r, col, alpha);
/* a rounded box centred at (cx, cy), half sizes hw x hh along its own axes, turned by rot */
function boxSdf(cx, cy, hw, hh, r, rot) {
  const c = Math.cos(rot), s = Math.sin(rot);
  return (x, y) => {
    const dx = x - cx, dy = y - cy;
    const u = Math.abs(dx * c + dy * s) - hw + r, v = Math.abs(-dx * s + dy * c) - hh + r;
    return Math.hypot(Math.max(u, 0), Math.max(v, 0)) + Math.min(Math.max(u, v), 0) - r;
  };
}
const rbox = (img, cx, cy, hw, hh, r, col, rot = 0, alpha = 1) => { const R = Math.hypot(hw, hh); paint(img, [cx - R, cy - R, cx + R, cy + R], boxSdf(cx, cy, hw, hh, r, rot), col, alpha); };

// ── the board ───────────────────────────────────────────────────────
export const PX = 84, BW = 26 * PX, BH = 14 * PX;
export const CLEAR = 0.36, GAP = 0.08, SLOT_W = 0.3, TWIN = 0.19;
export const CARD = [0x1e2a44, 0xd0392b, 0xee8a1c, 0xf1cc2b, 0x3c9a46, 0x2f6cc6, 0x8a4ab4, 0x2b2b30, 0xf3efe4]; /* src/view.c CARD_HEX */
const GREY = 0x9b9a94;
const TINTS = [0xead9a8, 0xd8c9e2, 0xc9dfb0, 0xf2cba6, 0xe6bcbc, 0xd5d7a6, 0xbfdcd2].map(hex); /* by Natural Earth's MAPCOLOR7 */
const SEA = hex(0x5f93b8), SEA_NEAR = hex(0x8cbcd6), WATERLINE = hex(0xc2dbe8), COAST = hex(0x3d5a6e), LAND_OTHER = hex(0xe3dcc6);
const RIVER = hex(0x5a92bc), BORDER = hex(0x8a7560), HATCH = hex(0x9a7a58), INK = hex(0x2a221c);

/* board x, z (units) to pixels, and lon/lat to pixels through the map's projection */
const toPxBoard = (x, z) => [(x + 13) * PX, (z + 7) * PX];
function projector(m) {
  const { lonm, latm, k, deg = 0, scale, cx, cy } = m.proj, a = (deg * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
  return (lon, lat) => {
    const x = (lon - lonm) * k, y = -(lat - latm);
    return toPxBoard((x * c - y * s - cx) * scale, (x * s + y * c - cy) * scale);
  };
}
/* a route's slots, as src/layout.h lays them */
export function slots(m, r, i) {
  const A = m.cities[r.a], B = m.cities[r.b];
  const dx0 = B.x - A.x, dz0 = B.z - A.z, d0 = Math.hypot(dx0, dz0), ux = dx0 / d0, uz = dz0 / d0;
  const off = r.twin >= 0 ? (r.twin > i ? -TWIN : TWIN) : 0, px = -uz * off, pz = ux * off;
  const a = [A.x + ux * CLEAR + px, A.z + uz * CLEAR + pz], b = [B.x - ux * CLEAR + px, B.z - uz * CLEAR + pz];
  const dx = b[0] - a[0], dz = b[1] - a[1], d = Math.hypot(dx, dz), step = d / r.len, out = [];
  for (let k = 0; k < r.len; k++) { const t = (k + 0.5) / r.len; out.push({ x: a[0] + dx * t, z: a[1] + dz * t, len: step - GAP, rot: Math.atan2(dz, dx) }); }
  return out;
}

/* the maps drawn by their ground (relief, deserts, state lines) instead of by country */
const GROUND = {
  southwest: { relief: { lon: [-124, -100], lat: [30.2, 40.75], stride: 4, sha: 'a04c369a408f2f3cbce1e62c0605de749348420cd853edbb96bc5295c74df04d' } },
};
/* height bands (metres) and their tints: low desert, high desert, plateau, mountains */
const HEIGHT = [[0, 0xf1e0b6], [700, 0xeedaa8], [1500, 0xe3cb98], [2300, 0xd6c19a], [3200, 0xc9bca6]].map(([h, c]) => [h, hex(c)]);
const SAND = hex(0xc4955a), STATE = hex(0x8a6a50);
function heightTint(h) {
  if (h <= HEIGHT[0][0]) return HEIGHT[0][1];
  for (let i = 1; i < HEIGHT.length; i++) if (h < HEIGHT[i][0]) return mix(HEIGHT[i - 1][1], HEIGHT[i][1], (h - HEIGHT[i - 1][0]) / (HEIGHT[i][0] - HEIGHT[i - 1][0]));
  return HEIGHT[HEIGHT.length - 1][1];
}
/* a ground map's extra layers on the board's pixels: height (metres), light, deserts and the state lines' distance */
function groundLayers(m, g, W, H, toPx) {
  const { lonm, latm, k, deg = 0, scale, cx, cy } = m.proj;
  if (deg) throw new Error(`${m.key}: a ground map is not turned`);
  const lonAt = (x) => ((x / PX - 13) / scale + cx) / k + lonm, latAt = (y) => -((y / PX - 7) / scale + cy) + latm;
  const relief = loadRelief(g.relief);
  let Z = new Float32Array(W * H);
  for (let y = 0; y < H; y++) { const la = latAt(y + 0.5); for (let x = 0; x < W; x++) Z[y * W + x] = relief.at(lonAt(x + 0.5), la); }
  Z = blurGrid(W, H, Z, 1, 2);
  const mx = (y) => (111320 * Math.cos((latAt(y) * Math.PI) / 180)) / (PX * scale * k), my = 110540 / (PX * scale);
  const lit = hillshade(W, H, Z, mx, my, 5);
  const regions = loadData('regions50');
  const desert = fillPolygons(W, H, { ...regions, features: regions.features.filter((f) => /Desert/.test(f.properties.FEATURECLA || f.properties.featurecla || '')) }, toPx, () => 1);
  const states = loadData('states50');
  const statePx = lines(states, (f) => /USA|MEX/.test(f.properties.adm0_a3 || f.properties.ADM0_A3 || '')).map((l) => l.map(([lon, lat]) => toPx(lon, lat)));
  const stateD = lineDistance(W, H, statePx, 4);
  return { Z, lit, desert, stateD };
}

let LAYERS = null;
function layers() {
  if (LAYERS) return LAYERS;
  const countries = loadData('countries50'), land = loadData('land50'), lakes = loadData('lakes50'), rivers = loadData('rivers50'), regions = loadData('regions50');
  LAYERS = { countries, land, lakes: { ...lakes, features: lakes.features.filter((f) => (f.properties.scalerank ?? 0) <= 5) },
    rivers: { ...rivers, features: rivers.features.filter((f) => (f.properties.scalerank ?? 9) <= 6) },
    ranges: { ...regions, features: regions.features.filter((f) => /Range\/mtn/.test(f.properties.FEATURECLA || f.properties.featurecla || '')) } };
  return LAYERS;
}

function board(m) {
  const L = layers(), toPx = projector(m), W = BW, H = BH;
  const tint = (f) => { const c = f.properties.MAPCOLOR7 ?? f.properties.mapcolor7 ?? 1; return Math.max(0, Math.min(6, c - 1)); };
  const nation = fillPolygons(W, H, L.countries, toPx, (f) => L.countries.features.indexOf(f));
  const landG = fillPolygons(W, H, L.land, toPx, () => 1);
  const lakeG = fillPolygons(W, H, L.lakes, toPx, () => 1);
  const rangeG = fillPolygons(W, H, L.ranges, toPx, () => 1);
  const isLand = new Uint8Array(W * H);
  for (let i = 0; i < W * H; i++) isLand[i] = (nation[i] >= 0 || landG[i] >= 0) && lakeG[i] < 0 ? 1 : 0;
  const fromLand = seedDistance(W, H, (i) => isLand[i] === 1, 90);
  const fromSea = seedDistance(W, H, (i) => isLand[i] === 0, 30);
  const border = edgeDistance(W, H, nation, 6, (a, b) => a >= 0 && b >= 0);
  const riverPx = lines(L.rivers).map((l) => l.map(([lon, lat]) => toPx(lon, lat)));
  const riverD = lineDistance(W, H, riverPx, 4);
  const G = GROUND[m.key] ? groundLayers(m, GROUND[m.key], W, H, toPx) : null;
  const img = image(W, H, SEA);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const i = y * W + x;
      let c;
      const n = fbm(x / 90, y / 90, 3);
      if (isLand[i]) {
        const f = nation[i] >= 0 ? L.countries.features[nation[i]] : null;
        c = f ? TINTS[tint(f)] : LAND_OTHER;
        if (G) { /* the ground: its height's tint, lit, a sand stipple on the deserts */
          c = heightTint(G.Z[i]);
          if (G.desert[i] >= 0) {
            c = mix(c, hex(0xf3dcaa), 0.35);
            const gx = Math.floor(x / 9), gy = Math.floor(y / 9), jx = hash2(gx, gy, 41) * 6 + 1.5, jy = hash2(gx, gy, 43) * 6 + 1.5;
            const dd = Math.hypot(x - (gx * 9 + jx), y - (gy * 9 + jy));
            if (dd < 1.6) c = mix(c, SAND, 0.4 * Math.min(1, 1.6 - dd));
          }
          const l = Math.max(0.8, Math.min(1.1, 1 + (G.lit[i] - 1) * 0.4));
          c = [c[0] * l, c[1] * l, c[2] * l];
        }
        c = mix(c, [c[0] * 0.86, c[1] * 0.84, c[2] * 0.8], (n - 0.35) * (G ? 0.4 : 0.8));
        /* a soft inner shade along the coast, the coastline itself */
        const e = fromSea[i];
        if (e < 14) c = mix(c, [c[0] * 0.82, c[1] * 0.84, c[2] * 0.86], (14 - e) / 14 * 0.5);
        if (rangeG[i] >= 0) { /* mountain ranges: fine hatching */
          const hv = ((x + y * 0.5) % 9 + 9) % 9;
          if (hv < 1.6) c = mix(c, HATCH, 0.38);
        }
        if (G && G.stateD[i] < 1.3 && border[i] > 3) c = mix(c, STATE, 0.5 * (1.3 - G.stateD[i]) / 1.3 * ((x + y) % 14 < 8 ? 1 : 0));
        if (border[i] < 1.4) c = mix(c, BORDER, 0.55 * (1.4 - border[i]) / 1.4 * ((x + y) % 10 < 6 ? 1 : 0.25));
        if (riverD[i] < 1.6) c = mix(c, RIVER, Math.min(1, (1.6 - riverD[i]) / 1.2));
        if (e < 1.6) c = mix(c, COAST, (1.6 - e) / 1.6 * 0.9);
      } else {
        const d = fromLand[i];
        c = mix(SEA_NEAR, SEA, Math.min(1, d / 70));
        c = mix(c, [c[0] * 0.92, c[1] * 0.94, c[2] * 0.97], n * 0.5);
        /* water lines: thin bands following the coast, fading out to sea */
        for (const ring of [9, 18, 29, 42]) {
          const dd = Math.abs(d - ring);
          if (dd < 1.1) c = mix(c, WATERLINE, (1.1 - dd) / 1.1 * Math.max(0, 1 - ring / 55) * 0.85);
        }
        if (lakeG[i] >= 0 && d < 1.6) c = mix(c, COAST, 0.6);
      }
      img.px.set(c, i * 3);
    }
  // paper grain and a light falloff toward the edges
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const i = (y * W + x) * 3, g = 0.97 + 0.05 * hash2(x, y, 11), vx = (x / W - 0.5) * 2, vy = (y / H - 0.5) * 2, v = 1 - 0.07 * (vx * vx + vy * vy);
      for (let k = 0; k < 3; k++) img.px[i + k] *= g * v;
    }
  // the frame: a dark rule and a gold one
  const frame = (inset, t, col) => {
    for (let y = 0; y < H; y++)
      for (let x = 0; x < W; x++) {
        const d = Math.min(x, y, W - 1 - x, H - 1 - y);
        if (d >= inset && d < inset + t) img.px.set(col, (y * W + x) * 3);
      }
  };
  frame(0, 18, hex(0x3a2a1c));
  frame(24, 4, hex(0xc9a24a));
  // routes: each car's slot, a dark rim, the colour inside; a tunnel's rim dashed; a ferry's engines marked
  m.routes.forEach((r, i) => {
    /* the slots a shade paler than the cards; a company's trains stand on them on a cream base, raised */
    const col = mix(hex(r.colour ? CARD[r.colour] : GREY), hex(0xfbf6ea), r.colour === 7 ? 0.06 : 0.1);
    slots(m, r, i).forEach((s, k) => {
      const [cx, cy] = toPxBoard(s.x, s.z), hw = (s.len / 2) * PX, hh = (SLOT_W / 2) * PX, rot = s.rot;
      rbox(img, cx + 2, cy + 3, hw, hh, 6, hex(0x1a140e), 0.35); /* a soft drop shadow */
      if (r.kind === 1) {
        /* a tunnel: a black rim broken into dashes */
        const sdf = boxSdf(cx, cy, hw + 3, hh + 3, 8, rot), c = Math.cos(rot), sn = Math.sin(rot), R = Math.hypot(hw, hh) + 6;
        paint(img, [cx - R, cy - R, cx + R, cy + R], (x, y) => {
          const along = (x - cx) * c + (y - cy) * sn, dash = ((along + 400) % 14) < 8;
          return dash ? sdf(x, y) : 9;
        }, INK);
        rbox(img, cx, cy, hw - 1, hh - 1, 5, hex(0xf6f0e0), rot);
        rbox(img, cx, cy, hw - 4, hh - 4, 3, col, rot);
      } else {
        rbox(img, cx, cy, hw + 1.5, hh + 1.5, 7, INK, rot);
        rbox(img, cx, cy, hw - 1.5, hh - 1.5, 5, col, rot);
      }
      if (r.kind === 2 && k < r.engines) { /* an engine needed: the lamp mark */
        circle(img, cx, cy, hh * 0.55, hex(0x1e2a44));
        circle(img, cx, cy, hh * 0.3, hex(0xf2b84b));
      }
      if (r.colour === 8 || r.colour === 3) rbox(img, cx, cy, hw - 4, hh - 4, 3, col, rot); /* light slots keep their face */
    });
  });
  // cities: a cream disc in a dark ring
  for (const c of m.cities) {
    const [cx, cy] = toPxBoard(c.x, c.z);
    circle(img, cx + 2, cy + 3, 0.23 * PX, hex(0x1a140e), 0.3);
    circle(img, cx, cy, 0.22 * PX, INK);
    circle(img, cx, cy, 0.17 * PX, hex(0xfbf6ea));
    circle(img, cx, cy, 0.07 * PX, hex(0x8a4a1a));
  }
  writePng(`board_${m.key}.png`, img);
}

// ── the table: pale oak boards ─────────────────────────────────────
function table() {
  const W = 512, H = 512, img = image(W, H, hex(0xc8a47a));
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const plank = Math.floor(x / 128), grain = fbm(x / 160 + plank * 7, y / 14, 5 + plank, 4), streak = Math.sin(y / 9 + grain * 6 + plank) * 0.5 + 0.5;
      let c = mix(hex(0xd6b48a), hex(0xb08458), grain * 0.7 + streak * 0.2);
      if (x % 128 < 2) c = mix(c, hex(0x6a4a2a), 0.6);
      img.px.set(c, (y * W + x) * 3);
    }
  writePng('table.png', img);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const only = process.argv.slice(2);
  if (!only.length || only.includes('table')) table();
  for (const m of MAPS) if (!only.length || only.includes(m.key)) board(m);
  rmSync(join(OUT, 'unused.png'), { force: true });
}
