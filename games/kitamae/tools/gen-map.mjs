#!/usr/bin/env node
// Kitamae's board: real castle towns and ports of western and central Japan at their real places, joined by land
// roads and sea lanes of our own choosing, never another game's board. Writes data/map.json (tools/make-textures.mjs
// paints the board from it) and src/map_data.h (the rules and the table read it).
//
//   node games/kitamae/tools/gen-map.mjs            write both files
//   node games/kitamae/tools/gen-map.mjs --check    the committed files are what this makes, and the layout rules hold
//   node games/kitamae/tools/gen-map.mjs --control  the layout check must catch a road laid across another
//
// The rules:
//   1. Towns stand where they are: longitude scaled by the cosine of the map's middle latitude, north up, the box
//      scaled to fill the board. Towns closer than MIN_GAP are pushed apart along the line between them (at most
//      MAX_NUDGE world units; the check fails past that), so every town's ring of house spots stays clear.
//   2. Every road or lane has ONE spot for a traveller, in its middle. A land road is straight; a sea lane bows into an
//      arc toward open water (the bow with the least land under it).
//   3. Each province's seal and each town's name go where they hit nothing: candidate places scored against the towns,
//      the spots, the lines, the names already placed and the board's edge.
//   4. Check: no two lines cross (except at a shared town), no spot touches another spot or a town, every town has a
//      way in, the network is one piece, the market and hand areas (open sea) hold no town, spot or line.
//
// Positions are public facts (WGS84, rounded to 0.01 degree). Coastlines: Natural Earth (public domain), through
// games/common/geo.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { segCross, loadData, landRings, onLand } from '../../common/geo/geo.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const GAME = join(HERE, '..');
export const BOARD_W = 22, BOARD_D = 12.4;
const MARGIN = 0.3;
export const LON = [128.85, 141.05], LAT = [31.25, 37.0];
const TOWN_R = 0.36, SPOT_R = 0.17, MIN_GAP = 1.32, MAX_NUDGE = 0.6, HOUSE_R = 0.25;
const LABEL_H = 0.34, CHAR_W = 0.185, SEAL_R = 0.3;
// the open-sea areas the table uses for cards (world x0, z0, x1, z1): the market in the Sea of Japan (north-west), the
// hand in the Pacific (south-east), the discard piles south of Shikoku and Kyushu
export const AREAS = {
  market: [-10.6, -5.9, -0.9, -3.5],
  hand: [4.5, 2.75, 10.8, 5.95],
  piles: [-3.7, 3.85, 4.1, 5.95],
  plaques: [8.2, -1.2, 10.8, 2.4],
};
// cards on the table (world units): the market's seven slots in a row, the four discard piles
export const CARD_W = 1.2, CARD_H = 1.68;
const rowX = (a, n, gap) => { const w = n * CARD_W + (n - 1) * gap, x0 = (a[0] + a[2]) / 2 - w / 2; return Array.from({ length: n }, (_, i) => x0 + CARD_W / 2 + i * (CARD_W + gap)); };
export const MARKET = { x: rowX(AREAS.market, 7, 0.16), z: AREAS.market[1] + 0.12 + CARD_H / 2 };
MARKET.extraZ = MARKET.z + CARD_H / 2 + 0.3;
export const PILES = { x: rowX(AREAS.piles, 4, 0.55), z: AREAS.piles[1] + 0.08 + CARD_H / 2 };

// Goods (index): 0 timber, 1 rice, 2 iron, 3 sake, 4 silk. Provinces: old province names, our own grouping.
export const PROVINCES = ['Chikuzen', 'Higo', 'Satsuma', 'Nagato', 'Iyo', 'Sanuki', 'Izumo', 'Harima', 'Yamashiro', 'Owari', 'Echizen', 'Shinano', 'Musashi'];
// The first town is the capital (Osaka): no province, no goods, where every player's travellers start.
export const TOWNS = [
  { name: 'Osaka', lon: 135.5, lat: 34.69, prov: -1 },
  { name: 'Hirado', lon: 129.55, lat: 33.37, prov: 0 },
  { name: 'Hakata', lon: 130.4, lat: 33.59, prov: 0 },
  { name: 'Kokura', lon: 130.88, lat: 33.88, prov: 0 },
  { name: 'Nagasaki', lon: 129.87, lat: 32.75, prov: 1 },
  { name: 'Kumamoto', lon: 130.71, lat: 32.8, prov: 1 },
  { name: 'Kagoshima', lon: 130.56, lat: 31.6, prov: 2 },
  { name: 'Oita', lon: 131.61, lat: 33.24, prov: 2 },
  { name: 'Hagi', lon: 131.4, lat: 34.41, prov: 3 },
  { name: 'Hiroshima', lon: 132.46, lat: 34.39, prov: 3 },
  { name: 'Matsuyama', lon: 132.77, lat: 33.84, prov: 4 },
  { name: 'Kochi', lon: 133.53, lat: 33.56, prov: 4 },
  { name: 'Takamatsu', lon: 134.05, lat: 34.34, prov: 5 },
  { name: 'Tokushima', lon: 134.55, lat: 34.07, prov: 5 },
  { name: 'Matsue', lon: 133.05, lat: 35.47, prov: 6 },
  { name: 'Tottori', lon: 134.24, lat: 35.5, prov: 6 },
  { name: 'Okayama', lon: 133.92, lat: 34.66, prov: 7 },
  { name: 'Himeji', lon: 134.69, lat: 34.82, prov: 7 },
  { name: 'Kyoto', lon: 135.77, lat: 35.01, prov: 8 },
  { name: 'Wakayama', lon: 135.17, lat: 34.23, prov: 8 },
  { name: 'Tsu', lon: 136.51, lat: 34.72, prov: 9 },
  { name: 'Nagoya', lon: 136.91, lat: 35.18, prov: 9 },
  { name: 'Sunpu', lon: 138.38, lat: 34.98, prov: 9 },
  { name: 'Fukui', lon: 136.22, lat: 36.06, prov: 10 },
  { name: 'Kanazawa', lon: 136.65, lat: 36.56, prov: 10 },
  { name: 'Matsumoto', lon: 137.97, lat: 36.24, prov: 11 },
  { name: 'Kofu', lon: 138.57, lat: 35.66, prov: 11 },
  { name: 'Odawara', lon: 139.16, lat: 35.26, prov: 12 },
  { name: 'Edo', lon: 139.69, lat: 35.69, prov: 12 },
];
// provinces on an island of their own: their roads need not reach the capital
const ISLANDS = [4, 5];
// Roads (L) and sea lanes (S): two towns each
export const LINKS = [
  ['L', 'Hakata', 'Kokura'], ['L', 'Hakata', 'Kumamoto'], ['L', 'Nagasaki', 'Kumamoto'],
  ['L', 'Kumamoto', 'Kagoshima'], ['L', 'Kumamoto', 'Oita'], ['L', 'Kokura', 'Oita'], ['L', 'Kokura', 'Hagi'],
  ['L', 'Hagi', 'Hiroshima'], ['L', 'Hiroshima', 'Matsue'], ['L', 'Hiroshima', 'Okayama'], ['L', 'Himeji', 'Kyoto'],
  ['L', 'Okayama', 'Tottori'], ['L', 'Okayama', 'Himeji'], ['L', 'Osaka', 'Kyoto'],
  ['L', 'Osaka', 'Wakayama'], ['L', 'Osaka', 'Tsu'], ['L', 'Kyoto', 'Fukui'], ['L', 'Kyoto', 'Nagoya'],
  ['L', 'Tsu', 'Nagoya'], ['L', 'Fukui', 'Kanazawa'], ['L', 'Kanazawa', 'Matsumoto'], ['L', 'Nagoya', 'Matsumoto'],
  ['L', 'Nagoya', 'Sunpu'], ['L', 'Matsumoto', 'Kofu'], ['L', 'Kofu', 'Edo'], ['L', 'Kofu', 'Sunpu'],
  ['L', 'Sunpu', 'Odawara'], ['L', 'Odawara', 'Edo'], ['L', 'Matsuyama', 'Kochi'], ['L', 'Matsuyama', 'Takamatsu'],
  ['L', 'Takamatsu', 'Tokushima'], ['L', 'Kochi', 'Tokushima'],
  ['S', 'Nagasaki', 'Kagoshima'], ['S', 'Hirado', 'Nagasaki'], ['S', 'Matsue', 'Tottori'], ['S', 'Himeji', 'Osaka'], ['S', 'Okayama', 'Matsuyama'], ['S', 'Hirado', 'Hakata'], ['S', 'Hakata', 'Hagi'], ['S', 'Kokura', 'Hiroshima'],
  ['S', 'Oita', 'Matsuyama'], ['S', 'Oita', 'Kochi'], ['S', 'Kagoshima', 'Oita'], ['S', 'Hiroshima', 'Matsuyama'],
  ['S', 'Hagi', 'Matsue'], ['S', 'Tottori', 'Kanazawa'], ['S', 'Okayama', 'Takamatsu'],
  ['S', 'Osaka', 'Tokushima'], ['S', 'Wakayama', 'Tokushima'], ['S', 'Kochi', 'Wakayama'], ['S', 'Wakayama', 'Tsu'],
  ['S', 'Tsu', 'Sunpu'], ['S', 'Sunpu', 'Edo'],
];

// ── projection ─────────────────────────────────────────────────────
const LAT_MID = (LAT[0] + LAT[1]) / 2, KX = Math.cos((LAT_MID * Math.PI) / 180);
const PW = (LON[1] - LON[0]) * KX, PH = LAT[1] - LAT[0];
const SCALE = Math.min((BOARD_W - 2 * MARGIN) / PW, (BOARD_D - 2 * MARGIN) / PH);
export const PROJ = { lon0: LON[0], lat1: LAT[1], kx: KX, scale: SCALE, ox: -PW * SCALE / 2, oz: -PH * SCALE / 2 };
export const project = (lon, lat) => [PROJ.ox + (lon - LON[0]) * KX * SCALE, PROJ.oz + (LAT[1] - lat) * SCALE];
const unproject = (x, z) => [LON[0] + (x - PROJ.ox) / (KX * SCALE), LAT[1] - (z - PROJ.oz) / SCALE];

const r3 = (v) => Math.round(v * 1000) / 1000;
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
const boxDist = (p, b) => Math.hypot(Math.max(b[0] - p[0], 0, p[0] - b[2]), Math.max(b[1] - p[1], 0, p[1] - b[3]));
const boxOverlap = (a, b, pad = 0) => a[0] < b[2] + pad && b[0] < a[2] + pad && a[1] < b[3] + pad && b[1] < a[3] + pad;
function segBoxDist(a, b, box) {
  let d = Infinity;
  for (let i = 0; i <= 16; i++) { const t = i / 16; d = Math.min(d, boxDist([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t], box)); }
  return d;
}
function segPointDist(p, a, b) {
  const dx = b[0] - a[0], dz = b[1] - a[1], t = Math.max(0, Math.min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dz) / (dx * dx + dz * dz || 1)));
  return Math.hypot(p[0] - a[0] - dx * t, p[1] - a[1] - dz * t);
}

export function build({ control = false } = {}) {
  const rings = landRings(loadData('land50'));
  const towns = TOWNS.map((t) => ({ ...t, real: project(t.lon, t.lat) }));
  towns.forEach((t) => { t.at = t.real.slice(); });
  // 1. push towns apart
  for (let it = 0; it < 200; it++) {
    let moved = false;
    for (let i = 0; i < towns.length; i++)
      for (let j = i + 1; j < towns.length; j++) {
        const a = towns[i].at, b = towns[j].at, d = dist(a, b);
        if (d >= MIN_GAP) continue;
        const k = (MIN_GAP - d) / 2 + 0.002, ux = (b[0] - a[0]) / d, uz = (b[1] - a[1]) / d;
        a[0] -= ux * k, a[1] -= uz * k, b[0] += ux * k, b[1] += uz * k;
        moved = true;
      }
    if (!moved) break;
  }
  const idx = new Map(towns.map((t, i) => [t.name, i]));
  const links = LINKS.map(([k, a, b]) => {
    if (!idx.has(a) || !idx.has(b)) throw new Error(`link ${a}-${b}: unknown town`);
    return { sea: k === 'S', a: idx.get(a), b: idx.get(b) };
  });
  if (control) links.push({ sea: false, a: idx.get('Nagasaki'), b: idx.get('Edo') });
  const landFrac = (pts) => pts.reduce((s, [x, z]) => s + (onLand(rings, ...unproject(x, z)) ? 1 : 0), 0) / pts.length;
  for (const r of links) {
    const A = towns[r.a].at, B = towns[r.b].at, L = dist(A, B);
    const nx = -(B[1] - A[1]) / L, nz = (B[0] - A[0]) / L;
    const sample = (bow) => {
      const mx = (A[0] + B[0]) / 2 + nx * bow * 2, mz = (A[1] + B[1]) / 2 + nz * bow * 2, pts = [];
      for (let i = 0; i <= 40; i++) { const t = i / 40, u = 1 - t; pts.push([u * u * A[0] + 2 * u * t * mx + t * t * B[0], u * u * A[1] + 2 * u * t * mz + t * t * B[1]]); }
      return pts;
    };
    let bow = 0;
    if (r.sea) {
      // the bow with the least land under its middle (the ends sit on land), a little straighter preferred
      let best = Infinity;
      for (let b = -0.8 * L; b <= 0.8 * L + 1e-9; b += 0.02 * L) {
        const pts = sample(b).slice(6, 35);
        const s = landFrac(pts) + Math.abs(b) / L * 0.25;
        if (s < best - 1e-9) best = s, bow = b;
      }
    }
    r.bow = r3(bow);
    r.poly = sample(bow).map(([x, z]) => [r3(x), r3(z)]);
    r.spot = r.poly[20];
    r.land = landFrac(r.poly.slice(6, 35));
  }
  // 3. province seals and names
  const fixed = [];
  for (const t of towns) fixed.push([t.at[0], t.at[1], TOWN_R + 0.05]);
  for (const r of links) fixed.push([r.spot[0], r.spot[1], SPOT_R, r]);
  const placedBoxes = Object.values(AREAS).map((a) => a.slice());
  const half = [BOARD_W / 2 - 0.35, BOARD_D / 2 - 0.35];
  const score = (box, self, lineW = 3, clear = 0.06) => {
    let pen = 0;
    if (box[0] < -half[0] || box[2] > half[0] || box[1] < -half[1] || box[3] > half[1]) pen += 100;
    for (const [x, z, rr, spot] of fixed) { const d = boxDist([x, z], box) - rr; if (d < clear) pen += spot && clear === 0 ? 3 + (clear - d) * 25 : 10 + (clear - d) * 40; } /* (a name may just graze a spot socket) */
    for (const r of links) {
      let d = Infinity;
      for (let i = 1; i < r.poly.length; i++) d = Math.min(d, segBoxDist(r.poly[i - 1], r.poly[i], box));
      if (d < 0.04) pen += lineW + (0.04 - d) * 4;
    }
    for (const b of placedBoxes) if (boxOverlap(box, b, 0.05)) pen += 50;
    pen += 0.4 * boxDist(self, box);
    return pen;
  };
  // seals: near the middle of the province's towns
  const seals = PROVINCES.map((name, p) => {
    const own = towns.filter((t) => t.prov === p);
    const c = [own.reduce((s, t) => s + t.at[0], 0) / own.length, own.reduce((s, t) => s + t.at[1], 0) / own.length];
    let best = null;
    for (let a = 0; a < 24; a++)
      for (const rr of [0, 0.3, 0.55, 0.8, 1.05, 1.3]) {
        const x = c[0] + Math.cos((a / 24) * Math.PI * 2) * rr, z = c[1] + Math.sin((a / 24) * Math.PI * 2) * rr;
        const box = [x - SEAL_R, z - SEAL_R, x + SEAL_R, z + SEAL_R];
        const nearest = towns.reduce((m, t, i) => (dist(t.at, [x, z]) < dist(towns[m].at, [x, z]) ? i : m), 0);
        const s = score(box, c) + rr * 0.6 + (towns[nearest].prov === p ? 0 : 8) + (onLand(rings, ...unproject(x, z)) ? 0 : 20) + a * 1e-4;
        if (!best || s < best.s) best = { s, x, z, box };
      }
    placedBoxes.push(best.box);
    return { name, x: r3(best.x), z: r3(best.z), pen: best.s };
  });
  for (const sl of seals) fixed.push([sl.x, sl.z, SEAL_R]);
  // names, the most crowded towns first
  const crowd = (t) => towns.reduce((s, o) => s + (o === t ? 0 : 1 / (dist(o.at, t.at) + 0.2)), 0);
  const order = towns.map((t, i) => i).sort((i, j) => crowd(towns[j]) - crowd(towns[i]));
  const place = (i) => {
    const t = towns[i], [cx, cz] = t.at;
    const lw = t.name.length * CHAR_W + 0.1, lh = LABEL_H;
    let best = null;
    for (let a = 0; a < 16; a++) {
      const ang = (a / 16) * Math.PI * 2, dx = Math.cos(ang), dz = Math.sin(ang);
      for (const extra of [0, 0.12, 0.25, 0.4, 0.55, 0.7, 0.9, 1.1]) {
        const o2 = TOWN_R + 0.04 + extra;
        const lx = cx + dx * (o2 + lw / 2 * Math.abs(dx)), lz = cz + dz * (o2 + lh / 2 * Math.abs(dz));
        const box = [lx - lw / 2, lz - lh / 2, lx + lw / 2, lz + lh / 2];
        const nearer = towns.some((o) => o !== t && boxDist(o.at, box) < boxDist(t.at, box) + 0.05); /* (the box edge nearest a town: a name reads as the closest town's) */
        const s = score(box, t.at, 0.8, 0.0) + extra * 3 + a * 1e-4 + (dz > 0.3 ? 0 : 0.3) + (nearer ? 30 : 0);
        if (!best || s < best.s) best = { s, lx, lz, box };
      }
    }
    t.label = { x: r3(best.lx), z: r3(best.lz), pen: best.s, box: best.box };
    placedBoxes.push(best.box);
  };
  for (const i of order) place(i);
  // then a crowded name tries again with every other name in place, a few rounds
  for (let pass = 0; pass < 6; pass++)
    for (const i of order) {
      if (towns[i].label.pen < 10) continue; /* (a name may graze a town's rim by a tenth of a unit: under 14) */
      /* it goes first, then its nearest neighbours find room round it */
      const near = towns.map((o, k) => k).filter((k) => k !== i).sort((a, b) => dist(towns[a].at, towns[i].at) - dist(towns[b].at, towns[i].at)).slice(0, 2 + (pass % 3));
      for (const k of [i, ...near]) placedBoxes.splice(placedBoxes.indexOf(towns[k].label.box), 1);
      for (const k of [i, ...near]) place(k);
    }
  // 4. checks
  const problems = [];
  for (const t of towns) {
    const n = dist(t.at, t.real);
    if (n > MAX_NUDGE) problems.push(`${t.name} moved ${n.toFixed(2)} from its place`);
  }
  for (let i = 0; i < links.length; i++)
    for (let j = i + 1; j < links.length; j++) {
      const A = links[i], B = links[j];
      if ((A.a === B.a && A.b === B.b) || (A.a === B.b && A.b === B.a)) problems.push(`two links between ${towns[A.a].name} and ${towns[A.b].name}`);
      if (A.a === B.a || A.a === B.b || A.b === B.a || A.b === B.b) continue;
      let crossed = false;
      for (let p = 1; p < A.poly.length && !crossed; p++) for (let q = 1; q < B.poly.length && !crossed; q++) if (segCross(A.poly[p - 1], A.poly[p], B.poly[q - 1], B.poly[q])) crossed = true;
      if (crossed) problems.push(`links ${towns[A.a].name}-${towns[A.b].name} and ${towns[B.a].name}-${towns[B.b].name} cross`);
    }
  for (let i = 0; i < links.length; i++) {
    for (let j = i + 1; j < links.length; j++) if (dist(links[i].spot, links[j].spot) < 2 * SPOT_R + 0.08) problems.push(`the spots of ${towns[links[i].a].name}-${towns[links[i].b].name} and ${towns[links[j].a].name}-${towns[links[j].b].name} touch`);
    for (const t of towns) if (dist(links[i].spot, t.at) < TOWN_R + SPOT_R + 0.04) problems.push(`the spot of link ${i} touches ${t.name}`);
    // a line passing through a town it does not join
    for (const [k, t] of towns.entries()) {
      if (k === links[i].a || k === links[i].b) continue;
      for (let p = 1; p < links[i].poly.length; p++) if (segPointDist(t.at, links[i].poly[p - 1], links[i].poly[p]) < TOWN_R) { problems.push(`link ${towns[links[i].a].name}-${towns[links[i].b].name} runs through ${t.name}`); break; }
    }
    if (links[i].sea && links[i].land > 0.45) problems.push(`sea lane ${towns[links[i].a].name}-${towns[links[i].b].name} is mostly over land`);
  }
  const deg = towns.map(() => 0);
  for (const r of links) deg[r.a]++, deg[r.b]++;
  towns.forEach((t, i) => { if (deg[i] < 2) problems.push(`${t.name} has ${deg[i]} link(s)`); });
  for (const sea of [false, true]) { // every town of a kind's network reachable from the capital by that kind
    const seen = new Set([0]), stack = [0];
    while (stack.length) { const c = stack.pop(); for (const r of links) if (r.sea === sea) for (const [x, y] of [[r.a, r.b], [r.b, r.a]]) if (x === c && !seen.has(y)) seen.add(y), stack.push(y); }
    const has = new Set(links.filter((r) => r.sea === sea).flatMap((r) => [r.a, r.b]));
    for (const k of has) if (!seen.has(k) && !(!sea && ISLANDS.includes(towns[k].prov))) problems.push(`${towns[k].name} is cut off from Osaka by ${sea ? 'sea' : 'land'}`);
  }
  for (const [nm, a] of Object.entries(AREAS)) {
    for (const t of towns) if (boxDist(t.at, a) < TOWN_R + 0.05) problems.push(`${t.name} is in the ${nm} area`);
    for (const r of links) for (let p = 1; p < r.poly.length; p++) if (segBoxDist(r.poly[p - 1], r.poly[p], a) < 0.05) { problems.push(`link ${towns[r.a].name}-${towns[r.b].name} runs through the ${nm} area`); break; }
  }
  for (const t of towns) {
    if (t.label.pen >= 14) problems.push(`${t.name}'s name is crowded (${t.label.pen.toFixed(1)})`);
    const lw = t.name.length * CHAR_W + 0.1, lb = [t.label.x - lw / 2, t.label.z - LABEL_H / 2, t.label.x + lw / 2, t.label.z + LABEL_H / 2];
    for (const o of towns) if (o !== t && boxDist(o.at, lb) < boxDist(t.at, lb) + 0.05) problems.push(`${t.name}'s name is nearer ${o.name}`);
  }
  for (const s of seals) if (s.pen >= 10) problems.push(`the seal of ${s.name} is crowded (${s.pen.toFixed(1)})`);
  return { towns, links, seals, problems };
}

function header(m) {
  const { towns, links, seals } = m;
  const f = (v) => `${v.toFixed(3)}f`;
  const L = [];
  L.push('/* Kitamae board: GENERATED by games/kitamae/tools/gen-map.mjs (do not edit; run the script). */');
  L.push('#ifndef KI_MAP_DATA_H', '#define KI_MAP_DATA_H', '', '#include <stdint.h>', '');
  L.push(`#define KI_NTOWN ${towns.length}`, `#define KI_NLINK ${links.length}`, `#define KI_NPROV ${seals.length}`, `#define KI_HOUSE_R ${f(HOUSE_R)}`, '');
  L.push('typedef struct ki_town_def {', '  const char *name;', '  float x, z;              /* the town\'s middle */', '  float label_x, label_z;  /* the middle of its name */', '  int8_t prov;             /* -1: the capital */', '} ki_town_def;');
  L.push('typedef struct ki_link_def { int8_t a, b, sea; float bow, spot_x, spot_z; } ki_link_def;');
  L.push('typedef struct ki_prov_def { const char *name; float x, z; } ki_prov_def;', '');
  L.push('static const ki_town_def KI_TOWNS[KI_NTOWN] = {');
  for (const t of towns) L.push(`  { ${JSON.stringify(t.name)}, ${f(t.at[0])}, ${f(t.at[1])}, ${f(t.label.x)}, ${f(t.label.z)}, ${t.prov} },`);
  L.push('};');
  L.push('static const ki_link_def KI_LINKS[KI_NLINK] = {');
  for (const r of links) L.push(`  { ${r.a}, ${r.b}, ${r.sea ? 1 : 0}, ${f(r.bow)}, ${f(r.spot[0])}, ${f(r.spot[1])} }, /* ${towns[r.a].name} - ${towns[r.b].name} */`);
  L.push('};');
  L.push('static const ki_prov_def KI_PROVS[KI_NPROV] = {');
  for (const s of seals) L.push(`  { ${JSON.stringify(s.name)}, ${f(s.x)}, ${f(s.z)} },`);
  L.push('};');
  L.push(`#define KI_CARD_W ${f(CARD_W)}`, `#define KI_CARD_H ${f(CARD_H)}`);
  L.push(`static const float KI_MARKET_X[7] = { ${MARKET.x.map(f).join(', ')} };`, `#define KI_MARKET_Z ${f(MARKET.z)}`, `#define KI_MARKET_EXTRA_Z ${f(MARKET.extraZ)}`);
  L.push(`static const float KI_PILE_X[4] = { ${PILES.x.map(f).join(', ')} };`, `#define KI_PILE_Z ${f(PILES.z)}`);
  for (const [k, a] of Object.entries(AREAS)) L.push(`static const float KI_AREA_${k.toUpperCase()}[4] = { ${a.map(f).join(', ')} };`);
  L.push('', '#endif', '');
  return L.join('\n');
}

function json(m) {
  return `${JSON.stringify({
    board: { w: BOARD_W, d: BOARD_D }, proj: PROJ, lon: LON, lat: LAT, houseR: HOUSE_R, townR: TOWN_R, areas: AREAS, card: { w: CARD_W, h: CARD_H }, market: MARKET, piles: PILES,
    provinces: m.seals.map((s) => ({ name: s.name, x: s.x, z: s.z })),
    towns: m.towns.map((t) => ({ name: t.name, lon: t.lon, lat: t.lat, prov: t.prov, x: r3(t.at[0]), z: r3(t.at[1]), label: { x: t.label.x, z: t.label.z } })),
    links: m.links.map((r) => ({ a: r.a, b: r.b, sea: r.sea, bow: r.bow, spot: r.spot, poly: r.poly })),
  }, null, 1)}\n`;
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const arg = process.argv[2];
  if (arg === '--control') {
    const m = build({ control: true });
    if (!m.problems.some((p) => /cross|runs through/.test(p))) { console.log('CONTROL a road across the map: NOT caught'); process.exit(1); }
    console.log('CONTROL a road across the map: caught');
    process.exit(0);
  }
  const m = build();
  const H = join(GAME, 'src', 'map_data.h'), J = join(GAME, 'data', 'map.json');
  if (arg === '--check') {
    const bad = m.problems.slice();
    if (readFileSync(H, 'utf8') !== header(m)) bad.push('src/map_data.h is not what gen-map.mjs makes');
    if (readFileSync(J, 'utf8') !== json(m)) bad.push('data/map.json is not what gen-map.mjs makes');
    if (bad.length) { for (const b of bad) console.log(`FAIL ${b}`); process.exit(1); }
    console.log(`ok   board: ${m.towns.length} towns, ${m.links.length} links, ${m.seals.length} provinces`);
    process.exit(0);
  }
  for (const p of m.problems) console.log(`WARN ${p}`);
  mkdirSync(join(GAME, 'data'), { recursive: true });
  writeFileSync(H, header(m));
  writeFileSync(J, json(m));
  console.log(`${m.towns.length} towns, ${m.links.length} links (${m.links.filter((r) => r.sea).length} by sea), ${m.seals.length} provinces; ${m.problems.length} problems`);
  for (const t of m.towns) console.log(`  ${t.name.padEnd(10)} ${t.at.map((v) => v.toFixed(2)).join(',')} moved ${dist(t.at, t.real).toFixed(2)}`);
}
