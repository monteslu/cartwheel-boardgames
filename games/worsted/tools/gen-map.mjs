#!/usr/bin/env node
// Worsted's board: the mill towns, collieries and ironworks of the West Riding of Yorkshire at their real places, the
// real waterways between them (the Leeds and Liverpool, the Aire and Calder, the Calder and Hebble, the Rochdale, the
// Huddersfield, the Barnsley and the Dearne and Dove canals, the Don) and the railway lines of the 1830s and 1840s,
// with five outside markets at the edges. Our own layout, never another game's board. Writes data/map.json
// (tools/make-textures.mjs paints the board from it) and src/map_data.h (the rules and the table read it).
//
//   node games/worsted/tools/gen-map.mjs            write both files
//   node games/worsted/tools/gen-map.mjs --check    the committed files are what this makes, and the layout rules hold
//   node games/worsted/tools/gen-map.mjs --control  the layout check must catch a line laid across the board
//
// The rules:
//   1. Each town starts where it is: longitude scaled by the cosine of the middle latitude, north up, fitted to the
//      board. Its build spaces stand in a block round that point; blocks that would touch are pushed apart (each held
//      to its real place by a spring) until every block, with room for its name, stands clear.
//   2. Rivers are real courses (waypoints rounded to 0.01 degree), moved with the towns they pass so they still run
//      through them.
//   3. Check: no two lines cross, no line runs over a third place's block, every place has a line, the network is one
//      piece, every block stays on the board.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { segCross } from '../../common/geo/geo.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const GAME = join(HERE, '..');
export const BOARD_W = 16.4, BOARD_D = 12.4;
export const LON = [-2.42, -0.78], LAT = [53.2, 54.03];
export const SLOT = 0.62, GAP = 0.06, LABEL_H = 0.4, MARGIN = 0.3, SPREAD = [1.3, 1.15];

// industries: m mill, w works, p pottery, c colliery, i ironworks, b brewery
export const IND = ['mill', 'works', 'pottery', 'colliery', 'ironworks', 'brewery'];
// Places. kind: t a town (location cards), v a brewing village (brewery cards only), m an outside market.
// slots: each a string of the industries it allows. cards: location cards at 4, 3 and 2 players.
export const PLACES = [
  { name: 'Skipton', lon: -2.02, lat: 53.96, kind: 't', at: [-5, -5], slots: ['mb', 'm'], cards: [2, 2, 1] },
  { name: 'Keighley', lon: -1.91, lat: 53.87, kind: 't', at: [-4.1, -3], slots: ['mw', 'm'], cards: [2, 2, 1] },
  { name: 'Otley', lon: -1.69, lat: 53.9, kind: 't', at: [-1, -5], slots: ['wb', 'm'], cards: [1, 1, 1] },
  { name: 'Shipley', lon: -1.78, lat: 53.83, kind: 't', at: [-2.1, -3.1], slots: ['mw', 'c'], cards: [2, 2, 1] },
  { name: 'Bradford', lon: -1.76, lat: 53.79, kind: 't', at: [-1.9, -1.4], slots: ['m', 'mw', 'i'], cards: [3, 2, 2] },
  { name: 'Leeds', lon: -1.55, lat: 53.8, kind: 't', at: [0.9, -3], slots: ['w', 'mw', 'p', 'wb'], cards: [3, 3, 3] },
  { name: 'Halifax', lon: -1.86, lat: 53.72, kind: 't', at: [-4.5, -0.5], slots: ['m', 'mw', 'c'], cards: [3, 2, 1] },
  { name: 'Todmorden', lon: -2.1, lat: 53.71, kind: 't', at: [-7, -1.1], slots: ['mc', 'm'], cards: [2, 1, 1] },
  { name: 'Brighouse', lon: -1.78, lat: 53.7, kind: 't', at: [-2, 0.4], slots: ['mb', 'c'], cards: [2, 2, 1] },
  { name: 'Huddersfield', lon: -1.78, lat: 53.65, kind: 't', at: [-2.6, 2.3], slots: ['m', 'mw', 'b'], cards: [2, 2, 1] },
  { name: 'Dewsbury', lon: -1.63, lat: 53.69, kind: 't', at: [0.1, 0.3], slots: ['mc', 'w'], cards: [2, 2, 1] },
  { name: 'Wakefield', lon: -1.5, lat: 53.68, kind: 't', at: [2.8, 0.6], slots: ['mb', 'c', 'w'], cards: [2, 2, 1] },
  { name: 'Castleford', lon: -1.36, lat: 53.73, kind: 't', at: [3.3, -1.3], slots: ['p', 'c', 'wb'], cards: [2, 2, 1] },
  { name: 'Selby', lon: -1.07, lat: 53.78, kind: 't', at: [5.3, -2.7], slots: ['wb', 'w'], cards: [1, 1, 1] },
  { name: 'Barnsley', lon: -1.48, lat: 53.55, kind: 't', at: [0.3, 2.2], slots: ['c', 'ci', 'mw'], cards: [2, 2, 1] },
  { name: 'Elsecar', lon: -1.42, lat: 53.49, kind: 't', at: [1.8, 3.6], slots: ['i', 'c'], cards: [1, 1, 1] },
  { name: 'Swinton', lon: -1.32, lat: 53.49, kind: 't', at: [4.1, 2.9], slots: ['p', 'ci'], cards: [1, 1, 1] },
  { name: 'Rotherham', lon: -1.36, lat: 53.43, kind: 't', at: [3.6, 5], slots: ['i', 'wc'], cards: [2, 1, 1] },
  { name: 'Sheffield', lon: -1.47, lat: 53.38, kind: 't', at: [0.6, 5.4], slots: ['w', 'wi', 'i', 'c'], cards: [3, 2, 1] },
  { name: 'Doncaster', lon: -1.13, lat: 53.52, kind: 't', at: [6.2, 2.2], slots: ['wb', 'm'], cards: [2, 1, 1] },
  { name: 'Tadcaster', lon: -1.26, lat: 53.88, kind: 'v', at: [3.3, -4.2], slots: ['b'] },
  { name: 'Penistone', lon: -1.63, lat: 53.52, kind: 'v', at: [-1.4, 4.1], slots: ['b'] },
  // markets: spaces (in play at 4, 3, 2 players), the bonus for its beer: money 5, income 2 steps, points, a free develop
  { name: 'Liverpool', lon: -2.4, lat: 53.88, kind: 'm', at: [-7.2, -3.9], spaces: [2, 2, 0], bonus: ['money', 5] },
  { name: 'Manchester', lon: -2.36, lat: 53.58, kind: 'm', at: [-7.2, 1.6], spaces: [2, 2, 2], bonus: ['develop', 1] },
  { name: 'York', lon: -1.08, lat: 53.96, kind: 'm', at: [5.6, -5.1], spaces: [2, 0, 0], bonus: ['points', 3] },
  { name: 'Goole', lon: -0.88, lat: 53.7, kind: 'm', at: [7.2, -0.4], spaces: [2, 2, 2], bonus: ['income', 2] },
  { name: 'Gainsborough', lon: -0.78, lat: 53.4, kind: 'm', at: [6.6, 4.6], spaces: [1, 1, 1], bonus: ['points', 4] },
];
// Lines: c canal only, r railway only, cr both. Canals follow the real navigations; railways the lines opened by 1850.
export const LINES = [
  ['Liverpool', 'Skipton', 'cr'], ['Skipton', 'Keighley', 'cr'], ['Keighley', 'Shipley', 'cr'], ['Shipley', 'Leeds', 'cr'],
  ['Shipley', 'Bradford', 'cr'], ['Leeds', 'Castleford', 'cr'], ['Castleford', 'Goole', 'cr'], ['Wakefield', 'Castleford', 'cr'],
  ['Wakefield', 'Dewsbury', 'cr'], ['Dewsbury', 'Brighouse', 'cr'], ['Brighouse', 'Halifax', 'cr'], ['Halifax', 'Todmorden', 'cr'],
  ['Todmorden', 'Manchester', 'cr'], ['Huddersfield', 'Brighouse', 'cr'], ['Huddersfield', 'Manchester', 'cr'],
  ['Wakefield', 'Barnsley', 'cr'], ['Barnsley', 'Swinton', 'cr'], ['Elsecar', 'Swinton', 'cr'], ['Sheffield', 'Rotherham', 'cr'],
  ['Rotherham', 'Swinton', 'cr'], ['Swinton', 'Doncaster', 'cr'], ['Doncaster', 'Goole', 'cr'], ['Selby', 'York', 'cr'],
  ['Selby', 'Goole', 'cr'], ['Tadcaster', 'Selby', 'c'],
  ['Leeds', 'Bradford', 'r'], ['Leeds', 'Otley', 'r'], ['Otley', 'Shipley', 'r'], ['Skipton', 'Otley', 'r'], ['Leeds', 'Dewsbury', 'r'],
  ['Leeds', 'Tadcaster', 'r'], ['Tadcaster', 'York', 'r'], ['Leeds', 'Selby', 'r'], ['Bradford', 'Halifax', 'r'],
  ['Huddersfield', 'Penistone', 'r'], ['Penistone', 'Sheffield', 'r'],
  ['Barnsley', 'Elsecar', 'r'], ['Elsecar', 'Rotherham', 'r'], ['Doncaster', 'Gainsborough', 'cr'], ['Rotherham', 'Gainsborough', 'r'],
  ['Wakefield', 'Doncaster', 'r'],
];
// Rivers (real courses), for the painting only: the places each passes in order, and real points (lon, lat) where it
// enters and leaves the board or bends away from a place.
export const RIVERS = [
  { name: 'Aire', pts: [[-2.1, 54.0], 'Skipton', 'Keighley', 'Shipley', 'Leeds', 'Castleford', [-1.03, 53.69], 'Goole'] },
  { name: 'Calder', pts: [[-2.2, 53.7], 'Todmorden', 'Halifax', 'Brighouse', 'Dewsbury', 'Wakefield', 'Castleford'] },
  { name: 'Colne', pts: [[-1.95, 53.6], 'Huddersfield', 'Brighouse'] },
  { name: 'Don', pts: [[-1.72, 53.5], 'Penistone', 'Sheffield', 'Rotherham', 'Swinton', 'Doncaster', 'Goole'] },
  { name: 'Dearne', pts: [[-1.58, 53.6], 'Barnsley', 'Swinton'] },
  { name: 'Wharfe', pts: [[-1.95, 53.95], 'Otley', [-1.385, 53.93], 'Tadcaster', 'Selby'] },
  { name: 'Ouse', pts: [[-1.15, 54.03], 'York', 'Selby', 'Goole', [-0.78, 53.7]] },
  { name: 'Trent', pts: [[-0.8, 53.2], 'Gainsborough', [-0.72, 53.7]] },
];

// ── projection ─────────────────────────────────────────────────────
const LAT_MID = (LAT[0] + LAT[1]) / 2, KX = Math.cos((LAT_MID * Math.PI) / 180);
const PW = (LON[1] - LON[0]) * KX, PH = LAT[1] - LAT[0];
const SCALE = Math.min((BOARD_W - 1.4) / PW, (BOARD_D - 1.4) / PH);
export const PROJ = { lon0: LON[0], lat1: LAT[1], kx: KX, scale: SCALE, ox: -PW * SCALE / 2, oz: -PH * SCALE / 2 };
export const project = (lon, lat) => [PROJ.ox + (lon - LON[0]) * KX * SCALE, PROJ.oz + (LAT[1] - lat) * SCALE];

const r3 = (v) => Math.round(v * 1000) / 1000;
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
const boxDist = (p, b) => Math.hypot(Math.max(b[0] - p[0], 0, p[0] - b[2]), Math.max(b[1] - p[1], 0, p[1] - b[3]));
function segBoxHit(a, b, box, pad) {
  for (let i = 0; i <= 40; i++) { const t = i / 40; if (boxDist([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t], box) < pad) return true; }
  return false;
}

/* the block of a place's spaces: columns and rows, and each space's offset from the block's middle */
function blockOf(p) {
  const n = p.kind === 'm' ? Math.max(...p.spaces) : p.slots.length;
  const cols = n === 4 ? 2 : n, rows = n === 4 ? 2 : 1;
  const w = cols * SLOT + (cols - 1) * GAP, h = rows * SLOT + (rows - 1) * GAP;
  const offs = [];
  for (let k = 0; k < n; k++) {
    const c = k % cols, r = Math.floor(k / cols);
    offs.push([-w / 2 + SLOT / 2 + c * (SLOT + GAP), -h / 2 + SLOT / 2 + r * (SLOT + GAP)]);
  }
  return { n, w, h, offs };
}
/* the box a place keeps clear: its block, its name above and a margin */
const clearBox = (p, at, extra = 0) => {
  const lw = Math.max(p.block.w, p.name.length * 0.155 + 0.1);
  const m = MARGIN + extra;
  return [at[0] - lw / 2 - m, at[1] - p.block.h / 2 - LABEL_H - m, at[0] + lw / 2 + m, at[1] + p.block.h / 2 + m];
};

export function build({ control = false } = {}) {
  const places = PLACES.map((p) => ({ ...p, at0: project(p.lon, p.lat) }));
  /* the start: the real places spread to fill the board (the middle of the Riding is crowded) */
  for (const p of places) p.start = [p.at0[0] * SPREAD[0], p.at0[1] * SPREAD[1]];
  for (const p of places) {
    p.block = blockOf(p);
    if (!p.at) throw new Error(`${p.name} has no place on the board`);
    p.at = [...p.at];
  }
  const idx = new Map(places.map((p, i) => [p.name, i]));
  const lines = LINES.map(([a, b, k]) => {
    if (!idx.has(a) || !idx.has(b)) throw new Error(`line ${a}-${b}: unknown place`);
    return { a: idx.get(a), b: idx.get(b), canal: k.includes('c'), rail: k.includes('r') };
  });
  if (control) lines.push({ a: idx.get('Liverpool'), b: idx.get('Goole'), canal: true, rail: true });
  const halfW = BOARD_W / 2 - 0.15, halfD = BOARD_D / 2 - 0.12;
  for (const p of places) p.at = [r3(p.at[0]), r3(p.at[1])];
  // 2. rivers, moved with the places near them
  const warp = (q) => {
    let sx = 0, sz = 0, sw = 0;
    for (const p of places) {
      if (p.kind === 'm') continue;
      const w = 1 / (dist(q, p.at0) ** 2 + 0.15);
      sx += w * (p.at[0] - p.at0[0]), sz += w * (p.at[1] - p.at0[1]), sw += w;
    }
    return [r3(q[0] + sx / sw), r3(q[1] + sz / sw)];
  };
  const rivers = RIVERS.map((r) => ({ name: r.name, pts: r.pts.map((q) => (typeof q === 'string' ? places[idx.get(q)].at.slice() : warp(project(q[0], q[1])))) }));
  // 3. lines: from block edge to block edge; the build spot in the middle
  for (const l of lines) {
    const A = places[l.a].at, B = places[l.b].at;
    /* the middle of the stretch between the two blocks' edges */
    const exitT = (P, from, to) => { // where the segment from->to leaves P's block
      let t = 0;
      for (let k = 0; k <= 200; k++) { const u = k / 200, x = from[0] + (to[0] - from[0]) * u, z = from[1] + (to[1] - from[1]) * u; if (Math.abs(x - P.at[0]) <= P.block.w / 2 && Math.abs(z - P.at[1]) <= P.block.h / 2) t = u; }
      return t;
    };
    const t0 = exitT(places[l.a], A, B), t1 = 1 - exitT(places[l.b], B, A), tm = (t0 + t1) / 2;
    l.mid = [r3(A[0] + (B[0] - A[0]) * tm), r3(A[1] + (B[1] - A[1]) * tm)];
    l.len = r3(dist(A, B));
  }
  // 4. checks
  const problems = [];
  for (let i = 0; i < lines.length; i++)
    for (let j = i + 1; j < lines.length; j++) {
      const L1 = lines[i], L2 = lines[j];
      if (L1.a === L2.a || L1.a === L2.b || L1.b === L2.a || L1.b === L2.b) continue;
      if (segCross(places[L1.a].at, places[L1.b].at, places[L2.a].at, places[L2.b].at))
        problems.push(`lines ${places[L1.a].name}-${places[L1.b].name} and ${places[L2.a].name}-${places[L2.b].name} cross`);
    }
  for (const l of lines)
    for (let k = 0; k < places.length; k++) {
      if (k === l.a || k === l.b) continue;
      const p = places[k], bb = [p.at[0] - p.block.w / 2, p.at[1] - p.block.h / 2, p.at[0] + p.block.w / 2, p.at[1] + p.block.h / 2];
      if (segBoxHit(places[l.a].at, places[l.b].at, bb, 0.1)) problems.push(`line ${places[l.a].name}-${places[l.b].name} runs over ${p.name}`);
    }
  for (let i = 0; i < places.length; i++)
    for (let j = i + 1; j < places.length; j++) {
      const A = clearBox(places[i], places[i].at, -0.12), B = clearBox(places[j], places[j].at, -0.12);
      if (A[0] < B[2] - 0.02 && B[0] < A[2] - 0.02 && A[1] < B[3] - 0.02 && B[1] < A[3] - 0.02) problems.push(`${places[i].name} and ${places[j].name} touch (${(Math.min(A[2], B[2]) - Math.max(A[0], B[0])).toFixed(2)} x ${(Math.min(A[3], B[3]) - Math.max(A[1], B[1])).toFixed(2)})`);
    }
  // each line's build spot clear of every block
  for (const l of lines)
    for (const p of places) {
      const bb = [p.at[0] - p.block.w / 2, p.at[1] - p.block.h / 2, p.at[0] + p.block.w / 2, p.at[1] + p.block.h / 2];
      if (boxDist(l.mid, bb) < 0.3) problems.push(`the build spot of ${places[l.a].name}-${places[l.b].name} sits on ${p.name}`);
    }
  for (let i = 0; i < lines.length; i++)
    for (let j = i + 1; j < lines.length; j++)
      if (dist(lines[i].mid, lines[j].mid) < 0.5) problems.push(`build spots of ${places[lines[i].a].name}-${places[lines[i].b].name} and ${places[lines[j].a].name}-${places[lines[j].b].name} are too close`);
  const deg = places.map(() => 0);
  for (const l of lines) deg[l.a]++, deg[l.b]++;
  places.forEach((p, i) => { if (!deg[i]) problems.push(`${p.name} has no line`); });
  for (const era of ['canal', 'rail']) {
    const seen = new Set([idx.get('Leeds')]), stack = [idx.get('Leeds')];
    while (stack.length) { const c = stack.pop(); for (const l of lines) if (l[era]) for (const [x, y] of [[l.a, l.b], [l.b, l.a]]) if (x === c && !seen.has(y)) seen.add(y), stack.push(y); }
    if (era === 'rail' && seen.size !== places.length) problems.push('the railway network is in pieces');
    if (era === 'canal') for (const n of ['Manchester', 'Goole', 'Liverpool', 'York']) if (!seen.has(idx.get(n))) problems.push(`${n} has no canal from Leeds`);
  }
  for (const p of places) {
    const b = clearBox(p, p.at, -MARGIN);
    if (b[0] < -halfW - 0.01 || b[2] > halfW + 0.01 || b[1] < -halfD - 0.01 || b[3] > halfD + 0.01) problems.push(`${p.name} is off the board`);
    if (dist(p.at, p.start) > 3.2) problems.push(`${p.name} moved ${dist(p.at, p.at0).toFixed(2)} from its real place`);
  }
  return { places, lines, rivers, problems };
}

function header(m) {
  const { places, lines } = m;
  const f = (v) => `${v.toFixed(3)}f`;
  const towns = places.filter((p) => p.kind !== 'm');
  const nslot = towns.reduce((s, p) => s + p.slots.length, 0);
  const merch = places.filter((p) => p.kind === 'm');
  const nms = merch.reduce((s, p) => s + Math.max(...p.spaces), 0);
  const L = [];
  L.push('/* Worsted board: GENERATED by games/worsted/tools/gen-map.mjs (do not edit; run the script). */');
  L.push('#ifndef WO_MAP_DATA_H', '#define WO_MAP_DATA_H', '', '#include <stdint.h>', '');
  L.push(`#define WO_NPLACE ${places.length}  /* towns, then the brewing villages, then the markets */`);
  L.push(`#define WO_NTOWN ${places.filter((p) => p.kind === 't').length}   /* places with location cards: 0 .. WO_NTOWN-1 */`);
  L.push(`#define WO_NBUILD ${towns.length}  /* places with build spaces: 0 .. WO_NBUILD-1 */`);
  L.push(`#define WO_NSLOT ${nslot}`, `#define WO_NLINE ${lines.length}`, `#define WO_NMSLOT ${nms}`, '');
  L.push('enum { WO_BONUS_MONEY, WO_BONUS_DEVELOP, WO_BONUS_POINTS, WO_BONUS_INCOME };');
  L.push('typedef struct wo_place_def {', '  const char *name;', '  float x, z;            /* the middle of its block */');
  L.push('  int8_t kind;           /* 0 town, 1 brewing village, 2 market */', '  int8_t nslot, slot0;   /* build spaces [slot0, slot0 + nslot), or market spaces */');
  L.push('  int8_t cards[3];       /* location cards at 4, 3, 2 players */', '  int8_t spaces[3];      /* a market\'s spaces in play at 4, 3, 2 players */');
  L.push('  int8_t bonus, bonus_n; /* a market\'s beer bonus */', '} wo_place_def;');
  L.push('typedef struct wo_line_def { int8_t a, b, canal, rail; float mx, mz; } wo_line_def;', '');
  L.push('static const wo_place_def WO_PLACES[WO_NPLACE] = {');
  let s0 = 0, m0 = 0;
  const BON = { money: 0, develop: 1, points: 2, income: 3 };
  for (const p of places) {
    if (p.kind === 'm') {
      const n = Math.max(...p.spaces);
      L.push(`  { ${JSON.stringify(p.name)}, ${f(p.at[0])}, ${f(p.at[1])}, 2, ${n}, ${m0}, { 0, 0, 0 }, { ${p.spaces.join(', ')} }, ${BON[p.bonus[0]]}, ${p.bonus[1]} },`);
      m0 += n;
    } else {
      const c = p.cards || [0, 0, 0];
      L.push(`  { ${JSON.stringify(p.name)}, ${f(p.at[0])}, ${f(p.at[1])}, ${p.kind === 'v' ? 1 : 0}, ${p.slots.length}, ${s0}, { ${c.join(', ')} }, { 0, 0, 0 }, -1, 0 },`);
      s0 += p.slots.length;
    }
  }
  L.push('};');
  const slots = towns.flatMap((p) => p.slots.map((s, k) => ({ s, pi: places.indexOf(p), at: [p.at[0] + p.block.offs[k][0], p.at[1] + p.block.offs[k][1]] })));
  const mask = (s) => [...s].reduce((acc, ch) => acc | (1 << 'mwpcib'.indexOf(ch)), 0);
  L.push('/* each build space: the industries it takes (bit i: WO_IND order mill, works, pottery, colliery, ironworks, brewery) */');
  L.push(`static const uint8_t WO_SLOT_MASK[WO_NSLOT] = { ${slots.map((s) => mask(s.s)).join(', ')} };`);
  L.push(`static const int8_t WO_SLOT_PLACE[WO_NSLOT] = { ${slots.map((s) => s.pi).join(', ')} };`);
  L.push(`static const float WO_SLOT_X[WO_NSLOT] = { ${slots.map((s) => f(s.at[0])).join(', ')} };`);
  L.push(`static const float WO_SLOT_Z[WO_NSLOT] = { ${slots.map((s) => f(s.at[1])).join(', ')} };`);
  const ms = merch.flatMap((p) => p.block.offs.map((o) => ({ pi: places.indexOf(p), at: [p.at[0] + o[0], p.at[1] + o[1]] })));
  L.push(`static const int8_t WO_MSLOT_PLACE[WO_NMSLOT] = { ${ms.map((s) => s.pi).join(', ')} };`);
  L.push(`static const float WO_MSLOT_X[WO_NMSLOT] = { ${ms.map((s) => f(s.at[0])).join(', ')} };`);
  L.push(`static const float WO_MSLOT_Z[WO_NMSLOT] = { ${ms.map((s) => f(s.at[1])).join(', ')} };`);
  L.push('static const wo_line_def WO_LINES[WO_NLINE] = {');
  for (const l of lines) L.push(`  { ${l.a}, ${l.b}, ${+l.canal}, ${+l.rail}, ${f(l.mid[0])}, ${f(l.mid[1])} }, /* ${places[l.a].name} - ${places[l.b].name} */`);
  L.push('};', '', '#endif', '');
  return L.join('\n');
}

function json(m) {
  return `${JSON.stringify({
    board: { w: BOARD_W, d: BOARD_D }, proj: PROJ, lon: LON, lat: LAT, slot: SLOT,
    places: m.places.map((p) => ({ name: p.name, kind: p.kind, lon: p.lon, lat: p.lat, x: p.at[0], z: p.at[1], x0: r3(p.at0[0]), z0: r3(p.at0[1]),
      w: r3(p.block.w), h: r3(p.block.h), slots: p.slots || null, spaces: p.spaces || null, bonus: p.bonus || null,
      at: p.block.offs.map((o) => [r3(p.at[0] + o[0]), r3(p.at[1] + o[1])]) })),
    lines: m.lines.map((l) => ({ a: l.a, b: l.b, canal: l.canal, rail: l.rail, mid: l.mid })),
    rivers: m.rivers,
  }, null, 1)}\n`;
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  const arg = process.argv[2];
  if (arg === '--control') {
    const m = build({ control: true });
    if (!m.problems.some((p) => /cross|runs over/.test(p))) { console.log('CONTROL a line across the board: NOT caught'); process.exit(1); }
    console.log('CONTROL a line across the board: caught');
    process.exit(0);
  }
  const m = build();
  const H = join(GAME, 'src', 'map_data.h'), J = join(GAME, 'data', 'map.json');
  if (arg === '--check') {
    const bad = m.problems.slice();
    if (readFileSync(H, 'utf8') !== header(m)) bad.push('src/map_data.h is not what gen-map.mjs makes');
    if (readFileSync(J, 'utf8') !== json(m)) bad.push('data/map.json is not what gen-map.mjs makes');
    if (bad.length) { for (const b of bad) console.log(`FAIL ${b}`); process.exit(1); }
    console.log(`ok   board: ${m.places.length} places, ${m.lines.length} lines`);
    process.exit(0);
  }
  for (const p of m.problems) console.log(`WARN ${p}`);
  for (const p of m.places) console.log(`${p.name.padEnd(13)} moved ${dist(p.at, p.at0).toFixed(2)}`);
  mkdirSync(join(GAME, 'data'), { recursive: true });
  writeFileSync(H, header(m));
  writeFileSync(J, json(m));
  console.log(`${m.places.length} places, ${m.lines.length} lines; ${m.problems.length} problems`);
}
