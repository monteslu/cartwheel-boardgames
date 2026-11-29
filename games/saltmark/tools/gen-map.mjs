#!/usr/bin/env node
// Saltmark's board: real trading towns of the North Sea and the Baltic at their real places, joined by trade routes
// of our own choosing, never another game's board. Writes data/map.json (tools/make-textures.mjs paints the board
// from it) and src/map_data.h (the rules and the table read it).
//
//   node games/saltmark/tools/gen-map.mjs            write both files
//   node games/saltmark/tools/gen-map.mjs --check    the committed files are what this makes, and the layout rules hold
//   node games/saltmark/tools/gen-map.mjs --control  the layout check must catch a route laid across another
//
// The rules:
//   1. Towns stand where they are: longitude scaled by the cosine of the map's middle latitude, north up, the box
//      scaled to fill the board (x -11..11, z -6.2..6.2 world units).
//   2. A route's trading posts sit evenly between its two towns' markers. A route too short for its posts bows into
//      a gentle arc (to the side with more room) until the posts stand POST_GAP apart.
//   3. Each town's row of office squares (and its ability badge) and its name go where they hit nothing: every
//      candidate place is scored against the posts, the route lines, the markers, the rows and names already
//      placed and the board's edge, the most crowded towns first.
//   4. Check: no two routes cross, no post touches another post or a marker, every town has at least two routes, the
//      network is one piece, no row or name overlaps anything.
//
// Positions are public facts (WGS84, rounded to 0.01 degree). Coastlines: Natural Earth (public domain), through
// games/common/geo.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { segCross } from '../../common/geo/geo.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const GAME = join(HERE, '..');
const BOARD_W = 22, BOARD_D = 12.4, MARGIN_X = 0.55, MARGIN_Z = 0.5;
export const LON = [-2.4, 32.4], LAT = [50.35, 61.0];
const MARKER_R = 0.3, POST_R = 0.14, POST_GAP = 0.34, SLOT = 0.38, SLOT_GAP = 0.04;
const LABEL_H = 0.3, CHAR_W = 0.15; // a name's box at the table camera (26 px text), for the layout only

// Abilities (index): 0 actions, 1 income, 2 rank, 3 moves, 4 network.
// Office squares: the rank each needs, filled left to right.
export const TOWNS = [
  { name: 'London', lon: -0.13, lat: 51.51, slots: [1, 2, 3, 4] },
  { name: "King's Lynn", lon: 0.4, lat: 52.75, slots: [1, 2] },
  { name: 'Bruges', lon: 3.22, lat: 51.21, slots: [1, 1, 3], ability: 1 },
  { name: 'Cologne', lon: 6.96, lat: 50.94, slots: [1, 2], ability: 2 },
  { name: 'Deventer', lon: 6.16, lat: 52.25, slots: [1, 2] },
  { name: 'Bremen', lon: 8.81, lat: 53.08, slots: [1, 1, 2] },
  { name: 'Lübeck', lon: 10.69, lat: 53.87, slots: [1, 2, 3], ability: 0 },
  { name: 'Magdeburg', lon: 11.63, lat: 52.13, slots: [1, 2] },
  { name: 'Stralsund', lon: 13.09, lat: 54.31, slots: [1, 2] },
  { name: 'Stettin', lon: 14.55, lat: 53.43, slots: [1, 1] },
  { name: 'Copenhagen', lon: 12.57, lat: 55.68, slots: [1, 2, 3] },
  { name: 'Aalborg', lon: 9.92, lat: 57.05, slots: [1, 2] },
  { name: 'Oslo', lon: 10.75, lat: 59.91, slots: [1, 3] },
  { name: 'Bergen', lon: 5.32, lat: 60.39, slots: [1, 2, 3, 4] },
  { name: 'Danzig', lon: 18.65, lat: 54.35, slots: [1, 1, 2] },
  { name: 'Thorn', lon: 18.6, lat: 53.01, slots: [1, 2] },
  { name: 'Königsberg', lon: 20.51, lat: 54.71, slots: [1, 2] },
  { name: 'Kaunas', lon: 23.9, lat: 54.9, slots: [1, 3] },
  { name: 'Kalmar', lon: 16.36, lat: 56.66, slots: [1, 2] },
  { name: 'Visby', lon: 18.29, lat: 57.64, slots: [1, 2], ability: 3 },
  { name: 'Stockholm', lon: 18.07, lat: 59.33, slots: [1, 1, 2] },
  { name: 'Turku', lon: 22.27, lat: 60.45, slots: [1, 2] },
  { name: 'Riga', lon: 24.11, lat: 56.95, slots: [1, 2], ability: 4 },
  { name: 'Reval', lon: 24.75, lat: 59.44, slots: [1, 2, 3] },
  { name: 'Dorpat', lon: 26.72, lat: 58.38, slots: [1, 2] },
  { name: 'Novgorod', lon: 31.27, lat: 58.52, slots: [1, 2, 3, 4] },
];
// Routes: two towns and the trading posts on the way.
export const ROUTES = [
  ['London', 'Bruges', 3], ['London', "King's Lynn", 2], ["King's Lynn", 'Bergen', 4], ["King's Lynn", 'Bremen', 3],
  ['Bruges', 'Cologne', 3], ['Bruges', 'Deventer', 3], ['Cologne', 'Deventer', 2], ['Cologne', 'Magdeburg', 4],
  ['Deventer', 'Bremen', 3], ['Bremen', 'Lübeck', 2], ['Bremen', 'Magdeburg', 3], ['Lübeck', 'Magdeburg', 3],
  ['Lübeck', 'Stralsund', 2], ['Lübeck', 'Aalborg', 3], ['Magdeburg', 'Stettin', 3],
  ['Stralsund', 'Stettin', 2], ['Stralsund', 'Copenhagen', 2], ['Stettin', 'Danzig', 3], ['Stettin', 'Thorn', 3],
  ['Danzig', 'Thorn', 2], ['Danzig', 'Königsberg', 2], ['Thorn', 'Kaunas', 3], ['Königsberg', 'Kaunas', 2],
  ['Königsberg', 'Riga', 3], ['Kaunas', 'Riga', 3], ['Danzig', 'Visby', 3], ['Copenhagen', 'Kalmar', 3],
  ['Kalmar', 'Visby', 2], ['Kalmar', 'Stockholm', 3], ['Visby', 'Stockholm', 2], ['Visby', 'Riga', 3],
  ['Stockholm', 'Turku', 3], ['Turku', 'Reval', 2], ['Riga', 'Reval', 3], ['Riga', 'Dorpat', 3],
  ['Reval', 'Dorpat', 2], ['Dorpat', 'Novgorod', 2], ['Reval', 'Novgorod', 4], ['Copenhagen', 'Aalborg', 2],
  ['Aalborg', 'Oslo', 3], ['Bergen', 'Oslo', 3], ['Bergen', 'Aalborg', 3], ['Oslo', 'Stockholm', 4],
];
export const ABILITY_KEYS = ['actions', 'income', 'rank', 'moves', 'network'];

// ── projection ─────────────────────────────────────────────────────
const LAT_MID = (LAT[0] + LAT[1]) / 2, KX = Math.cos((LAT_MID * Math.PI) / 180);
const PW = (LON[1] - LON[0]) * KX, PH = LAT[1] - LAT[0];
const SCALE = Math.min((BOARD_W - 2 * MARGIN_X) / PW, (BOARD_D - 2 * MARGIN_Z) / PH);
export const PROJ = { lon0: LON[0], lat1: LAT[1], kx: KX, scale: SCALE, ox: -PW * SCALE / 2, oz: -PH * SCALE / 2 };
export const project = (lon, lat) => [PROJ.ox + (lon - LON[0]) * KX * SCALE, PROJ.oz + (LAT[1] - lat) * SCALE];

const r3 = (v) => Math.round(v * 1000) / 1000;
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
function segDist(p, a, b) {
  const dx = b[0] - a[0], dz = b[1] - a[1], t = Math.max(0, Math.min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dz) / (dx * dx + dz * dz || 1)));
  return Math.hypot(p[0] - a[0] - dx * t, p[1] - a[1] - dz * t);
}
// distance from a point to a box [x0, z0, x1, z1] (0 inside)
const boxDist = (p, b) => Math.hypot(Math.max(b[0] - p[0], 0, p[0] - b[2]), Math.max(b[1] - p[1], 0, p[1] - b[3]));
const boxOverlap = (a, b, pad = 0) => a[0] < b[2] + pad && b[0] < a[2] + pad && a[1] < b[3] + pad && b[1] < a[3] + pad;
// a segment's distance to a box, sampled
function segBoxDist(a, b, box) {
  let d = Infinity;
  for (let i = 0; i <= 16; i++) { const t = i / 16; d = Math.min(d, boxDist([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t], box)); }
  return d;
}

export function build({ control = false } = {}) {
  const towns = TOWNS.map((t) => ({ ...t, ability: t.ability ?? -1, at: project(t.lon, t.lat) }));
  const idx = new Map(towns.map((t, i) => [t.name, i]));
  const routes = ROUTES.map(([a, b, n]) => {
    if (!idx.has(a) || !idx.has(b)) throw new Error(`route ${a}-${b}: unknown town`);
    return { a: idx.get(a), b: idx.get(b), n };
  });
  if (control) routes.push({ a: idx.get('London'), b: idx.get('Visby'), n: 4 }); // runs across the whole map
  // 2. posts: on the line between the markers, or on an arc when the line is too short
  const lineSegs = []; // every route's polyline, for the layout
  const placed = []; // the posts laid so far
  for (const r of routes) {
    const A = towns[r.a].at, B = towns[r.b].at, L = dist(A, B);
    const ux = (B[0] - A[0]) / L, uz = (B[1] - A[1]) / L, nx = -uz, nz = ux;
    const pathAt = (bow, t) => { // a quadratic arc from A to B bowed by `bow` (world units) at the middle
      const mx = (A[0] + B[0]) / 2 + nx * bow * 2, mz = (A[1] + B[1]) / 2 + nz * bow * 2;
      const u = 1 - t;
      return [u * u * A[0] + 2 * u * t * mx + t * t * B[0], u * u * A[1] + 2 * u * t * mz + t * t * B[1]];
    };
    const sample = (bow) => { const pts = []; for (let i = 0; i <= 200; i++) pts.push(pathAt(bow, i / 200)); return pts; };
    const postsOn = (pts) => {
      const acc = [0];
      for (let i = 1; i < pts.length; i++) acc.push(acc[i - 1] + dist(pts[i - 1], pts[i]));
      const s0 = MARKER_R + POST_R + 0.04, s1 = acc[acc.length - 1] - s0, step = (s1 - s0) / r.n;
      const out = [];
      for (let k = 0; k < r.n; k++) {
        const s = s0 + step * (k + 0.5);
        let i = 1;
        while (i < acc.length - 1 && acc[i] < s) i++;
        const f = (s - acc[i - 1]) / (acc[i] - acc[i - 1] || 1);
        out.push([pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * f, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * f]);
      }
      return { out, step };
    };
    let bow = 0, pts = sample(0), p = postsOn(pts);
    if (p.step < POST_GAP) {
      // which side has more room: the side away from the other towns' middle of mass nearby
      let sx = 0, sz = 0;
      for (const t of towns) { const d = dist(t.at, [(A[0] + B[0]) / 2, (A[1] + B[1]) / 2]); if (d < 3 && t !== towns[r.a] && t !== towns[r.b]) sx += (t.at[0] - (A[0] + B[0]) / 2) / (d + 0.1), sz += (t.at[1] - (A[1] + B[1]) / 2) / (d + 0.1); }
      const side = sx * nx + sz * nz > 0 ? -1 : 1;
      while (p.step < POST_GAP && Math.abs(bow) < L) { bow += side * 0.02; pts = sample(bow); p = postsOn(pts); }
    }
    // a post touching one of a route laid before (two routes leaving a town close together): bow this one away, a
    // little more each try, to whichever side clears first
    const clash = (out) => placed.some((q) => out.some((o) => dist(o, q) < 2 * POST_R + 0.05));
    if (clash(p.out)) {
      for (let k = 1; k <= 25; k++) {
        const b1 = bow + 0.02 * k, b2 = bow - 0.02 * k, p1 = postsOn(sample(b1)), p2 = postsOn(sample(b2));
        if (!clash(p1.out) && p1.step >= POST_GAP - 0.01) { bow = b1; pts = sample(b1); p = p1; break; }
        if (!clash(p2.out) && p2.step >= POST_GAP - 0.01) { bow = b2; pts = sample(b2); p = p2; break; }
      }
    }
    placed.push(...p.out);
    r.bow = r3(bow);
    r.posts = p.out.map(([x, z]) => [r3(x), r3(z)]);
    r.poly = pts.filter((_, i) => i % 10 === 0).map(([x, z]) => [r3(x), r3(z)]);
    lineSegs.push(r.poly);
  }
  // 3. rows and names, the most crowded towns first
  const fixedPoints = []; // [x, z, radius]
  for (const t of towns) fixedPoints.push([t.at[0], t.at[1], MARKER_R]);
  for (const r of routes) for (const p of r.posts) fixedPoints.push([p[0], p[1], POST_R]);
  const placedBoxes = [];
  const crowd = (t) => towns.reduce((s, o) => s + (o === t ? 0 : 1 / (dist(o.at, t.at) + 0.2)), 0);
  const order = towns.map((t, i) => i).sort((i, j) => crowd(towns[j]) - crowd(towns[i]));
  const half = [BOARD_W / 2 - 0.38, BOARD_D / 2 - 0.38]; // inside the painted frame
  const score = (box, self, lineW = 3) => {
    let pen = 0;
    if (box[0] < -half[0] || box[2] > half[0] || box[1] < -half[1] || box[3] > half[1]) pen += 100;
    for (const [x, z, rr] of fixedPoints) { const d = boxDist([x, z], box) - rr; if (d < 0.08) pen += 10 + (0.08 - d) * 40; }
    for (const pl of lineSegs) {
      let d = Infinity;
      for (let i = 1; i < pl.length; i++) d = Math.min(d, segBoxDist(pl[i - 1], pl[i], box));
      if (d < 0.05) pen += lineW + (0.05 - d) * 4;
    }
    for (const b of placedBoxes) if (boxOverlap(box, b, 0.06)) pen += 50;
    // keep near its own town
    pen += 0.4 * boxDist(self, box);
    return pen;
  };
  // each town's row and name together: the best few rows, each with the best name beside it
  for (const i of order) {
    const t = towns[i], [cx, cz] = t.at;
    const n = t.slots.length + (t.ability >= 0 ? 1 : 0), w = n * SLOT + (n - 1) * SLOT_GAP, h = SLOT;
    const off = MARKER_R + 0.1;
    const rows = [];
    for (let a = 0; a < 16; a++) {
      const ang = (a / 16) * Math.PI * 2, dx = Math.cos(ang), dz = Math.sin(ang);
      // the row's box placed so its nearest side sits `off` from the centre in that direction
      for (const extra of [0, 0.12, 0.25, 0.4, 0.55, 0.7]) {
        const rx = cx + dx * (off + extra + w / 2 * Math.abs(dx)), rz = cz + dz * (off + extra + h / 2 * Math.abs(dz));
        const box = [rx - w / 2, rz - h / 2, rx + w / 2, rz + h / 2];
        const nearer = towns.some((o) => o !== t && boxDist(o.at, box) < boxDist(t.at, box) + 0.05); /* read as a neighbour's */
        rows.push({ s: score(box, t.at) + extra * 2 + a * 1e-4 + (nearer ? 30 : 0), box, rx, rz });
      }
    }
    rows.sort((p, q) => p.s - q.s);
    const lw = t.name.length * CHAR_W + 0.1, lh = LABEL_H;
    let best = null;
    for (const row of rows.slice(0, 12)) {
      placedBoxes.push(row.box);
      for (let a = 0; a < 16; a++) {
        const ang = (a / 16) * Math.PI * 2, dx = Math.cos(ang), dz = Math.sin(ang);
        for (const extra of [0, 0.15, 0.3, 0.45, 0.6, 0.8]) {
          const o2 = MARKER_R + 0.06 + extra;
          const lx = cx + dx * (o2 + lw / 2 * Math.abs(dx)), lz = cz + dz * (o2 + lh / 2 * Math.abs(dz) + 0.05);
          const box = [lx - lw / 2, lz - lh / 2, lx + lw / 2, lz + lh / 2];
          const nearer = towns.some((o) => o !== t && dist([lx, lz], o.at) < dist([lx, lz], t.at)); /* read as a neighbour's */
          const ls = score(box, t.at, 0.8) + extra * 3 + a * 1e-4 + (dz > 0.3 ? 0 : 0.3) + (nearer ? 30 : 0); // names below their town read best
          if (!best || row.s + ls < best.s) best = { s: row.s + ls, row, ls, label: { box, lx, lz } };
        }
      }
      placedBoxes.pop();
    }
    const row = best.row;
    t.row = { x: r3(row.rx), z: r3(row.rz), w: r3(w), pen: row.s };
    placedBoxes.push(row.box);
    t.slotAt = [];
    for (let k = 0; k < n; k++) t.slotAt.push([r3(row.rx - w / 2 + SLOT / 2 + k * (SLOT + SLOT_GAP)), r3(row.rz)]);
    t.label = { x: r3(best.label.lx), z: r3(best.label.lz), pen: best.ls };
    placedBoxes.push(best.label.box);
  }
  // 4. checks
  const problems = [];
  for (let i = 0; i < routes.length; i++)
    for (let j = i + 1; j < routes.length; j++) {
      const A = routes[i].poly, B = routes[j].poly;
      if (routes[i].a === routes[j].a || routes[i].a === routes[j].b || routes[i].b === routes[j].a || routes[i].b === routes[j].b) continue;
      let crossed = false;
      for (let p = 1; p < A.length && !crossed; p++) for (let q = 1; q < B.length && !crossed; q++) if (segCross(A[p - 1], A[p], B[q - 1], B[q])) crossed = true;
      if (crossed) problems.push(`routes ${towns[routes[i].a].name}-${towns[routes[i].b].name} and ${towns[routes[j].a].name}-${towns[routes[j].b].name} cross`);
    }
  const allPosts = routes.flatMap((r, ri) => r.posts.map((p) => ({ p, ri })));
  for (let i = 0; i < allPosts.length; i++) {
    for (let j = i + 1; j < allPosts.length; j++)
      if (dist(allPosts[i].p, allPosts[j].p) < 2 * POST_R + 0.03) problems.push(`posts of routes ${allPosts[i].ri} and ${allPosts[j].ri} touch`);
    for (const t of towns) if (dist(allPosts[i].p, t.at) < MARKER_R + POST_R + 0.02) problems.push(`a post of route ${allPosts[i].ri} touches ${t.name}`);
  }
  const deg = towns.map(() => 0);
  for (const r of routes) deg[r.a]++, deg[r.b]++;
  towns.forEach((t, i) => { if (deg[i] < 2) problems.push(`${t.name} has ${deg[i]} route(s)`); });
  const seen = new Set([0]), stack = [0];
  while (stack.length) { const c = stack.pop(); for (const r of routes) for (const [x, y] of [[r.a, r.b], [r.b, r.a]]) if (x === c && !seen.has(y)) seen.add(y), stack.push(y); }
  if (seen.size !== towns.length) problems.push('the network is in pieces');
  for (const t of towns) {
    if (t.row.pen >= 10) problems.push(`${t.name}'s office row is crowded (${t.row.pen.toFixed(1)})`);
    if (t.label.pen >= 10) problems.push(`${t.name}'s name is crowded (${t.label.pen.toFixed(1)})`);
    const own = dist([t.label.x, t.label.z], t.at);
    for (const o of towns) if (o !== t && dist([t.label.x, t.label.z], o.at) < own) problems.push(`${t.name}'s name is nearer ${o.name}`);
    const rb = [t.row.x - t.row.w / 2, t.row.z - SLOT / 2, t.row.x + t.row.w / 2, t.row.z + SLOT / 2];
    for (const o of towns) if (o !== t && boxDist(o.at, rb) < boxDist(t.at, rb) + 0.05) problems.push(`${t.name}'s office row is nearer ${o.name}`);
  }
  return { towns, routes, problems };
}

function header(m) {
  const { towns, routes } = m;
  const nslot = towns.reduce((s, t) => s + t.slots.length, 0), npost = routes.reduce((s, r) => s + r.n, 0);
  const f = (v) => `${v.toFixed(3)}f`;
  const L = [];
  L.push('/* Saltmark board: GENERATED by games/saltmark/tools/gen-map.mjs (do not edit; run the script). */');
  L.push('#ifndef SM_MAP_DATA_H', '#define SM_MAP_DATA_H', '', '#include <stdint.h>', '');
  L.push(`#define SM_NTOWN ${towns.length}`, `#define SM_NROUTE ${routes.length}`, `#define SM_NPOST ${npost}`, `#define SM_NSLOT ${nslot}`, '');
  L.push('typedef struct sm_town_def {', '  const char *name;', '  float x, z;          /* the marker */', '  float label_x, label_z; /* the middle of its name */');
  L.push('  float badge_x, badge_z; /* the ability badge (ability >= 0) */', '  int8_t ability;      /* -1 none */', '  int8_t nslot, slot0; /* its office squares: sm_slot_* [slot0, slot0 + nslot) */', '} sm_town_def;');
  L.push('typedef struct sm_route_def { int8_t a, b, npost, post0; float bow; } sm_route_def;', '');
  L.push('static const sm_town_def SM_TOWNS[SM_NTOWN] = {');
  let s0 = 0;
  for (const t of towns) {
    const badge = t.ability >= 0 ? t.slotAt[t.slotAt.length - 1] : [0, 0];
    L.push(`  { ${JSON.stringify(t.name)}, ${f(t.at[0])}, ${f(t.at[1])}, ${f(t.label.x)}, ${f(t.label.z)}, ${f(badge[0])}, ${f(badge[1])}, ${t.ability}, ${t.slots.length}, ${s0} },`);
    s0 += t.slots.length;
  }
  L.push('};');
  const slots = towns.flatMap((t, ti) => t.slots.map((rk, k) => ({ rk, ti, at: t.slotAt[k] })));
  L.push(`static const int8_t SM_SLOT_RANK[SM_NSLOT] = { ${slots.map((s) => s.rk).join(', ')} };`);
  L.push(`static const int8_t SM_SLOT_TOWN[SM_NSLOT] = { ${slots.map((s) => s.ti).join(', ')} };`);
  L.push(`static const float SM_SLOT_X[SM_NSLOT] = { ${slots.map((s) => f(s.at[0])).join(', ')} };`);
  L.push(`static const float SM_SLOT_Z[SM_NSLOT] = { ${slots.map((s) => f(s.at[1])).join(', ')} };`);
  L.push('static const sm_route_def SM_ROUTES[SM_NROUTE] = {');
  let p0 = 0;
  for (const r of routes) { L.push(`  { ${r.a}, ${r.b}, ${r.n}, ${p0}, ${f(r.bow)} }, /* ${towns[r.a].name} - ${towns[r.b].name} */`); p0 += r.n; }
  L.push('};');
  const posts = routes.flatMap((r, ri) => r.posts.map((p) => ({ p, ri })));
  L.push(`static const int8_t SM_POST_ROUTE[SM_NPOST] = { ${posts.map((p) => p.ri).join(', ')} };`);
  L.push(`static const float SM_POST_X[SM_NPOST] = { ${posts.map((p) => f(p.p[0])).join(', ')} };`);
  L.push(`static const float SM_POST_Z[SM_NPOST] = { ${posts.map((p) => f(p.p[1])).join(', ')} };`);
  L.push('', '#endif', '');
  return L.join('\n');
}

function json(m) {
  return `${JSON.stringify({
    board: { w: BOARD_W, d: BOARD_D }, proj: PROJ, lon: LON, lat: LAT,
    towns: m.towns.map((t) => ({ name: t.name, lon: t.lon, lat: t.lat, x: r3(t.at[0]), z: r3(t.at[1]), slots: t.slots, ability: t.ability, slotAt: t.slotAt, row: t.row && { x: t.row.x, z: t.row.z, w: t.row.w }, label: { x: t.label.x, z: t.label.z } })),
    routes: m.routes.map((r) => ({ a: r.a, b: r.b, n: r.n, bow: r.bow, posts: r.posts, poly: r.poly })),
  }, null, 1)}\n`;
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const arg = process.argv[2];
  if (arg === '--control') {
    const m = build({ control: true });
    if (!m.problems.some((p) => /cross/.test(p))) { console.log('CONTROL a route across the map: NOT caught'); process.exit(1); }
    console.log('CONTROL a route across the map: caught');
    process.exit(0);
  }
  const m = build();
  const H = join(GAME, 'src', 'map_data.h'), J = join(GAME, 'data', 'map.json');
  if (arg === '--check') {
    let bad = m.problems.slice();
    if (readFileSync(H, 'utf8') !== header(m)) bad.push('src/map_data.h is not what gen-map.mjs makes');
    if (readFileSync(J, 'utf8') !== json(m)) bad.push('data/map.json is not what gen-map.mjs makes');
    if (bad.length) { for (const b of bad) console.log(`FAIL ${b}`); process.exit(1); }
    console.log(`ok   board: ${m.towns.length} towns, ${m.routes.length} routes, ${m.routes.reduce((s, r) => s + r.n, 0)} posts`);
    process.exit(0);
  }
  for (const p of m.problems) console.log(`WARN ${p}`);
  mkdirSync(join(GAME, 'data'), { recursive: true });
  writeFileSync(H, header(m));
  writeFileSync(J, json(m));
  console.log(`${m.towns.length} towns, ${m.routes.length} routes, ${m.routes.reduce((s, r) => s + r.n, 0)} posts, ${m.towns.reduce((s, t) => s + t.slots.length, 0)} offices; ${m.problems.length} problems`);
}
