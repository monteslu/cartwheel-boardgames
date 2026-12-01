#!/usr/bin/env node
// Lampline's maps: real cities at their real places, linked by rail routes our own rules make from public data
// (GeoNames for the cities, Natural Earth for the coasts and the mountain ranges), never from any other game's board.
//
//   node games/lampline/tools/gen-maps.mjs --extract   rewrite data/places.tsv from GeoNames cities15000
//   node games/lampline/tools/gen-maps.mjs --extract-picks   rewrite data/places-picked.tsv (the picked maps' towns) from
//                                                      GeoNames cities1000
//   node games/lampline/tools/gen-maps.mjs             write src/lampline_maps.h and data/maps.json
//   node games/lampline/tools/gen-maps.mjs --check     the files match what the data and the rules make, and every map
//                                                      holds its rules (below)
//   node games/lampline/tools/gen-maps.mjs --control   the same checks on a map with two crossing routes: must fail
//
// The rules, per map:
//   1. Project the map's box (longitude scaled by the cosine of its middle latitude) and scale it so the populous places
//      fill the board's face (x -12..12, z -6.2..6.2 of a 26 x 14 board; src/layout.h uses the same numbers).
//   2. Cities: the map's countries' most populous places first, each kept only when it stands far enough from the cities
//      already kept and its name label (drawn under it) overlaps no other label or city. Names longer than 11 letters
//      are left out.
//   3. Routes: the Delaunay triangulation of the cities cut down to its Gabriel edges (nothing crosses); a route much
//      longer than the map's median goes. The shortest triangulation edges come back where a city would have fewer than
//      two routes or the map would fall apart; no city keeps more than six.
//   4. A route's length in cars follows its length on the board (the map's median route is about 2.9 cars), 1 to 6.
//      A route mostly over water is a ferry (grey, it needs 1 engine card, 2 when it is 4 cars or longer); a route that
//      runs mostly through a mountain range (Natural Earth's ranges) is a tunnel (at most a quarter of the routes: the
//      ones deepest in the mountains). The busiest short land routes between big cities
//      are doubled (two tracks side by side, two colours).
//   5. Colours: about a fifth of the land routes are grey (any one colour); the rest take the eight colours, each colour
//      getting about the same number of cars, a colour not already at either end where it can.
//   6. Tickets: city pairs scored by their shortest route (the sum of the cars); about 36 ordinary tickets of 5 to 13
//      spread over the map (no city in more than three) and 6 long ones between far ends of the map.
//   7. Trains per player: about a sixth of all the cars on the map (30 to 45).
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { ROOT, delaunay, landRings, loadData, onLand, segCross } from '../../common/geo/geo.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const GAME = join(HERE, '..');
export const BOARD_W = 26, BOARD_D = 14;
const FIT_W = 23.2, FIT_D = 11.4; // the cities' area inside the board's frame
const MAX_CITY = 44, MAX_ROUTE = 128, MAX_TICKET = 48, NCOLOUR = 8;
/* The Southwest's cities: [name on the board, GeoNames name, state], the most wanted first */
const SOUTHWEST_PICKS = [
  ['Los Angeles', 'Los Angeles', 'CA'], ['Phoenix', 'Phoenix', 'AZ'], ['Las Vegas', 'Las Vegas', 'NV'], ['El Paso', 'El Paso', 'TX'],
  ['San Diego', 'San Diego', 'CA'], ['Albuquerque', 'Albuquerque', 'NM'], ['Tucson', 'Tucson', 'AZ'], ['Fresno', 'Fresno', 'CA'],
  ['Bakersfield', 'Bakersfield', 'CA'], ['Reno', 'Reno', 'NV'], ['Flagstaff', 'Flagstaff', 'AZ'], ['Yuma', 'Yuma', 'AZ'],
  ['St. George', 'Saint George', 'UT'], ['Grand Junction', 'Grand Junction', 'CO'], ['Durango', 'Durango', 'CO'], ['Pueblo', 'Pueblo', 'CO'],
  ['Barstow', 'Barstow', 'CA'], ['Kingman', 'Kingman', 'AZ'], ['Gallup', 'Gallup', 'NM'], ['Roswell', 'Roswell', 'NM'],
  ['Page', 'Page', 'AZ'], ['Holbrook', 'Holbrook', 'AZ'], ['Alamosa', 'Alamosa', 'CO'], ['Silver City', 'Silver City', 'NM'],
  ['Raton', 'Raton', 'NM'], ['Tonopah', 'Tonopah', 'NV'], ['Ely', 'Ely', 'NV'], ['Bishop', 'Bishop', 'CA'],
  ['San Luis Obispo', 'San Luis Obispo', 'CA'], ['Richfield', 'Richfield', 'UT'], ['Palm Springs', 'Palm Springs', 'CA'], ['Santa Barbara', 'Santa Barbara', 'CA'],
  ['Santa Fe', 'Santa Fe', 'NM'], ['Farmington', 'Farmington', 'NM'], ['Moab', 'Moab', 'UT'], ['Cedar City', 'Cedar City', 'UT'],
  ['Prescott', 'Prescott', 'AZ'], ['Nogales', 'Nogales', 'AZ'], ['Montrose', 'Montrose', 'CO'], ['Needles', 'Needles', 'CA'],
  ['El Centro', 'El Centro', 'CA'], ['Las Cruces', 'Las Cruces', 'NM'], ['Colorado Springs', 'Colorado Springs', 'CO'], ['Carson City', 'Carson City', 'NV'],
  ['Indio', 'Indio', 'CA'], ['Tucumcari', 'Tucumcari', 'NM'], ['Hobbs', 'Hobbs', 'NM'], ['Alamogordo', 'Alamogordo', 'NM'],
  ['Douglas', 'Douglas', 'AZ'], ['Hawthorne', 'Hawthorne', 'NV'], ['Ajo', 'Ajo', 'AZ'], ['Lamar', 'Lamar', 'CO'],
  ['Price', 'Price', 'UT'], ['Show Low', 'Show Low', 'AZ'],
];
/* its routes, along the real rail lines and highways between those towns (by Sacramento, Holbrook, Moab, ...) */
const SOUTHWEST_CORRIDORS = [
  ['Reno', 'Hawthorne'], ['Reno', 'Fresno'], ['Reno', 'Ely'],
  ['Hawthorne', 'Tonopah'], ['Hawthorne', 'Bishop'], ['Bishop', 'Tonopah'],
  ['Bishop', 'Bakersfield'], ['Bishop', 'Barstow'], ['Tonopah', 'Las Vegas'],
  ['Tonopah', 'Ely'], ['Fresno', 'Bakersfield'], ['Bakersfield', 'Los Angeles'],
  ['Bakersfield', 'Barstow'], ['Los Angeles', 'Barstow'], ['Los Angeles', 'San Diego'],
  ['Los Angeles', 'Indio'], ['San Diego', 'Yuma'], ['Indio', 'Yuma'],
  ['Barstow', 'Las Vegas'], ['Barstow', 'Kingman'], ['Las Vegas', 'Kingman'],
  ['Las Vegas', 'St. George'], ['Las Vegas', 'Ely'], ['Ely', 'Richfield'],
  ['St. George', 'Richfield'], ['St. George', 'Page'], ['Richfield', 'Page'],
  ['Richfield', 'Price'], ['Richfield', 'Grand Junction'], ['Price', 'Grand Junction'],
  ['Page', 'Flagstaff'], ['Page', 'Durango'], ['Page', 'Grand Junction'],
  ['Kingman', 'Flagstaff'], ['Kingman', 'Phoenix'], ['Flagstaff', 'Phoenix'],
  ['Flagstaff', 'Gallup'], ['Flagstaff', 'Show Low'], ['Phoenix', 'Yuma'],
  ['Ajo', 'Phoenix'], ['Ajo', 'Tucson'], ['Phoenix', 'Tucson'],
  ['Phoenix', 'Show Low'], ['Show Low', 'Gallup'], ['Show Low', 'Silver City'],
  ['Tucson', 'Douglas'], ['Tucson', 'Silver City'], ['Douglas', 'El Paso'],
  ['Silver City', 'El Paso'], ['El Paso', 'Alamogordo'], ['El Paso', 'Albuquerque'],
  ['El Paso', 'Hobbs'], ['Alamogordo', 'Roswell'], ['Tucson', 'El Paso'],
  ['Roswell', 'Hobbs'], ['Roswell', 'Tucumcari'], ['Hobbs', 'Tucumcari'],
  ['Albuquerque', 'Tucumcari'], ['Albuquerque', 'Gallup'], ['Albuquerque', 'Alamosa'],
  ['Albuquerque', 'Durango'], ['Gallup', 'Durango'], ['Durango', 'Alamosa'],
  ['Durango', 'Grand Junction'], ['Alamosa', 'Pueblo'], ['Albuquerque', 'Raton'],
  ['Raton', 'Pueblo'], ['Raton', 'Lamar'], ['Kingman', 'Yuma'],
  ['Alamogordo', 'Albuquerque'], ['Ely', 'St. George'],
  ['Pueblo', 'Lamar'], ['Lamar', 'Tucumcari'], ['Grand Junction', 'Pueblo'],
];
export const MAPS = [
  { key: 'europe', title: 'Europe', lon: [-11, 52], lat: [35.8, 60.5], n: 42, skipCc: ['DZ', 'TN', 'MA', 'LY', 'SY', 'IQ', 'IR', 'GE', 'AM', 'AZ', 'LB', 'IL', 'JO', 'CY', 'PS', 'KZ'] },
  { key: 'namerica', title: 'North America', lon: [-124.5, -67], lat: [25, 50.5], n: 38, cc: ['US', 'CA', 'MX'] },
  { key: 'alps', fitBox: true, title: 'The Alps', lon: [4.2, 17], lat: [43.6, 48.6], n: 38, cc: ['FR', 'CH', 'IT', 'AT', 'DE', 'SI', 'LI', 'MC', 'HR'] },
  { key: 'danube', fitBox: true, title: 'The Danube', lon: [8, 30.5], lat: [42.2, 50.2], n: 38, cc: ['DE', 'AT', 'CZ', 'SK', 'HU', 'HR', 'RS', 'RO', 'BG', 'SI', 'BA', 'MD', 'UA'] },
  { key: 'anatolia', fitBox: true, title: 'Anatolia', lon: [25.5, 45], lat: [35.8, 42.2], n: 36, cc: ['TR'] },
  { key: 'ganges', fitBox: true, title: 'The Ganges Plain', lon: [68.5, 92.5], lat: [20.8, 32.2], n: 38, cc: ['IN', 'NP', 'BD', 'PK', 'BT'] },
  /* a picked map: its cities named (in the order they are kept, each still kept only far enough from the others),
   * placed from data/places-picked.tsv, and its routes laid along the real rail and highway corridors between them */
  { key: 'southwest', fitBox: true, title: 'The Southwest', lon: [-122.4, -101.4], lat: [31.25, 39.7], n: 40, minSpace: 1.5, maxName: 15, picks: SOUTHWEST_PICKS, corridors: SOUTHWEST_CORRIDORS },
];
const inMap = (m, p) => p.lon >= m.lon[0] && p.lon <= m.lon[1] && p.lat >= m.lat[0] && p.lat <= m.lat[1] &&
  (!m.cc || m.cc.includes(p.cc)) && (!m.skipCc || !m.skipCc.includes(p.cc));

/* a map's projection: lon/lat to board x/z and back */
export function projection(m, fitPts) {
  const latm = (m.lat[0] + m.lat[1]) / 2, k = Math.cos((latm * Math.PI) / 180), lonm = (m.lon[0] + m.lon[1]) / 2;
  const raw = (lon, lat) => [(lon - lonm) * k, -(lat - latm)];
  const pts = fitPts || [[m.lon[0], m.lat[0]], [m.lon[1], m.lat[1]]].map(([a, b]) => raw(a, b));
  let best = null;
  for (let deg = m.turn ? -45 : 0; deg <= (m.turn ? 45 : 0); deg += 5) { /* only a long diagonal country is turned */
    const a = (deg * Math.PI) / 180, c = Math.cos(a), sn = Math.sin(a);
    const q = pts.map(([x, y]) => [x * c - y * sn, x * sn + y * c]);
    const xs = q.map((p) => p[0]), ys = q.map((p) => p[1]);
    const w = Math.max(...xs) - Math.min(...xs), h = Math.max(...ys) - Math.min(...ys);
    const scale = Math.min(FIT_W / w, FIT_D / h);
    if (!best || scale > best.scale + 1e-9) best = { deg, scale, cx: (Math.max(...xs) + Math.min(...xs)) / 2, cy: (Math.max(...ys) + Math.min(...ys)) / 2 };
  }
  const { deg, scale, cx, cy } = best, a = (deg * Math.PI) / 180, c = Math.cos(a), sn = Math.sin(a);
  const fwd = (lon, lat) => { const [x, y] = raw(lon, lat); return [(x * c - y * sn - cx) * scale, (x * sn + y * c - cy) * scale]; };
  const inv = (bx, bz) => { const x = bx / scale + cx, y = bz / scale + cy; const rx = x * c + y * sn, ry = -x * sn + y * c; return [rx / k + lonm, -ry + latm]; };
  return { fwd, inv, raw, params: { lonm, latm, k, deg, scale, cx, cy } };
}

// ── one map ────────────────────────────────────────────────────────
const MIN_SPACE = 1.65; // board units between cities
const labelBox = (c) => { const w = (0.2 * c.name.length + 0.3) * (1 + Math.max(0, -c.z) * 0.025); return [c.x - w / 2, c.z + 0.26, c.x + w / 2, c.z + 0.74]; }; /* the far rows read bigger: the camera leans */
const dotBox = (c) => [c.x - 0.32, c.z - 0.32, c.x + 0.32, c.z + 0.32];
const boxHit = (a, b) => a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
/* a small seeded hash (a route's grey pick, the ticket order) */
const h32 = (s) => { let h = 2166136261; for (const ch of s) h = Math.imul(h ^ ch.charCodeAt(0), 16777619); return h >>> 0; };

export function makeMap(m, places, rings, ranges, picked = []) {
  const cand = m.picks ? m.picks.map(([name, gname, st]) => {
    const p = picked.find((q) => q.name === gname && q.cc === `US-${st}`);
    if (!p) throw new Error(`${m.key}: ${gname} (${st}) is not in data/places-picked.tsv: run tools/gen-maps.mjs --extract-picks`);
    return { ...p, name };
  }) : places.filter((p) => inMap(m, p)).sort((a, b) => b.pop - a.pop || a.name.localeCompare(b.name));
  const proj0 = projection(m);
  const proj = m.fitBox ? proj0 : projection(m, cand.slice(0, m.fitN || Math.max(m.n * 3, 60)).map((p) => proj0.raw(p.lon, p.lat)));
  let cities = [];
  const dropped = [];
  for (const p of cand) {
    if (cities.length >= m.n) break;
    if (!/^[A-Za-z .'-]+$/.test(p.name) || p.name.length > (m.maxName || 11)) { dropped.push(p.name); continue; }
    const [x, z] = proj.fwd(p.lon, p.lat);
    if (Math.abs(x) > BOARD_W / 2 - 1.0 || z < -BOARD_D / 2 + 0.7 || z > BOARD_D / 2 - 1.2) { dropped.push(p.name); continue; }
    const c = { name: p.name, x: +x.toFixed(2), z: +z.toFixed(2), lon: p.lon, lat: p.lat, pop: p.pop };
    if (cities.some((o) => o.name === c.name || Math.hypot(o.x - c.x, o.z - c.z) < (m.minSpace || MIN_SPACE))) { dropped.push(p.name); continue; }
    const lb = labelBox(c);
    if (Math.abs(lb[0]) > BOARD_W / 2 - 0.3 || Math.abs(lb[2]) > BOARD_W / 2 - 0.3) { dropped.push(p.name); continue; }
    if (cities.some((o) => boxHit(lb, labelBox(o)) || boxHit(lb, dotBox(o)) || boxHit(labelBox(o), dotBox(c)))) { dropped.push(p.name); continue; }
    cities.push(c);
  }
  /* a picked map's cities go in population order too (the doubles below rank by it) */
  if (m.picks) cities = cities.sort((a, b) => b.pop - a.pop || a.name.localeCompare(b.name));
  const n = cities.length;
  const P = cities.map((c) => [c.x, c.z]);
  const dEdges = new Map();
  if (m.corridors) {
    const at = (nm) => { const k = cities.findIndex((c) => c.name === nm); if (k < 0) throw new Error(`${m.key}: corridor city ${nm} is not on the map (dropped: ${dropped.join(', ')})`); return k; };
    for (const [x, y] of m.corridors) { const a = at(x), b = at(y); dEdges.set(a < b ? `${a}-${b}` : `${b}-${a}`, [Math.min(a, b), Math.max(a, b)]); }
  } else for (const t of delaunay(P)) for (const [a, b] of [[t[0], t[1]], [t[1], t[2]], [t[2], t[0]]]) dEdges.set(a < b ? `${a}-${b}` : `${b}-${a}`, [Math.min(a, b), Math.max(a, b)]);
  const len = ([a, b]) => Math.hypot(P[a][0] - P[b][0], P[a][1] - P[b][1]);
  const sample = ([a, b], f) => {
    let k = 0;
    for (let i = 1; i < 12; i++) { const t = i / 12; if (f(...proj.inv(P[a][0] + (P[b][0] - P[a][0]) * t, P[a][1] + (P[b][1] - P[a][1]) * t))) k++; }
    return k / 11;
  };
  /* a picked map's corridors all run on land (the coast line hugs the shore its straight line cuts across) */
  const all = [...dEdges.values()].map((e) => ({ a: e[0], b: e[1], d: len(e), sea: !m.corridors && sample(e, (lon, lat) => !onLand(rings, lon, lat)) > 0.5,
    hill: sample(e, (lon, lat) => onLand(ranges, lon, lat)) }));
  const gabriel = (e) => {
    const mx = (P[e.a][0] + P[e.b][0]) / 2, mz = (P[e.a][1] + P[e.b][1]) / 2, r = e.d / 2;
    return !P.some((p, k) => k !== e.a && k !== e.b && Math.hypot(p[0] - mx, p[1] - mz) < r - 1e-6);
  };
  const landLens = all.filter((e) => !e.sea && (m.corridors || gabriel(e))).map((e) => e.d).sort((x, y) => x - y);
  const median = landLens.length ? landLens[Math.floor(landLens.length / 2)] : 2.5;
  /* a picked map keeps every corridor it names */
  let keep = m.corridors ? all.slice() : all.filter((e) => gabriel(e) && e.d <= (e.sea ? 1.6 : 2.1) * median);
  const deg = () => { const d = Array(n).fill(0); for (const e of keep) d[e.a]++, d[e.b]++; return d; };
  const comps = () => {
    const id = Array(n).fill(-1);
    let k = 0;
    for (let s = 0; s < n; s++) {
      if (id[s] >= 0) continue;
      const q = [s];
      id[s] = k;
      while (q.length) { const u = q.pop(); for (const e of keep) { const v = e.a === u ? e.b : e.b === u ? e.a : -1; if (v >= 0 && id[v] < 0) id[v] = k, q.push(v); } }
      k++;
    }
    return { id, k };
  };
  const crossesKept = (e) => keep.some((o) => o.a !== e.a && o.a !== e.b && o.b !== e.a && o.b !== e.b && segCross(P[e.a], P[e.b], P[o.a], P[o.b]));
  const spare = all.filter((e) => !keep.includes(e)).sort((x, y) => (x.sea - y.sea) || x.d - y.d);
  for (const e of spare) { const d = deg(); if ((d[e.a] < 2 || d[e.b] < 2) && d[e.a] < 6 && d[e.b] < 6 && !crossesKept(e)) keep.push(e); }
  for (let guard = 0; guard < 60; guard++) {
    const { id, k } = comps();
    if (k <= 1) break;
    const e = spare.filter((x) => !keep.includes(x) && id[x.a] !== id[x.b] && !crossesKept(x)).sort((x, y) => x.d - y.d)[0];
    if (!e) break;
    keep.push(e);
  }
  for (let guard = 0; guard < 100; guard++) {
    const d = deg(), over = d.findIndex((v) => v > 6);
    if (over < 0) break;
    const mine = keep.filter((e) => e.a === over || e.b === over).sort((x, y) => y.d - x.d);
    let cut = false;
    for (const e of mine) {
      if (d[e.a] <= 2 || d[e.b] <= 2) continue;
      keep = keep.filter((x) => x !== e);
      if (comps().k === 1) { cut = true; break; }
      keep.push(e);
    }
    if (!cut) break;
  }
  // lengths in cars
  const unit = median / 2.9;
  const cars = (d) => { const r = d / unit; return r >= 7.2 ? 8 : Math.max(1, Math.min(6, Math.round(r))); };
  const routes = keep.map((e) => {
    const L = cars(e.d);
    return { a: e.a, b: e.b, len: L, kind: e.sea ? 2 : e.hill > 0.45 ? 1 : 0, hill: e.hill, engines: e.sea ? (L >= 4 ? 2 : 1) : 0, colour: 0, twin: -1, d: e.d };
  });
  /* at most a quarter of the routes are tunnels: the ones deepest in the mountains */
  const tun = routes.filter((r) => r.kind === 1).sort((x, y) => y.hill - x.hill || x.a - y.a || x.b - y.b);
  for (const r of tun.slice(Math.floor(routes.length / 4))) r.kind = 0;
  routes.sort((x, y) => x.a - y.a || x.b - y.b);
  // doubles: the land routes of 4 cars or fewer between the biggest cities
  const rank = cities.map((c, i) => i); /* cities are in population order */
  const want = Math.round(routes.length / 9);
  const dbl = routes.map((r, i) => ({ r, i, k: Math.max(rank[r.a], rank[r.b]) })).filter((x) => x.r.kind !== 2 && x.r.len <= 4).sort((x, y) => x.k - y.k || x.i - y.i).slice(0, want);
  for (const { r } of dbl) { const t = { ...r }; routes.push(t); }
  routes.sort((x, y) => x.a - y.a || x.b - y.b);
  for (let i = 0; i + 1 < routes.length; i++) if (routes[i].a === routes[i + 1].a && routes[i].b === routes[i + 1].b) routes[i].twin = i + 1, routes[i + 1].twin = i;
  // colours: grey for ferries and about a fifth of the rest; the others balanced by cars
  const used = Array(NCOLOUR + 1).fill(0);
  const order = routes.map((r, i) => i).sort((x, y) => routes[y].len - routes[x].len || x - y);
  for (const i of order) {
    const r = routes[i];
    if (r.kind === 2) continue;
    const name = `${m.key}:${cities[r.a].name}:${cities[r.b].name}:${r.twin >= 0 && r.twin < i ? 2 : 1}`;
    if (r.twin < 0 && h32(name) % 5 === 0) continue;
    let best = 0, bs = 1e9;
    for (let c = 1; c <= NCOLOUR; c++) {
      if (r.twin >= 0 && routes[r.twin].colour === c) continue;
      let s = used[c];
      for (const o of routes) if (o !== r && o.colour === c && (o.a === r.a || o.b === r.a || o.a === r.b || o.b === r.b)) s += 4;
      if (s < bs) bs = s, best = c;
    }
    r.colour = best;
    used[best] += r.len;
  }
  // shortest routes between every pair, in cars
  const INF = 1e9, D = Array.from({ length: n }, (_, i) => Array.from({ length: n }, (_, j) => (i === j ? 0 : INF)));
  for (const r of routes) D[r.a][r.b] = D[r.b][r.a] = Math.min(D[r.a][r.b], r.len);
  for (let k = 0; k < n; k++) for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) if (D[i][k] + D[k][j] < D[i][j]) D[i][j] = D[i][k] + D[k][j];
  // tickets
  const pairs = [];
  for (let i = 0; i < n; i++) for (let j = i + 1; j < n; j++) pairs.push({ a: i, b: j, v: D[i][j], h: h32(`${m.key}:${cities[i].name}:${cities[j].name}`) });
  const diam = Math.max(...pairs.map((p) => p.v));
  const longs = [], taken = new Set();
  for (const p of pairs.filter((p) => p.v >= Math.max(14, Math.round(diam * 0.62))).sort((x, y) => y.v - x.v || x.h - y.h)) {
    if (longs.length >= 6) break;
    if (taken.has(p.a) || taken.has(p.b)) continue;
    taken.add(p.a), taken.add(p.b);
    longs.push(p);
  }
  const bins = [[5, 6], [7, 8], [9, 10], [11, 13]], per = 9, uses = Array(n).fill(0), tickets = [];
  for (const [lo, hi] of bins) {
    let got = 0;
    for (const p of pairs.filter((p) => p.v >= lo && p.v <= hi).sort((x, y) => x.h - y.h)) {
      if (got >= per) break;
      if (uses[p.a] >= 3 || uses[p.b] >= 3) continue;
      uses[p.a]++, uses[p.b]++;
      tickets.push(p);
      got++;
    }
  }
  tickets.sort((x, y) => x.v - y.v || x.a - y.a || x.b - y.b);
  const total = routes.reduce((s, r, i) => s + (r.twin >= 0 && r.twin < i ? 0 : r.len), 0);
  const trains = Math.max(30, Math.min(45, Math.round(total * 0.17)));
  return {
    key: m.key, title: m.title, proj: proj.params, trains, ...(m.picks ? { dropped } : {}),
    cities: cities.map((c) => ({ name: c.name, x: c.x, z: c.z, lon: c.lon, lat: c.lat, pop: c.pop })),
    routes: routes.map((r) => ({ a: r.a, b: r.b, len: r.len, colour: r.colour, kind: r.kind, engines: r.engines, twin: r.twin })),
    tickets: tickets.map((t) => ({ a: t.a, b: t.b, value: t.v, long: 0 })).concat(longs.map((t) => ({ a: t.a, b: t.b, value: t.v, long: 1 }))),
  };
}

export function checkMap(m) {
  const out = [];
  const n = m.cities.length;
  if (n < 28 || n > MAX_CITY) out.push(`${m.key}: ${n} cities (28..${MAX_CITY})`);
  if (m.routes.length > MAX_ROUTE) out.push(`${m.key}: ${m.routes.length} routes (${MAX_ROUTE} at most)`);
  const deg = Array(n).fill(0), nb = m.cities.map(() => []);
  m.routes.forEach((r, i) => {
    if (r.twin >= 0 && r.twin < i) return;
    deg[r.a]++, deg[r.b]++, nb[r.a].push(r.b), nb[r.b].push(r.a);
    if (r.len < 1 || r.len > 8 || r.len === 7) out.push(`${m.key}: a route of ${r.len} cars`);
    if (r.kind === 2 && (r.colour !== 0 || r.engines < 1)) out.push(`${m.key}: a ferry with a colour or no engines`);
  });
  m.routes.forEach((r, i) => {
    if (r.twin >= 0 && (m.routes[r.twin].twin !== i || m.routes[r.twin].colour === r.colour)) out.push(`${m.key}: ${m.cities[r.a].name}-${m.cities[r.b].name} double is not two colours`);
  });
  deg.forEach((d, i) => { if (d < 2 || d > 6) out.push(`${m.key}: ${m.cities[i].name} has ${d} routes (2..6)`); });
  const seen = new Set([0]), q = [0];
  while (q.length) for (const j of nb[q.pop()]) if (!seen.has(j)) seen.add(j), q.push(j);
  if (seen.size !== n) out.push(`${m.key}: only ${seen.size} of ${n} cities reachable`);
  const P = (k) => [m.cities[k].x, m.cities[k].z];
  for (let i = 0; i < m.routes.length; i++)
    for (let j = i + 1; j < m.routes.length; j++) {
      const a = m.routes[i], b = m.routes[j];
      if (a.a === b.a || a.a === b.b || a.b === b.a || a.b === b.b) continue;
      if (segCross(P(a.a), P(a.b), P(b.a), P(b.b))) out.push(`${m.key}: ${m.cities[a.a].name}-${m.cities[a.b].name} crosses ${m.cities[b.a].name}-${m.cities[b.b].name}`);
    }
  /* no route runs past another city's dot (a player would read it as stopping there) */
  m.routes.forEach((r) => {
    const A = m.cities[r.a], B = m.cities[r.b], dx = B.x - A.x, dz = B.z - A.z;
    m.cities.forEach((C, k) => {
      if (k === r.a || k === r.b) return;
      const t = Math.max(0, Math.min(1, ((C.x - A.x) * dx + (C.z - A.z) * dz) / (dx * dx + dz * dz)));
      if (Math.hypot(A.x + dx * t - C.x, A.z + dz * t - C.z) < 0.9) out.push(`${m.key}: ${A.name}-${B.name} runs past ${C.name}`);
    });
  });
  for (let i = 0; i < n; i++)
    for (let j = i + 1; j < n; j++) if (boxHit(labelBox(m.cities[i]), labelBox(m.cities[j]))) out.push(`${m.key}: labels of ${m.cities[i].name} and ${m.cities[j].name} overlap`);
  const nl = m.tickets.filter((t) => t.long).length, nn = m.tickets.length - nl;
  if (nl !== 6 || nn < 30 || m.tickets.length > MAX_TICKET) out.push(`${m.key}: ${nn} tickets and ${nl} long ones (30+ and 6)`);
  return out;
}

function header(maps) {
  const L = [];
  const q = (s) => `"${s.replace(/"/g, '')}"`;
  L.push("/* Lampline's maps, made by tools/gen-maps.mjs from GeoNames (CC BY 4.0) and Natural Earth (public domain): do not edit by hand. */");
  L.push('#ifndef LAMPLINE_MAPS_H');
  L.push('#define LAMPLINE_MAPS_H');
  L.push('#include <stdint.h>');
  L.push(`#define LL_MAX_CITY ${MAX_CITY}`);
  L.push(`#define LL_MAX_ROUTE ${MAX_ROUTE}`);
  L.push(`#define LL_MAX_TICKET ${MAX_TICKET}`);
  L.push(`#define LL_NMAPS ${maps.length}`);
  L.push('enum { LL_ROUTE_PLAIN, LL_ROUTE_TUNNEL, LL_ROUTE_FERRY };');
  L.push('typedef struct ll_city { const char *name; float x, z; } ll_city;');
  L.push('typedef struct ll_route { int8_t a, b, len, colour, kind, engines; int16_t twin; } ll_route; /* colour 0 grey, 1..8 */');
  L.push('typedef struct ll_ticket { int8_t a, b, value, is_long; } ll_ticket;');
  L.push('typedef struct ll_map { const char *key, *title; int ncity, nroute, nticket, trains; ll_city city[LL_MAX_CITY]; ll_route route[LL_MAX_ROUTE]; ll_ticket ticket[LL_MAX_TICKET]; } ll_map;');
  L.push('static const ll_map LL_MAPS[LL_NMAPS] = {');
  for (const m of maps) {
    L.push(`  { ${q(m.key)}, ${q(m.title)}, ${m.cities.length}, ${m.routes.length}, ${m.tickets.length}, ${m.trains},`);
    L.push('    {');
    for (const c of m.cities) L.push(`      { ${q(c.name)}, ${c.x.toFixed(2)}f, ${c.z.toFixed(2)}f },`);
    L.push('    },');
    L.push('    {');
    for (const r of m.routes) L.push(`      { ${r.a}, ${r.b}, ${r.len}, ${r.colour}, ${r.kind}, ${r.engines}, ${r.twin} },`);
    L.push('    },');
    L.push('    { ' + m.tickets.map((t) => `{ ${t.a}, ${t.b}, ${t.value}, ${t.long} }`).join(', ') + ' } },');
  }
  L.push('};');
  L.push('#endif');
  return L.join('\n') + '\n';
}

const PLACES = join(GAME, 'data', 'places.tsv');
/* GeoNames rewrites its dump every day, so the extract reads whatever cities15000.zip was fetched (out/geonames-cache,
 * fetched when missing) and names its sha256 in places.tsv's header; places.tsv is committed, so the maps do not move */
function loadPlacesDump() {
  const dir = join(ROOT, 'out', 'geonames-cache'), zip = join(dir, 'cities15000.zip');
  if (!existsSync(zip)) { mkdirSync(dir, { recursive: true }); execFileSync('curl', ['-sfL', '-o', zip, 'https://download.geonames.org/export/dump/cities15000.zip']); }
  const sha = createHash('sha256').update(readFileSync(zip)).digest('hex');
  const txt = execFileSync('unzip', ['-p', zip, 'cities15000.txt'], { maxBuffer: 1 << 28 }).toString('utf8');
  const rows = [];
  for (const line of txt.split('\n')) {
    const f = line.split('\t');
    if (f.length < 15) continue;
    rows.push({ name: f[2], lat: +f[4], lon: +f[5], fcode: f[7], cc: f[8], pop: +f[14] });
  }
  return { rows, sha };
}
function extract() {
  const { rows: dump, sha } = loadPlacesDump();
  const keepCodes = new Set(['PPL', 'PPLA', 'PPLA2', 'PPLA3', 'PPLC', 'PPLG']);
  const rows = [];
  for (const p of dump) {
    if (!keepCodes.has(p.fcode) || p.pop < 30000) continue;
    if (!MAPS.some((m) => !m.picks && inMap(m, p))) continue;
    if (!/^[A-Za-z .'-]+$/.test(p.name) || p.name.length > 11) continue;
    rows.push([p.name, p.lat.toFixed(4), p.lon.toFixed(4), p.cc, p.pop]);
  }
  rows.sort((a, b) => b[4] - a[4] || a[0].localeCompare(b[0]));
  mkdirSync(dirname(PLACES), { recursive: true });
  writeFileSync(PLACES, '# name\tlat\tlon\tcountry\tpopulation: from GeoNames cities15000 (CC BY 4.0, geonames.org), towns and cities in the maps\' boxes; cities15000.zip sha256 ' + sha + '\n' +
    rows.map((r) => r.join('\t')).join('\n') + '\n');
  console.log(`wrote ${rows.length} places`);
}
/* a picked map's towns can be small (a desert junction of a few thousand people), so they come from GeoNames
 * cities1000, by name and state: data/places-picked.tsv, committed like places.tsv */
const PICKED = join(GAME, 'data', 'places-picked.tsv');
function extractPicks() {
  const dir = join(ROOT, 'out', 'geonames-cache'), zip = join(dir, 'cities1000.zip');
  if (!existsSync(zip)) { mkdirSync(dir, { recursive: true }); execFileSync('curl', ['-sfL', '-o', zip, 'https://download.geonames.org/export/dump/cities1000.zip']); }
  const sha = createHash('sha256').update(readFileSync(zip)).digest('hex');
  const txt = execFileSync('unzip', ['-p', zip, 'cities1000.txt'], { maxBuffer: 1 << 28 }).toString('utf8');
  const best = new Map();
  for (const line of txt.split('\n')) {
    const f = line.split('\t');
    if (f.length < 15 || f[8] !== 'US' || !/^PPL/.test(f[7])) continue;
    const key = `${f[2]}|${f[10]}`, pop = +f[14];
    if (!best.has(key) || best.get(key).pop < pop) best.set(key, { name: f[2], st: f[10], lat: +f[4], lon: +f[5], pop });
  }
  const rows = [];
  for (const m of MAPS.filter((x) => x.picks))
    for (const [, gname, st] of m.picks) {
      const p = best.get(`${gname}|${st}`);
      if (!p) throw new Error(`${m.key}: no ${gname} in ${st} in cities1000`);
      if (!rows.some((r) => r[0] === gname && r[3] === `US-${st}`)) rows.push([gname, p.lat.toFixed(4), p.lon.toFixed(4), `US-${st}`, p.pop]);
    }
  writeFileSync(PICKED, '# name\tlat\tlon\tcountry-state\tpopulation: from GeoNames cities1000 (CC BY 4.0, geonames.org), the towns the picked maps name; cities1000.zip sha256 ' + sha + '\n' +
    rows.map((r) => r.join('\t')).join('\n') + '\n');
  console.log(`wrote ${rows.length} picked places`);
}
const readPlaces = (file) => readFileSync(file, 'utf8').split('\n').filter((l) => l && !l.startsWith('#')).map((l) => { const [name, lat, lon, cc, pop] = l.split('\t'); return { name, lat: +lat, lon: +lon, cc, pop: +pop }; });
export function buildAll() {
  const places = readPlaces(PLACES), picked = readPlaces(PICKED);
  const land = landRings(loadData('land50'));
  const ranges = landRings(loadData('regions50'), (f) => /Range\/mtn/.test(f.properties.FEATURECLA || f.properties.featurecla || ''));
  return MAPS.map((m) => makeMap(m, places, land, ranges, picked));
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const arg = process.argv[2];
  if (arg === '--extract') { extract(); process.exit(0); }
  if (arg === '--extract-picks') { extractPicks(); process.exit(0); }
  const HDR = join(GAME, 'src', 'lampline_maps.h'), JSONF = join(GAME, 'data', 'maps.json');
  if (arg === '--control') { /* the first map with one route moved to cross another must fail the check */
    const maps = buildAll();
    const m = maps[0];
    const r = m.routes.find((x) => x.twin < 0);
    const far = m.cities.map((c, i) => i).sort((i, j) => Math.hypot(m.cities[j].x - m.cities[r.a].x, m.cities[j].z - m.cities[r.a].z) - Math.hypot(m.cities[i].x - m.cities[r.a].x, m.cities[i].z - m.cities[r.a].z))[0];
    r.b = far;
    const p = checkMap(m);
    if (!p.length) { console.log('control NOT caught: a route across the map passed'); process.exit(1); }
    console.log(`control caught: ${p[0]}`);
    /* and a picked map with a route laid straight past a third city's dot must fail too */
    const sw = maps.find((x) => x.key === 'southwest');
    const r2 = sw.routes.find((x) => x.twin < 0 && x.len >= 4), mid = sw.cities.findIndex((c, k) => k !== r2.a && k !== r2.b);
    const c = sw.cities[mid], A = sw.cities[r2.a], B = sw.cities[r2.b];
    sw.cities[mid] = { ...c, x: (A.x + B.x) / 2 + 0.3, z: (A.z + B.z) / 2 };
    const p2 = checkMap(sw).filter((x) => /runs past/.test(x));
    if (!p2.length) { console.log('control NOT caught: a route past a city passed'); process.exit(1); }
    console.log(`control caught: ${p2[0]}`);
    process.exit(0);
  }
  const maps = buildAll();
  const problems = maps.flatMap(checkMap);
  const h = header(maps), j = JSON.stringify(maps, null, 1) + '\n';
  if (arg === '--check') {
    if (problems.length) { console.error(problems.join('\n')); process.exit(1); }
    let ok = true;
    try { ok = readFileSync(HDR, 'utf8') === h && readFileSync(JSONF, 'utf8') === j; } catch { ok = false; }
    if (!ok) { console.error('map files differ from what the data makes: run tools/gen-maps.mjs'); process.exit(1); }
    console.log(`maps ok: ${maps.map((m) => `${m.key} ${m.cities.length}`).join(', ')}`);
    process.exit(0);
  }
  for (const m of maps) {
    const kinds = [0, 1, 2].map((k) => m.routes.filter((r) => r.kind === k).length);
    const cars = m.routes.reduce((s, r) => s + r.len, 0);
    const lens = [1, 2, 3, 4, 5, 6, 8].map((L) => m.routes.filter((r) => r.len === L).length).join('/');
    console.log(`${m.key.padEnd(9)} ${m.cities.length} cities, ${m.routes.length} routes (${kinds[1]} tunnels, ${kinds[2]} ferries, ${m.routes.filter((r) => r.twin >= 0).length / 2} doubles), lengths ${lens}, ${cars} cars, trains ${m.trains}, tickets ${m.tickets.length} (long ${m.tickets.filter((t) => t.long).map((t) => t.value).join(',')})`);
  }
  if (problems.length) { console.error(problems.join('\n')); process.exit(1); }
  mkdirSync(dirname(JSONF), { recursive: true });
  writeFileSync(HDR, h);
  writeFileSync(JSONF, j);
}
