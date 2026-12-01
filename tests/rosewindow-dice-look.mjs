// Rose Window's dice, measured on the table camera through romdev on GL and on WebGPU: the glass lets the background
// through, the white pips read on every colour, and the five colours stay apart, also as the common colour
// blindnesses see them.
//
//   node tests/rosewindow-dice-look.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/rosewindow-look]
//
// The self-playing cart at 3840 x 2160 with the look switch (ROSEWINDOW_LOOK, src/view.c): a staged row of five dice
// showing 5 on the bare oak, and a row showing 1 each standing across the line between a white card (its left) and a
// black one (its right). The game reports each staged die's top face on the canvas (view.look_px); the checks read the
// screenshot's own pixels inside those faces (native scale, no resize):
//   - see-through: the top face of each row-two die, its left part (over white) against its right part (over black):
//     the luminance contrast ratio must be at least SEE_MIN. Solid dice show the same face on both sides (about 1).
//   - pips: on each row-one die (a 5), the white pip cores against what rings them (the outer third of the pip's
//     radius: the dark rim, or the glass itself next to a pip with no rim): the contrast ratio at least PIP_MIN on every
//     colour. Also reported: pip core against the bare glass.
//   - colours: the glass of each row-one die (between the pips), as sRGB, simulated for protanopia, deuteranopia and
//     tritanopia (Machado, Oliveira and Fernandes 2009, severity 1) and for normal vision; the closest pair's CIEDE2000
//     difference at least SEP_MIN in all four.
// CONTROLS that must fail: ROSEWINDOW_LOOK=opaque (the dice solid) fails see-through; =norim (pips with no dark rim)
// fails pips; =oldcolours (the colours before 2026-11-30) fails colours. Every draw state must have its program.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { inflateSync } from 'node:zlib';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT, gpusArg } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'rosewindow-look', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/rosewindow-look');
mkdirSync(OUT, { recursive: true });
const SEE_MIN = 1.5, PIP_MIN = 3.0, SEP_MIN = 10;
const FRAME = 420; // the match under way (the windows chosen), the staged rows built
const NAMES = ['ruby', 'cobalt', 'amber', 'verdigris', 'violet'];
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

// ── a PNG reader (8-bit RGB or RGBA, every filter) ──
function readPng(file) {
  const b = readFileSync(file);
  let w = 0, h = 0, type = 0, depth = 0;
  const idat = [];
  for (let p = 8; p < b.length;) {
    const len = b.readUInt32BE(p), kind = b.toString('latin1', p + 4, p + 8), data = b.subarray(p + 8, p + 8 + len);
    if (kind === 'IHDR') { w = data.readUInt32BE(0); h = data.readUInt32BE(4); depth = data[8]; type = data[9]; }
    if (kind === 'IDAT') idat.push(data);
    p += 12 + len;
  }
  if (depth !== 8 || (type !== 2 && type !== 6)) throw new Error(`${file}: PNG type ${type} depth ${depth} (8-bit RGB or RGBA only)`);
  const bpp = type === 6 ? 4 : 3, stride = w * bpp, raw = inflateSync(Buffer.concat(idat)), px = Buffer.alloc(h * stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], src = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1)), o = y * stride;
    for (let x = 0; x < stride; x++) {
      const a = x >= bpp ? px[o + x - bpp] : 0, up = y ? px[o - stride + x] : 0, c = x >= bpp && y ? px[o - stride + x - bpp] : 0;
      let v = src[x];
      if (f === 1) v += a;
      else if (f === 2) v += up;
      else if (f === 3) v += (a + up) >> 1;
      else if (f === 4) { const p0 = a + up - c, pa = Math.abs(p0 - a), pb = Math.abs(p0 - up), pc = Math.abs(p0 - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? up : c; }
      px[o + x] = v & 255;
    }
  }
  return { w, h, at: (x, y) => { const o = (Math.round(y) * w + Math.round(x)) * bpp; return [px[o], px[o + 1], px[o + 2]]; } };
}

// ── colour ──
const lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
const gam = (c) => { c = Math.min(1, Math.max(0, c)); return 255 * (c <= 0.0031308 ? c * 12.92 : 1.055 * c ** (1 / 2.4) - 0.055); };
const lum = ([r, g, b]) => 0.2126 * lin(r / 255) + 0.7152 * lin(g / 255) + 0.0722 * lin(b / 255);
const ratio = (a, b) => (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
const CVD = {
  normal: [[1, 0, 0], [0, 1, 0], [0, 0, 1]],
  protan: [[0.152286, 1.052583, -0.204868], [0.114503, 0.786281, 0.099216], [-0.003882, -0.048116, 1.051998]],
  deutan: [[0.367322, 0.860646, -0.227968], [0.280085, 0.672501, 0.047413], [-0.011820, 0.042940, 0.968881]],
  tritan: [[1.255528, -0.076749, -0.178779], [-0.078411, 0.930809, 0.147602], [0.004733, 0.691367, 0.303900]],
};
const simulate = (rgb, m) => { const l = rgb.map((v) => lin(v / 255)); return m.map((r) => gam(r[0] * l[0] + r[1] * l[1] + r[2] * l[2])); };
function lab(rgb) {
  const [r, g, b] = rgb.map((v) => lin(v / 255));
  const f = (t) => (t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116);
  const x = f((0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047), y = f(0.2126 * r + 0.7152 * g + 0.0722 * b), z = f((0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883);
  return [116 * y - 16, 500 * (x - y), 200 * (y - z)];
}
function de2000([L1, a1, b1], [L2, a2, b2]) {
  const d = Math.PI / 180, C1 = Math.hypot(a1, b1), C2 = Math.hypot(a2, b2), Cb = (C1 + C2) / 2;
  const G = 0.5 * (1 - Math.sqrt(Cb ** 7 / (Cb ** 7 + 25 ** 7))), a1p = a1 * (1 + G), a2p = a2 * (1 + G);
  const C1p = Math.hypot(a1p, b1), C2p = Math.hypot(a2p, b2);
  const hue = (bb, aa) => { if (!bb && !aa) return 0; const x = Math.atan2(bb, aa) / d; return x < 0 ? x + 360 : x; };
  const h1p = hue(b1, a1p), h2p = hue(b2, a2p), dLp = L2 - L1, dCp = C2p - C1p;
  let dhp = 0;
  if (C1p * C2p) { dhp = h2p - h1p; if (dhp > 180) dhp -= 360; else if (dhp < -180) dhp += 360; }
  const dHp = 2 * Math.sqrt(C1p * C2p) * Math.sin(dhp * d / 2), Lbp = (L1 + L2) / 2, Cbp = (C1p + C2p) / 2;
  let hbp = h1p + h2p;
  if (C1p * C2p) { if (Math.abs(h1p - h2p) > 180) hbp = hbp < 360 ? hbp + 360 : hbp - 360; hbp /= 2; }
  const T = 1 - 0.17 * Math.cos((hbp - 30) * d) + 0.24 * Math.cos(2 * hbp * d) + 0.32 * Math.cos((3 * hbp + 6) * d) - 0.2 * Math.cos((4 * hbp - 63) * d);
  const dth = 30 * Math.exp(-(((hbp - 275) / 25) ** 2)), RC = 2 * Math.sqrt(Cbp ** 7 / (Cbp ** 7 + 25 ** 7));
  const SL = 1 + 0.015 * (Lbp - 50) ** 2 / Math.sqrt(20 + (Lbp - 50) ** 2), SC = 1 + 0.045 * Cbp, SH = 1 + 0.015 * Cbp * T, RT = -Math.sin(2 * dth * d) * RC;
  return Math.sqrt((dLp / SL) ** 2 + (dCp / SC) ** 2 + (dHp / SH) ** 2 + RT * (dCp / SC) * (dHp / SH));
}

// ── a die's top face: (u, v) in -1..1 to the picture, from its four corners (-,-) (+,-) (+,+) (-,+) ──
function face(px, i, scale) {
  const c = [0, 1, 2, 3].map((k) => [px[i * 8 + k * 2] * scale, px[i * 8 + k * 2 + 1] * scale]);
  const at = (u, v) => {
    const s = (u + 1) / 2, t = (v + 1) / 2;
    return [0, 1].map((j) => (1 - s) * (1 - t) * c[0][j] + s * (1 - t) * c[1][j] + s * t * c[2][j] + (1 - s) * t * c[3][j]);
  };
  const size = Math.hypot(c[2][0] - c[0][0], c[2][1] - c[0][1]) / Math.SQRT2;
  return { at, size, corners: c };
}
// the mean colour and mean luminance of the pixels whose (u, v) passes `keep`, on a grid of n x n face points
function region(img, f, keep, n = 96) {
  const seen = new Set(), sum = [0, 0, 0];
  let L = 0, k = 0;
  for (let a = 0; a < n; a++)
    for (let b = 0; b < n; b++) {
      const u = -1 + (2 * a + 1) / n, v = -1 + (2 * b + 1) / n;
      if (!keep(u, v)) continue;
      const [x, y] = f.at(u, v), key = Math.round(y) * img.w + Math.round(x);
      if (seen.has(key)) continue; // each picture pixel once
      seen.add(key);
      const p = img.at(x, y);
      sum[0] += p[0], sum[1] += p[1], sum[2] += p[2], L += lum(p), k++;
    }
  if (!k) throw new Error('an empty region');
  return { rgb: sum.map((s) => s / k), L: L / k, n: k };
}

// matches src/view.c: pips at 0.5 of the half size, radius 0.23 (rim included), the white core inside 0.56 of that, the rim to the edge
const PIP_AT = 0.5, PIP_R = 0.23;
const FIVE = [[-1, -1], [1, -1], [0, 0], [-1, 1], [1, 1]].map(([a, b]) => [a * PIP_AT, b * PIP_AT]);
const near = (u, v, r0, r1) => FIVE.some(([a, b]) => { const d = Math.hypot(u - a, v - b); return d >= r0 && d < r1; });

async function run(gpu, look) {
  const h = await openCart('rosewindow_auto', { gpu, seed: null, tag: `look-${gpu}-${look}`, load: { preferredSize: { width: 3840, height: 2160 } } });
  try {
    await h.command(`env ROSEWINDOW_LOOK=${look} ROSEWINDOW_SEED=3 BK_NO_HUD=1`);
    await h.step(FRAME - h.frame);
    const file = join(OUT, `${gpu}-${look}.png`);
    await h.shot(file);
    const st = await h.state();
    const img = readPng(file);
    const px = st['view.look_px'];
    if (!st['view.look'] || !Array.isArray(px)) throw new Error(`${gpu} ${look}: the look switch did not take (view.look ${st['view.look']})`);
    const scale = img.w / px[px.length - 2];
    const res = { gpu, look, file, missing: st['cw.three.missing'] ?? -1, missingStates: st['cw.three.missing_states'], see: [], pip: [], pipBody: [], body: [] };
    for (let c = 0; c < 5; c++) {
      const fa = face(px, c, scale), fb = face(px, 5 + c, scale);
      if (fa.size < 20 || fb.size < 20) throw new Error(`${gpu} ${look}: die ${c}'s face is ${fa.size.toFixed(0)} px across: off screen?`);
      // see-through: left of the middle (over white) against right (over black), away from the 1's pip and the edges
      const left = region(img, fb, (u, v) => u > -0.85 && u < -0.4 && Math.abs(v) < 0.6);
      const right = region(img, fb, (u, v) => u > 0.4 && u < 0.85 && Math.abs(v) < 0.6);
      res.see.push(ratio(left.L, right.L));
      // pips: the white cores against their ring (the rim and the glass just past it)
      const core = region(img, fa, (u, v) => near(u, v, 0, PIP_R * 0.4));
      const ring = region(img, fa, (u, v) => near(u, v, PIP_R * 0.66, PIP_R * 0.94));
      const body = region(img, fa, (u, v) => Math.abs(u) < 0.85 && Math.abs(v) < 0.85 && !near(u, v, 0, PIP_R * 1.6));
      res.pip.push(ratio(core.L, ring.L));
      res.pipBody.push(ratio(core.L, body.L));
      res.body.push(body.rgb);
    }
    res.sep = {};
    for (const [k, m] of Object.entries(CVD)) {
      let min = Infinity, pair = '';
      for (let i = 0; i < 5; i++) for (let j = i + 1; j < 5; j++) {
        const e = de2000(lab(simulate(res.body[i], m)), lab(simulate(res.body[j], m)));
        if (e < min) min = e, pair = `${NAMES[i]}/${NAMES[j]}`;
      }
      res.sep[k] = { min, pair };
    }
    // native-scale crops to look at: the two staged rows
    const xs = [], ys = [];
    for (let i = 0; i < 10; i++) for (let k = 0; k < 4; k++) xs.push(px[i * 8 + k * 2] * scale), ys.push(px[i * 8 + k * 2 + 1] * scale);
    const x0 = Math.max(0, Math.floor(Math.min(...xs) - 60)), y0 = Math.max(0, Math.floor(Math.min(...ys) - 80));
    const cw = Math.ceil(Math.max(...xs) + 60) - x0, ch = Math.ceil(Math.max(...ys) + 120) - y0;
    spawnSync('convert', [file, '-crop', `${cw}x${ch}+${x0}+${y0}`, '+repage', join(OUT, `${gpu}-${look}-crop.png`)]);
    return res;
  } finally {
    await h.close();
  }
}

const f2 = (x) => x.toFixed(2);
const report = [];
for (const gpu of gpusArg()) {
  for (const look of ['1', 'opaque', 'norim', 'oldcolours']) {
    const r = await run(gpu, look);
    report.push({ ...r, body: r.body.map((c) => c.map(Math.round)) });
    const tag = `${gpu} ${look === '1' ? 'dice' : `CONTROL ${look}`}`;
    console.log(`${tag}: see-through ${r.see.map(f2).join(' ')}; pip/ring ${r.pip.map(f2).join(' ')}; pip/glass ${r.pipBody.map(f2).join(' ')}; ` +
      `closest colours ${Object.entries(r.sep).map(([k, s]) => `${k} ${s.min.toFixed(1)} (${s.pair})`).join(', ')}`);
    const seeOk = Math.min(...r.see) >= SEE_MIN, pipOk = Math.min(...r.pip) >= PIP_MIN, sepOk = Object.values(r.sep).every((s) => s.min >= SEP_MIN);
    if (look === '1') {
      check(seeOk, `${gpu}: the background shows through every die (contrast across the white and black cards >= ${SEE_MIN})`);
      check(pipOk, `${gpu}: the white pips read on every colour (pip against its ring >= ${PIP_MIN})`);
      check(sepOk, `${gpu}: the colours stay apart in normal vision and the three colour blindnesses (CIEDE2000 >= ${SEP_MIN})`);
      check(r.missing === 0, `${gpu}: every draw state has its program (missing ${r.missing}${r.missing ? `: ${JSON.stringify(r.missingStates).slice(0, 300)}` : ''})`);
    }
    if (look === 'opaque') check(!seeOk, `${gpu}: CONTROL solid dice fail the see-through check`);
    if (look === 'norim') check(!pipOk, `${gpu}: CONTROL pips with no rim fail the pip check`);
    if (look === 'oldcolours') check(!sepOk, `${gpu}: CONTROL the old colours fail the colour check`);
  }
}
writeFileSync(join(OUT, 'look.json'), JSON.stringify(report, null, 1));
console.log(failed ? `${failed} check(s) failed` : 'all look checks passed');
process.exit(failed ? 1 : 0);
