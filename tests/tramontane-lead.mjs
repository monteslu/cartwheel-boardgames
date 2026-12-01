// Tramontane's lead boat must stand out from the other boats by its outline, at the table camera, at native scale.
//
//   node tests/tramontane-lead.mjs <frame.png> <frame-without-ships.png> [--cam <y>,<z>,<target z>]
//
// The frames: the self-playing cart at the start (no moves yet), 1920 x 1080, the HUD and the move marks off
// (BK_NO_HUD=1), as scripts/romdev-shot.mjs takes them; the second with TRAMONTANE_TEST_NO_SHIPS=1 (the same frame
// without the ships), on each GPU (add --gl for GL), through the GPU pool or lock:
//   node scripts/romdev-shot.mjs build/cart-wgpu/carts/tramontane_auto.wasc 40 out/lead/start.png BK_NO_HUD=1
//   node scripts/romdev-shot.mjs build/cart-wgpu/carts/tramontane_auto.wasc 40 out/lead/noships.png BK_NO_HUD=1 TRAMONTANE_TEST_NO_SHIPS=1
// A pixel belongs to a boat when the two frames differ there by more than a shadow does (a
// shadow only darkens what is under it, keeping its hue). Each home-row square of each fleet is cropped as a column
// from the near edge of its square up past the tallest mast; per boat: its area (pixels) and its height (rows from the
// top of the outline to the foot of the plinth).
// PASS when, in each fleet, the lead boat (the middle square) is at least AREA_MIN times the mean boat's area and
// HEIGHT_MIN times its height. CONTROL that must fail: the same test with a plain boat standing in for the lead boat
// (the boat beside it, measured against the other three: identical models), which must NOT pass.
// The camera defaults to the game's (games/tramontane/src/main.c: position 0, 12.6, 5.6, looking at 0, 0, -0.9;
// fov 34 from assets/main.cwscene); --cam gives another (the old one was 13.6,8.15,0.35).
import { spawnSync } from 'node:child_process';

const AREA_MIN = 1.4, HEIGHT_MIN = 1.5;
const argv = process.argv.slice(2);
const files = argv.filter((a, i) => !a.startsWith('--') && argv[i - 1] !== '--cam');
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
if (files.length !== 2) { console.error('usage: tramontane-lead.mjs <frame.png> <frame-without-ships.png> [--cam y,z,tz]'); process.exit(2); }
const [cy, cz, tz] = opt('--cam', '12.6,5.6,-0.9').split(',').map(Number);
const W = 1920, H = 1080;
const read = (file) => {
  const r = spawnSync('convert', [file, '-depth', '8', 'rgb:-'], { maxBuffer: 64 << 20 });
  if (r.status !== 0 || r.stdout.length !== W * H * 3) { console.error(`FAIL cannot read ${file} as ${W}x${H}: ${r.stderr}`); process.exit(1); }
  return r.stdout;
};
const px = read(files[0]), bg = read(files[1]);

// the camera: a look-at from (0, cy, cz) to (0, 0, tz), vertical fov 34, 16:9
const pos = [0, cy, cz];
let f = [0, -cy, tz - cz];
const fl = Math.hypot(...f); f = f.map((v) => v / fl);
let rt = [-f[2], 0, f[0]]; const rl = Math.hypot(...rt); rt = rt.map((v) => v / rl); // f x up
const up = [rt[1] * f[2] - rt[2] * f[1], rt[2] * f[0] - rt[0] * f[2], rt[0] * f[1] - rt[1] * f[0]];
const t = Math.tan((34 * Math.PI) / 360);
function project([x, y, z]) {
  const d = [x - pos[0], y - pos[1], z - pos[2]];
  const a = d[0] * rt[0] + d[1] * rt[1] + d[2] * rt[2], b = d[0] * up[0] + d[1] * up[1] + d[2] * up[2], c = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
  return [W / 2 + (a / c / (t * W / H)) * W / 2, H / 2 - (b / c / t) * H / 2];
}
// a boat pixel: the frames differ by more than 24 in some channel, and not as a shadow (every channel darkened by
// about the same factor)
function boat(i) {
  let d = 0;
  for (let c = 0; c < 3; c++) d = Math.max(d, Math.abs(px[i + c] - bg[i + c]));
  if (d <= 24) return false;
  const k = [0, 1, 2].map((c) => (px[i + c] + 4) / (bg[i + c] + 4));
  return !(Math.max(...k) < 0.97 && Math.max(...k) - Math.min(...k) < 0.14);
}
// a boat's column: its square's width at its depth, from the square's near edge up past the tallest mast
function column(x, z) {
  const l = project([x - 0.48, 0, z]), r = project([x + 0.48, 0, z]);
  const x0 = Math.ceil(l[0]), x1 = Math.floor(r[0]);
  const yBot = Math.floor(project([x, 0, z + 0.49])[1]), yTop = Math.ceil(project([x, 2.0, z - 0.6])[1]);
  let area = 0, top = -1, bottom = -1;
  for (let y = Math.max(0, yTop); y <= Math.min(H - 1, yBot); y++) {
    let row = 0;
    for (let xx = x0; xx <= x1; xx++) if (boat((y * W + xx) * 3)) row++;
    area += row;
    if (row >= 2) { if (top < 0) top = y; bottom = y; }
  }
  return { x, area, height: top < 0 ? 0 : bottom - top + 1, top, bottom, cols: [x0, x1], rows: [yTop, yBot] };
}
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
function distinct(lead, others, label) {
  const ma = others.reduce((s, c) => s + c.area, 0) / others.length, mh = others.reduce((s, c) => s + c.height, 0) / others.length;
  const a = lead.area / ma, h = lead.height / mh;
  console.log(`  ${label}: area ${lead.area} px against ${ma.toFixed(0)} (${a.toFixed(2)}x), height ${lead.height} rows against ${mh.toFixed(1)} (${h.toFixed(2)}x); needs ${AREA_MIN}x and ${HEIGHT_MIN}x`);
  return a >= AREA_MIN && h >= HEIGHT_MIN;
}
for (const [name, z] of [['Crimson', 2], ['Cobalt', -2]]) {
  const cols = [-2, -1, 0, 1, 2].map((x) => column(x, z));
  for (const c of cols) console.log(`  ${name} square x ${c.x}: area ${c.area} px, height ${c.height} rows (${c.top}..${c.bottom} in ${c.rows.join('..')}, columns ${c.cols.join('..')})`);
  check(cols.every((c) => c.area > 300 && c.height > 20), `${name}: a boat in each home-row column (the frames are the start position)`);
  check(distinct(cols[2], [cols[0], cols[1], cols[3], cols[4]], `${name} lead boat against the mean boat`), `${name}: the lead boat's outline stands out`);
  // CONTROL: a plain boat in the lead boat's place, measured against the other three (identical models), must not pass
  check(!distinct(cols[1], [cols[0], cols[3], cols[4]], `CONTROL ${name} plain boat against the others`), `CONTROL ${name}: identical models are not told apart: caught`);
}
if (failed) { console.log(`FAIL ${failed}`); process.exit(1); }
console.log('ok   tramontane lead boat');
