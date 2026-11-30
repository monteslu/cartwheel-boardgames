#!/usr/bin/env node
// Atlas March's board: the real world, cut into 42 regions of our own choosing (whole countries, and the largest
// countries split between regions by the nearest of a few seed points), grouped into six continents. Writes
// data/map.json and src/map_data.h (the rules and the table read it); tools/make-textures.mjs paints the board
// from the same rasters (rasterize below).
//
//   node games/atlasmarch/tools/gen-map.mjs            write both files
//   node games/atlasmarch/tools/gen-map.mjs --check    the committed files are what this makes, and the board's rules hold
//   node games/atlasmarch/tools/gen-map.mjs --control  the check must catch Oceania cut off from the rest of the world
//
// The rules:
//   1. Land is where Natural Earth puts it (1:50m countries), on a Miller projection from 169 W round to 191 E and
//      from 57 S to 84 N, with Europe gently enlarged (a smooth bulge that never folds) so its regions read at the
//      table camera. Board: x -12..12, z north to south.
//   2. A region is a list of countries; a country split between regions goes to the region of its nearest seed.
//   3. Two regions touch when their land meets along at least two raster pixels; sea lanes (SEA below) join the
//      rest. Klondike and Okhotsk meet across the edge of the map (the strait between the two continents).
//   4. A region's army stands at the point deepest inside it (or its anchor); its name sits below, above or beside
//      it, wherever it hits no other name or army.
//   5. Check: 42 regions, every region at least two neighbours, every continent joined within itself, the whole
//      world one piece, no name over another name or army, cards 14 of each of the three designs.
//   Continent bonus: round((regions + regions on its border) / 2.5), at least 2.
//
// Coastlines and countries: Natural Earth (public domain), through games/common/geo.
import { readFileSync, writeFileSync, mkdirSync, existsSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadData, fillPolygons, seedDistance } from '../../common/geo/geo.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const GAME = join(HERE, '..');
export const BOARD_W = 24;
export const LON0 = -169, LAT_S = -57, LAT_N = 84;
const RW = 1440; // the rules raster: 4 pixels a degree across
const LABEL_H = 0.38, CHAR_W = 0.175, DISC_W = 0.44, ARMY_R = 0.36; // a name's box and an army's footprint at the table camera (world units)

export const CONTINENTS = [
  { name: 'North America', rgb: 0xc9a25a, label: [-136, 24] },
  { name: 'South America', rgb: 0x8fae5a, label: [-102, -22] },
  { name: 'Europe', rgb: 0x6f9bb8, label: [-28, 47] },
  { name: 'Africa', rgb: 0xc9824e, label: [-22, -8] },
  { name: 'Asia', rgb: 0xa8a14e, label: [166, 38] },
  { name: 'Oceania', rgb: 0xa47fae, label: [172, -24] },
];
// [name, continent, { A3 country code: seeds ([lon, lat] ...) or true (all of it) }, anchor [lon, lat] (optional)]
export const REGIONS = [
  ['Klondike', 0, { USA: [[-152, 63]], CAN: [[-135, 63]] }, [-150, 64]],
  ['Barrens', 0, { CAN: [[-110, 67], [-95, 70], [-80, 70], [-90, 64], [-100, 76], [-80, 78]] }, [-105, 66]],
  ['Thule', 0, { GRL: true, ISL: true }, [-42, 74]],
  ['Prairies', 0, { CAN: [[-115, 55], [-105, 54], [-124, 54], [-98, 52]] }, [-112, 55]],
  ['Laurentia', 0, { CAN: [[-80, 48], [-71, 50], [-63, 47], [-88, 50], [-70, 56], [-60, 53]], SPM: true }, [-74, 51]],
  ['Cascadia', 0, { USA: [[-120, 40], [-112, 42], [-106, 38], [-112, 34], [-120, 47], [-108, 46]] }, [-114, 40]],
  ['Appalachia', 0, { USA: [[-85, 36], [-78, 41], [-92, 40], [-97, 32], [-82, 30], [-93, 46], [-72, 43]], BMU: true }, [-88, 37]],
  ['Mesoamerica', 0, { MEX: true, GTM: true, BLZ: true, SLV: true, HND: true, NIC: true, CRI: true, PAN: true, CUB: true, JAM: true, HTI: true,
    DOM: true, BHS: true, PRI: true, CYM: true, TCA: true }, [-102, 23]],
  ['Llanos', 1, { VEN: true, COL: true, GUY: true, SUR: true, FRA: [[-53, 4]], TTO: true, ABW: true, CUW: true }, [-69, 6]],
  ['Andes', 1, { ECU: true, PER: true, BOL: true }, [-74, -10]],
  ['Amazonia', 1, { BRA: [[-62, -4], [-52, -4], [-68, -8], [-46, -4]] }, [-56, -2]],
  ['Cerrado', 1, { BRA: [[-48, -14], [-50, -23], [-40, -10], [-42, -20], [-53, -28], [-56, -14]], PRY: true }, [-47, -15]],
  ['Pampas', 1, { ARG: true, CHL: true, URY: true, FLK: true }, [-65, -36]],
  ['Albion', 2, { GBR: true, IRL: true, IMN: true, JEY: true, GGY: true }, [-2, 53]],
  ['Nordland', 2, { NOR: true, SWE: true, FIN: true, DNK: true, FRO: true, ALD: true }, [16, 63]],
  ['Iberia', 2, { ESP: true, PRT: true, AND: true }, [-4, 40]],
  ['Gallia', 2, { FRA: [[2, 46]], BEL: true, NLD: true, LUX: true, CHE: true, MCO: true }, [2, 46.5]],
  ['Danubia', 2, { DEU: true, AUT: true, CZE: true, SVK: true, HUN: true, POL: true, SVN: true, LIE: true }, [16, 50.5]],
  ['Adriatic', 2, { ITA: true, SMR: true, VAT: true, MLT: true, HRV: true, BIH: true, SRB: true, MNE: true, KOS: true, ALB: true, MKD: true,
    GRC: true, BGR: true, ROU: true }, [21, 42.5]],
  ['Sarmatia', 2, { EST: true, LVA: true, LTU: true, BLR: true, UKR: true, MDA: true, RUS: [[38, 56], [45, 60], [42, 47], [33, 67], [48, 64], [21, 55], [46, 52]] }, [36, 54]],
  ['Maghreb', 3, { MAR: true, SAH: true, DZA: true, TUN: true, LBY: true }, [6, 29]],
  ['Sahel', 3, { MRT: true, MLI: true, NER: true, TCD: true, SEN: true, GMB: true, GIN: true, GNB: true, SLE: true, LBR: true, CIV: true, BFA: true,
    GHA: true, TGO: true, BEN: true, NGA: true, CPV: true }, [0, 15]],
  ['Nile', 3, { EGY: true, SDN: true, SDS: true }, [30, 20]],
  ['Horn', 3, { ERI: true, ETH: true, DJI: true, SOM: true, SOL: true, KEN: true, UGA: true, RWA: true, BDI: true, TZA: true }, [38, 3]],
  ['Equatoria', 3, { CMR: true, CAF: true, GNQ: true, GAB: true, COG: true, COD: true, AGO: true, ZMB: true, STP: true }, [21, -4]],
  ['Kalahari', 3, { NAM: true, BWA: true, ZAF: true, LSO: true, SWZ: true, ZWE: true, MOZ: true, MWI: true, MDG: true, COM: true }, [24, -24]],
  ['Levant', 4, { TUR: true, CYP: true, CYN: true, GEO: true, ARM: true, AZE: true, SYR: true, LBN: true, ISR: true, PSX: true, JOR: true, IRQ: true }, [36, 37]],
  ['Arabia', 4, { SAU: true, YEM: true, OMN: true, ARE: true, QAT: true, KWT: true, BHR: true }, [46, 22]],
  ['Persia', 4, { IRN: true, AFG: true, PAK: true, TKM: true }, [67, 31]],
  ['Turan', 4, { KAZ: true, UZB: true, KGZ: true, TJK: true }, [67, 47]],
  ['Hindustan', 4, { IND: true, NPL: true, BGD: true, LKA: true, BTN: true }, [78, 21]],
  ['Indochina', 4, { MMR: true, THA: true, LAO: true, KHM: true, VNM: true, MYS: [[102, 4]], SGP: true }, [101, 17]],
  ['Yangtze', 4, { CHN: [[112, 28], [105, 30], [118, 30], [110, 23], [103, 25], [119, 36]], TWN: true, HKG: true, MAC: true }, [111, 28]],
  ['Gobi', 4, { MNG: true, CHN: [[112, 42], [125, 45], [128, 48], [106, 39]], PRK: true, KOR: true }, [104, 46]],
  ['Tibet', 4, { CHN: [[85, 32], [85, 40], [95, 34], [78, 36], [95, 40]] }, [86, 35]],
  ['Taiga', 4, { RUS: [[60, 60], [75, 62], [90, 60], [85, 70], [70, 68], [95, 55], [60, 54], [80, 54], [100, 66], [90, 76], [60, 74]] }, [82, 62]],
  ['Okhotsk', 4, { RUS: [[115, 60], [130, 62], [140, 55], [160, 62], [175, 66], [125, 70], [150, 70], [110, 54], [135, 50], [185, 66], [140, 75]] }, [140, 64]],
  ['Honshu', 4, { JPN: true }, [138, 36.5]],
  ['Sunda', 5, { IDN: [[106, -6], [100, 0], [114, -2], [120, -2], [122, -8], [128, -3]], MYS: [[114, 3]], BRN: true, TLS: true, PHL: true }, [114, -1]],
  ['Papua', 5, { PNG: true, IDN: [[138, -4], [134, -2]], SLB: true }, [143, -6]],
  ['Outback', 5, { AUS: [[120, -25], [133, -22], [132, -30], [125, -17]] }, [124, -25]],
  ['Coral Coast', 5, { AUS: [[146, -25], [147, -34], [145, -17], [146, -42], [141, -37]], NZL: true }, [145, -26]],
];
// sea lanes (and the strait across the map's edge)
export const SEA = [
  ['Klondike', 'Okhotsk'], ['Thule', 'Barrens'], ['Thule', 'Laurentia'], ['Thule', 'Albion'], ['Albion', 'Gallia'], ['Albion', 'Nordland'],
  ['Iberia', 'Maghreb'], ['Adriatic', 'Maghreb'], ['Horn', 'Arabia'], ['Arabia', 'Persia'], ['Amazonia', 'Sahel'], ['Indochina', 'Sunda'],
  ['Yangtze', 'Sunda'], ['Gobi', 'Honshu'], ['Okhotsk', 'Honshu'], ['Sunda', 'Outback'], ['Papua', 'Coral Coast'],
];
// land that is part of a country but never part of the board (far islands): a polygon whose outer ring's mean is
// in the box is left out
const DROP = {
  USA: (lon, lat) => lon > 0 || (lon < -150 && lat < 30), FRA: (lon, lat) => !((lon > -6 && lon < 10 && lat > 40) || (lon > -55 && lon < -51 && lat > 1 && lat < 7)),
  ESP: (lon) => lon < -10, PRT: (lon) => lon < -10, CHL: (lon) => lon < -80, ECU: (lon) => lon < -85, NZL: (lon) => lon > 178,
  NOR: (lon, lat) => lat < 50, ZAF: (lon, lat) => lat < -40, AUS: (lon, lat) => lon > 155 || lon < 110,
};

// ── projection ─────────────────────────────────────────────────────
const D2R = Math.PI / 180;
const miller = (lat) => 1.25 * Math.log(Math.tan(Math.PI / 4 + 0.4 * lat * D2R));
const Y_N = miller(LAT_N), Y_S = miller(LAT_S), SPAN_X = 2 * Math.PI, SPAN_Y = Y_N - Y_S;
export const BOARD_D = +(BOARD_W * SPAN_Y / SPAN_X).toFixed(3);
const EU = { x: (20 - LON0) * D2R, y: miller(46), s2: 0.5 ** 2, k: 1.2 };
/* lon/lat to board units (x east from the left edge 0..BOARD_W, y south from the top 0..BOARD_D), Europe bulged */
export function proj(lon, lat) {
  let X = (lon - LON0) * D2R, Y = Y_N - miller(Math.max(LAT_S - 5, Math.min(LAT_N + 5, lat)));
  let dx = X - EU.x, dy = Y - (Y_N - EU.y);
  const f = 1 + EU.k * Math.exp(-(dx * dx + dy * dy) / EU.s2);
  X = EU.x + dx * f, Y = Y_N - EU.y + dy * f;
  return [(X / SPAN_X) * BOARD_W, (Y / SPAN_Y) * BOARD_D];
}
/* a ring in the map's longitudes: a ring wholly west of LON0 moves round to the east */
function shiftRing(r) {
  let s = 0;
  for (const [lon] of r) s += lon;
  return s / r.length < LON0 ? r.map(([lon, lat]) => [lon + 360, lat]) : r;
}

// ── rasters ────────────────────────────────────────────────────────
let COUNTRIES = null;
function countries() {
  if (COUNTRIES) return COUNTRIES;
  const geo = loadData('countries50');
  const feats = geo.features.map((f) => {
    const g = f.geometry;
    const polys = !g ? [] : g.type === 'Polygon' ? [g.coordinates] : g.type === 'MultiPolygon' ? g.coordinates : [];
    const a3 = f.properties.ADM0_A3, drop = DROP[a3];
    const keep = (p) => { if (!drop) return true; let lo = 0, la = 0; for (const [x, y] of p[0]) lo += x, la += y; return !drop(lo / p[0].length, la / p[0].length); };
    return { a3, name: f.properties.NAME, polys: polys.filter(keep).map((p) => p.map(shiftRing)) };
  });
  COUNTRIES = feats;
  return feats;
}
/* the board's rasters at rw pixels across: country index per pixel (-1 sea) and region index per pixel (-1 none),
 * with the pixel to board units scale */
export function rasterize(rw, regions = REGIONS) {
  const rh = Math.round((rw * BOARD_D) / BOARD_W), sc = rw / BOARD_W;
  const feats = countries();
  const geo = { features: feats.map((f, i) => ({ i, geometry: { type: 'MultiPolygon', coordinates: f.polys } })) };
  const toPx = (lon, lat) => { const [x, y] = proj(lon, lat); return [x * sc, y * sc]; };
  const country = fillPolygons(rw, rh, geo, toPx, (f) => f.i);
  // which regions may own each country, with their seeds in pixels
  const cand = new Map();
  regions.forEach(([, , cs], ri) => {
    for (const [a3, seeds] of Object.entries(cs)) {
      if (!cand.has(a3)) cand.set(a3, []);
      cand.get(a3).push({ ri, seeds: seeds === true ? null : seeds.map(([lo, la]) => toPx(lo, la)) });
    }
  });
  const region = new Int16Array(rw * rh).fill(-1);
  const unknown = new Map();
  for (let y = 0; y < rh; y++)
    for (let x = 0; x < rw; x++) {
      const i = y * rw + x, c = country[i];
      if (c < 0) continue;
      const a3 = feats[c].a3, cs = cand.get(a3);
      if (!cs) { unknown.set(a3, (unknown.get(a3) || 0) + 1); continue; }
      if (cs.length === 1 && !cs[0].seeds) { region[i] = cs[0].ri; continue; }
      let best = -1, bd = Infinity;
      for (const { ri, seeds } of cs) {
        if (!seeds) continue;
        for (const [sx, sy] of seeds) {
          const d = (sx - x) ** 2 + (sy - y) ** 2;
          if (d < bd) bd = d, best = ri;
        }
      }
      region[i] = best;
    }
  return { rw, rh, sc, country, region, feats, unknown, toPx };
}

// ── the board ──────────────────────────────────────────────────────
export function build({ control = false } = {}) {
  const R = rasterize(RW);
  const { rw, rh, sc, region } = R;
  const n = REGIONS.length, names = REGIONS.map((r) => r[0]), idx = new Map(names.map((nm, i) => [nm, i]));
  const problems = [];
  for (const [a3, px] of R.unknown) if (px > 40) problems.push(`country ${a3} (${px} px) belongs to no region`);
  // touching land
  const touch = new Map();
  const key = (a, b) => (a < b ? `${a},${b}` : `${b},${a}`);
  for (let y = 0; y < rh; y++)
    for (let x = 0; x < rw; x++) {
      const a = region[y * rw + x];
      if (a < 0) continue;
      for (const j of [x + 1 < rw ? y * rw + x + 1 : -1, y + 1 < rh ? (y + 1) * rw + x : -1]) {
        const b = j >= 0 ? region[j] : -1;
        if (b >= 0 && b !== a) touch.set(key(a, b), (touch.get(key(a, b)) || 0) + 1);
      }
    }
  const adj = Array.from({ length: n }, () => new Set());
  const land = [];
  for (const [k, c] of touch) {
    if (c < 2) continue;
    const [a, b] = k.split(',').map(Number);
    adj[a].add(b), adj[b].add(a), land.push([a, b]);
  }
  const sea = [];
  for (const [an, bn] of SEA) {
    const a = idx.get(an), b = idx.get(bn);
    if (a === undefined || b === undefined) throw new Error(`sea lane ${an}-${bn}: no such region`);
    if (control && (REGIONS[a][1] === 5) !== (REGIONS[b][1] === 5)) continue; // the control: Oceania's lanes cut
    if (adj[a].has(b)) problems.push(`sea lane ${an}-${bn} joins regions whose land already meets`);
    adj[a].add(b), adj[b].add(a), sea.push([a, b]);
  }
  // armies and their name plates: each army stands inside its region with its plate (the troop count's disc, then the
  // name) just below it (or above), the plate kept off other regions' land where it can be; the pair goes where it hits no other pair and no continent's name, as deep inside the region
  // as it can and near the region's preferred point (its anchor, else its middle). The smallest regions choose first.
  const area = new Array(n).fill(0), cx = new Array(n).fill(0), cy = new Array(n).fill(0);
  for (let i = 0; i < rw * rh; i++) if (region[i] >= 0) { const r = region[i]; area[r]++, cx[r] += i % rw, cy[r] += Math.floor(i / rw); }
  const inside = seedDistance(rw, rh, (i) => region[i] < 0 || (i % rw < rw - 1 && region[i + 1] !== region[i]) || (i >= rw && region[i - rw] !== region[i]), 40);
  const boxes = [];
  const hit = (b) => boxes.some((q) => b[0] < q[2] && q[0] < b[2] && b[1] < q[3] && q[1] < b[3]);
  for (const cn of CONTINENTS) {
    const [lx, lz] = proj(cn.label[0], cn.label[1]), x = lx - BOARD_W / 2, z = lz - BOARD_D / 2, w = (cn.name.length + 3) * 0.2;
    boxes.push([x - w / 2, z - 0.05, x + w / 2, z + 0.5]);
  }
  const regions = REGIONS.map(([name, cont], r) => ({ name, cont, area: area[r] }));
  const smallFirst = regions.map((_, r) => r).sort((p, q) => area[p] - area[q]);
  const PLATE_DZ = ARMY_R + 0.2;
  const pairBoxes = (r, x, z, dz) => {
    const far = 1 + 0.04 * Math.max(0, -z); // (the far side of the board looks smaller: a name there covers more of it)
    const w = (regions[r].name.length * CHAR_W + DISC_W) * far, h = LABEL_H * far;
    return [[x - ARMY_R, z - ARMY_R, x + ARMY_R, z + ARMY_R], [x - w / 2, z + dz - h / 2, x + w / 2, z + dz + h / 2]];
  };
  /* how much of a plate lies on another region's land (it may hang over the sea) */
  const onOthers = (r, b) => {
    let n = 0, k = 0;
    for (let i = 0; i <= 6; i++)
      for (let j = 0; j <= 2; j++) {
        const x = Math.floor((b[0] + ((b[2] - b[0]) * i) / 6 + BOARD_W / 2) * sc), y = Math.floor((b[1] + ((b[3] - b[1]) * j) / 2 + BOARD_D / 2) * sc);
        k++;
        if (x >= 0 && y >= 0 && x < rw && y < rh && region[y * rw + x] >= 0 && region[y * rw + x] !== r) n++;
      }
    return n / k;
  };
  for (const r of smallFirst) {
    const [, , , anchor] = REGIONS[r];
    const [px, py] = anchor ? R.toPx(anchor[0], anchor[1]) : [cx[r] / area[r], cy[r] / area[r]];
    let best = null, bv = -1e9;
    const step = 2;
    for (let y = 0; y < rh; y += step)
      for (let x = 0; x < rw; x += step) {
        const i = y * rw + x;
        if (region[i] !== r || inside[i] < 1.5) continue;
        const wx = (x + 0.5) / sc - BOARD_W / 2, wz = (y + 0.5) / sc - BOARD_D / 2;
        for (const dz of [PLATE_DZ, -PLATE_DZ - 0.05]) {
          const bx = pairBoxes(r, wx, wz, dz);
          if (bx[1][0] < -BOARD_W / 2 || bx[1][2] > BOARD_W / 2 || bx[1][1] < -BOARD_D / 2 + 0.1 || bx[1][3] > BOARD_D / 2 - 0.9 || bx.some(hit)) continue;
          const v = Math.min(inside[i], 10) - 0.06 * Math.hypot(x - px, y - py) - 8 * onOthers(r, bx[1]) - (dz < 0 ? 1.5 : 0);
          if (v > bv) bv = v, best = { x: wx, z: wz, bx, dz };
        }
      }
    if (!best) { problems.push(`${regions[r].name}: no room for its army and name`); regions[r].x = regions[r].z = regions[r].lx = regions[r].lz = 0; continue; }
    boxes.push(...best.bx);
    Object.assign(regions[r], { x: +best.x.toFixed(3), z: +best.z.toFixed(3), lx: +best.x.toFixed(3), lz: +(best.z + best.dz).toFixed(3) });
  }
  // continents
  const conts = CONTINENTS.map((c, ci) => {
    const members = regions.map((g, i) => (g.cont === ci ? i : -1)).filter((i) => i >= 0);
    const border = members.filter((i) => [...adj[i]].some((j) => regions[j].cont !== ci)).length;
    const [lx, lz] = proj(c.label[0], c.label[1]);
    return { ...c, first: members[0], count: members.length, border, bonus: Math.max(2, Math.round((members.length + border) / 2.5)),
      lx: +(lx - BOARD_W / 2).toFixed(3), lz: +(lz - BOARD_D / 2).toFixed(3) };
  });
  for (const [ci, c] of conts.entries()) {
    const members = regions.map((g, i) => (g.cont === ci ? i : -1)).filter((i) => i >= 0);
    if (members.some((m, k) => m !== c.first + k)) problems.push(`${c.name}: its regions are not listed together`);
    const seen = new Set([members[0]]), st = [members[0]];
    while (st.length) for (const j of adj[st.pop()]) if (regions[j].cont === ci && !seen.has(j)) seen.add(j), st.push(j);
    if (seen.size !== members.length) problems.push(`${c.name} is not joined within itself`);
  }
  {
    const seen = new Set([0]), st = [0];
    while (st.length) for (const j of adj[st.pop()]) if (!seen.has(j)) seen.add(j), st.push(j);
    if (seen.size !== n) problems.push(`the world is in pieces: ${names.filter((_, i) => !seen.has(i)).join(', ')} cut off`);
  }
  for (const [i, g] of regions.entries()) {
    if (adj[i].size < 2) problems.push(`${g.name} has ${adj[i].size} neighbour(s)`);
    if (g.area < 60) problems.push(`${g.name} is too small (${g.area} px)`);
  }
  if (n !== 42) problems.push(`${n} regions, not 42`);
  // card designs: 14 each, spread by a fixed shuffle
  let s = 20261130;
  const rnd = () => { s = (s + 0x6d2b79f5) | 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  const order = regions.map((_, i) => i);
  for (let i = order.length - 1; i > 0; i--) { const j = Math.floor(rnd() * (i + 1)); [order[i], order[j]] = [order[j], order[i]]; }
  order.forEach((r, k) => { regions[r].design = k % 3; });
  for (let d = 0; d < 3; d++) if (regions.filter((g) => g.design === d).length !== 14) problems.push(`design ${d}: not 14 cards`);
  return { regions, adj: adj.map((a) => [...a].sort((p, q) => p - q)), land, sea, conts, problems, boardW: BOARD_W, boardD: BOARD_D };
}

function header(m) {
  const L = [];
  L.push('/* Atlas March board: made by tools/gen-map.mjs (do not edit). Regions, continents, who touches whom, where each');
  L.push(' * army and name stands on the table (world units: x east, z south, board centred on 0). */');
  L.push('#ifndef AM_MAP_DATA_H\n#define AM_MAP_DATA_H\n\n#include <stdint.h>\n');
  L.push(`#define AM_NTERR ${m.regions.length}\n#define AM_NCONT ${m.conts.length}\n#define AM_NSEA ${m.sea.length}`);
  L.push(`#define AM_BOARD_W ${m.boardW.toFixed(3)}f\n#define AM_BOARD_D ${m.boardD.toFixed(3)}f\n`);
  L.push('typedef struct am_terr_def { const char *name; int cont, design; float x, z, lx, lz; } am_terr_def;');
  L.push('typedef struct am_cont_def { const char *name; int first, count, bonus; uint32_t rgb; float lx, lz; } am_cont_def;\n');
  L.push('static const am_terr_def AM_TERRS[AM_NTERR] = {');
  for (const g of m.regions) L.push(`  { "${g.name}", ${g.cont}, ${g.design}, ${g.x.toFixed(3)}f, ${g.z.toFixed(3)}f, ${g.lx.toFixed(3)}f, ${g.lz.toFixed(3)}f },`);
  L.push('};\nstatic const am_cont_def AM_CONTS[AM_NCONT] = {');
  for (const c of m.conts) L.push(`  { "${c.name}", ${c.first}, ${c.count}, ${c.bonus}, 0x${c.rgb.toString(16).padStart(6, '0')}, ${c.lx.toFixed(3)}f, ${c.lz.toFixed(3)}f },`);
  L.push('};\n/* neighbours of each region, a bit each */\nstatic const uint64_t AM_ADJ[AM_NTERR] = {');
  for (const a of m.adj) L.push(`  0x${a.reduce((v, j) => v | (1n << BigInt(j)), 0n).toString(16).padStart(11, '0')}ull,`);
  L.push('};\n/* the sea lanes (the table draws them; the strait across the edge is the first) */\nstatic const uint8_t AM_SEA[AM_NSEA][2] = {');
  L.push(`  ${m.sea.map(([a, b]) => `{ ${a}, ${b} }`).join(', ')},`);
  L.push('};\n\n#endif');
  return L.join('\n') + '\n';
}
function json(m) {
  return JSON.stringify({ boardW: m.boardW, boardD: m.boardD, conts: m.conts, regions: m.regions, adj: m.adj, sea: m.sea }, null, 1) + '\n';
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const arg = process.argv[2] || '';
  const jsonPath = join(GAME, 'data', 'map.json'), hPath = join(GAME, 'src', 'map_data.h');
  if (arg === '--control') {
    const m = build({ control: true });
    if (m.problems.some((p) => /in pieces/.test(p))) { console.log(`control caught: ${m.problems.find((p) => /in pieces/.test(p))}`); process.exit(0); }
    console.log('control NOT caught');
    process.exit(1);
  }
  const m = build();
  if (m.problems.length) { console.error(m.problems.map((p) => `FAIL ${p}`).join('\n')); process.exit(1); }
  if (arg === '--check') {
    const same = existsSync(jsonPath) && existsSync(hPath) && readFileSync(jsonPath, 'utf8') === json(m) && readFileSync(hPath, 'utf8') === header(m);
    if (!same) { console.error('FAIL the committed map is not what gen-map.mjs makes (run it)'); process.exit(1); }
    console.log(`ok   board: ${m.regions.length} regions, ${m.land.length} land borders, ${m.sea.length} sea lanes, bonuses ${m.conts.map((c) => `${c.name} ${c.bonus}`).join(', ')}`);
    process.exit(0);
  }
  mkdirSync(dirname(jsonPath), { recursive: true });
  writeFileSync(jsonPath, json(m));
  writeFileSync(hPath, header(m));
  console.log(`wrote ${jsonPath} and ${hPath}: ${m.regions.length} regions, ${m.land.length} land borders, ${m.sea.length} sea lanes`);
  for (const c of m.conts) console.log(`  ${c.name}: ${c.count} regions, ${c.border} on the border, bonus ${c.bonus}`);
  for (const [i, g] of m.regions.entries()) console.log(`  ${g.name.padEnd(12)} ${String(g.area).padStart(6)} px  ${m.adj[i].map((j) => m.regions[j].name).join(', ')}`);
}
