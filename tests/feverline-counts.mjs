// Fever Line: how many cubes sit on each city's stacks must read at a glance from the table camera. A seeded
// mid-game (three Normal CPU agents play their turns, then the table waits on a person's agent, Normal setup, seed
// 5) is captured through romdev at 1920 x 1080 on GL and on WebGPU, and every stack on the map is read back from the
// picture alone, at native scale (no resize):
//   - the badge over the stack: its digit, read by matching the glyph against Fira Sans (the engine's sans) digits
//     drawn by ImageMagick, must equal the rules' count for that city and fever; the digit is the fever's colour and
//     its contrast against the plate is measured from the pixels (WCAG, 4.5:1 or more);
//   - no city's name overlaps another's (feverline.label_hits 0: where no place is clear, the least overlapping one);
//   - no badge covers a city's name or another badge (feverline.badge_hits 0: a badge in the way of a name moves beside
//     its stack's top); no city's name covers a stack (feverline.stack_cover 0); the person's line under the map covers
//     no city and no stack (feverline.prompt_hits 0; its control, the old four-line stack, FEVERLINE_TEST_TALL_PROMPT=1,
//     must cover some) and no agent's panel (feverline.prompt_panel_hits 0: the bar placed as before,
//     FEVERLINE_TEST_BAR_ON_PANELS=1, sits on the panels' top border); the tooltip at the cursor keeps off every stack (a covered stack misreads);
//   - the cubes themselves: the dark bands across the stack (the spacer and bevels between two cubes) counted along
//     the stack's axis must give the rules' count too.
// Where each stack stands on screen comes from the game (feverline.stacks: its foot and top, the badge's box); the
// counts compared with come from the rules (feverline.city_cubes), never from the view.
// CONTROL that must fail: the same run with FEVERLINE_TEST_PLAIN_CUBES=1 (plain touching cubes as before, no badge)
// must read wrong for some stack of two or more (no badge to read, and a stack with no bands reads as one block).
// Pictures and crops: out/gate/feverline-counts/<gpu>-<run>.png and <gpu>-<run>-crops.png.
//
// In ranges (tests/lib/look.mjs): the frames to the card, its confirm and the wait for the person's turn (one
// input({op:'policy'}) looking every 60 frames as before) are a request each, their fields read in the same call.
//
//   node tests/feverline-counts.mjs [--gpu gl|webgpu|gl,webgpu] [--analyze-only]
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const analyzeOnly = argv.includes('--analyze-only') || argv.includes('--make-digits');
if (!analyzeOnly && !process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'feverline-counts', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out', 'gate', 'feverline-counts');
mkdirSync(OUT, { recursive: true });
const ENV = 'FEVERLINE_SEATS=c1,c1,c1,p FEVERLINE_SETUP=1 FEVERLINE_SEED=5';
const NCOL = 4, NCITY = 48;
const RUNS = [{ tag: 'counts', env: ENV }, { tag: 'control', env: `${ENV} FEVERLINE_TEST_PLAIN_CUBES=1 FEVERLINE_TEST_TALL_PROMPT=1` }];

async function capture(gpu, run) {
  const h = await openCart('feverline', { gpu, seed: 1, tag: `counts-${gpu}-${run.tag}` });
  try {
    await h.command(`env ${run.env}`);
    const d = await looker(h, ['feverline.']);
    await d.step(200 - h.frame);
    await d.plan([[5, 'south']], 40); // the how-to-play card closes (frames 205 to 207, to 240)
    /* the CPUs' turns, then the person's agent waits with the table still: a look now and every 60 frames, 60 at most */
    await d.until("(s, F) => F['feverline.agent'] === 3 && F['feverline.busy'] === 0 && F['feverline.moving'] === 0 && F['feverline.help'] === 0", { every: 60, limit: 3600 });
    let st = d.F;
    if (!(st['feverline.agent'] === 3 && st['feverline.busy'] === 0 && st['feverline.moving'] === 0)) throw new Error(`${gpu} ${run.tag}: the table never settled on the person's turn (agent ${st['feverline.agent']}, busy ${st['feverline.busy']}, moving ${st['feverline.moving']})`);
    await d.step(20); // a few still frames more
    st = d.F;
    const png = join(OUT, `${gpu}-${run.tag}.png`);
    await h.shot(png);
    const rec = { frame: st['cw.frame'], ncity: st['feverline.ncity'], turn: st['feverline.turn'], cubes: st['feverline.city_cubes'], stacks: st['feverline.stacks'], canvasW: st['feverline.canvas_w'], badgeHits: st['feverline.badge_hits'], labelHits: st['feverline.label_hits'], promptHits: st['feverline.prompt_hits'], panelHits: st['feverline.prompt_panel_hits'], stackCover: st['feverline.stack_cover'], stackCoverAt: st['feverline.stack_cover_at'] };
    writeFileSync(join(OUT, `${gpu}-${run.tag}.json`), JSON.stringify(rec));
    console.log(`info ${gpu} ${run.tag}: captured frame ${st['cw.frame']} (turn ${rec.turn})`);
  } finally {
    await h.close();
  }
}

// ── reading the picture ────────────────────────────────────────────────────────────────────────────────────────
// the fevers' badge colours (src/view.c FEVER_RGBA)
const FEVER = [[0xff, 0x7a, 0x3a], [0x4a, 0xe0, 0xec], [0x8a, 0xe8, 0x5a], [0xc0, 0x80, 0xff]];
const lin = (c) => { c /= 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; };
const lum = (r, g, b) => 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b);
const contrast = (a, b) => (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);

// digit templates: Fira Sans (the engine's sans) drawn by ImageMagick, cut to the ink's box, on a 12 x 16 grid
const GW = 12, GH = 16;
function grid(mask, w, x0, y0, x1, y1) {
  const g = new Float32Array(GW * GH);
  for (let gy = 0; gy < GH; gy++)
    for (let gx = 0; gx < GW; gx++) {
      let on = 0, n = 0;
      const ax = x0 + ((x1 - x0) * gx) / GW, bx = x0 + ((x1 - x0) * (gx + 1)) / GW, ay = y0 + ((y1 - y0) * gy) / GH, by = y0 + ((y1 - y0) * (gy + 1)) / GH;
      for (let y = Math.floor(ay); y < Math.ceil(by); y++)
        for (let x = Math.floor(ax); x < Math.ceil(bx); x++) n++, (on += mask[y * w + x] ? 1 : 0);
      g[gy * GW + gx] = n ? on / n : 0;
    }
  return g;
}
function inkBox(mask, w, h) {
  let x0 = w, y0 = h, x1 = -1, y1 = -1, n = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (mask[y * w + x]) n++, x0 = Math.min(x0, x), y0 = Math.min(y0, y), x1 = Math.max(x1, x), y1 = Math.max(y1, y);
  return n ? { x0, y0, x1: x1 + 1, y1: y1 + 1, n } : null;
}
// The templates are kept in tests/feverline-counts-digits.json (the GPU hosts have no ImageMagick); --make-digits
// draws them again here and writes that file.
const DIGITS = join(ROOT, 'tests', 'feverline-counts-digits.json');
let TEMPLATES = null;
function templates() {
  if (TEMPLATES) return TEMPLATES;
  if (!argv.includes('--make-digits')) {
    if (!existsSync(DIGITS)) throw new Error(`no ${DIGITS}: run node tests/feverline-counts.mjs --make-digits`);
    const j = JSON.parse(readFileSync(DIGITS, 'utf8'));
    TEMPLATES = Object.fromEntries(Object.entries(j).map(([d, a]) => [d, Float32Array.from(a)]));
    return TEMPLATES;
  }
  const font = join(ROOT, 'deps/cartwheel-engine/src/ui/fonts/FiraSans-Regular.ttf');
  if (!existsSync(font)) throw new Error(`no ${font}: run scripts/fetch-deps.sh`);
  TEMPLATES = {};
  for (const d of ['1', '2', '3']) {
    const png = join(OUT, `digit-${d}.png`);
    const r = spawnSync('convert', ['-size', '120x160', 'xc:black', '-font', font, '-pointsize', '120', '-fill', 'white', '-gravity', 'center', '-annotate', '+0+0', d, `PNG24:${png}`], { encoding: 'utf8' });
    if (r.status !== 0) throw new Error(`ImageMagick could not draw the digit ${d}: ${r.stderr || r.error}`);
    const im = readImage(png), mask = new Uint8Array(im.w * im.h);
    for (let i = 0; i < mask.length; i++) mask[i] = im.rgba[i * 4] > 128 ? 1 : 0;
    const b = inkBox(mask, im.w, im.h);
    TEMPLATES[d] = grid(mask, im.w, b.x0, b.y0, b.x1, b.y1);
  }
  writeFileSync(DIGITS, JSON.stringify(Object.fromEntries(Object.entries(TEMPLATES).map(([d, t]) => [d, Array.from(t, (v) => +v.toFixed(3))]))) + '\n');
  return TEMPLATES;
}
function similarity(a, b) { // 1 - mean absolute difference
  let s = 0;
  for (let i = 0; i < a.length; i++) s += Math.abs(a[i] - b[i]);
  return 1 - s / a.length;
}

// the badge: the digit's ink is the pixels near the fever's colour inside the plate (its rim inset away)
function readBadge(im, box, colour) {
  const [bx, by, bw, bh] = box.map((v) => Math.round(v));
  if (!(bw > 4 && bh > 4)) return { digit: null, why: 'no badge' };
  const inset = 5, x0 = bx + inset, y0 = by + inset, w = bw - 2 * inset, h = bh - 2 * inset;
  const mask = new Uint8Array(w * h);
  let inkL = 0, inkN = 0, bgL = 0, bgN = 0;
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const i = ((y0 + y) * im.w + x0 + x) * 4, r = im.rgba[i], g = im.rgba[i + 1], b = im.rgba[i + 2];
      const d = Math.hypot(r - colour[0], g - colour[1], b - colour[2]), L = lum(r, g, b);
      if (d < 90 && L > 0.08) mask[y * w + x] = 1, inkL += L, inkN++;
      else if (L < 0.03) bgL += L, bgN++;
    }
  const ib = inkBox(mask, w, h);
  if (!ib || ib.n < 8) return { digit: null, why: 'no ink of the fever colour on the plate' };
  const g = grid(mask, w, ib.x0, ib.y0, ib.x1, ib.y1), T = templates();
  const scored = Object.entries(T).map(([d, t]) => [d, similarity(g, t)]).sort((a, b) => b[1] - a[1]);
  const ratio = bgN ? contrast(inkL / inkN, bgL / bgN) : 0;
  const digit = scored[0][1] >= 0.72 && scored[0][1] - scored[1][1] >= 0.05 ? +scored[0][0] : null;
  return { digit, score: scored[0][1], second: scored[1][1], ratio, height: ib.y1 - ib.y0, why: digit ? '' : `unsure (${scored.map(([d, v]) => `${d} ${v.toFixed(2)}`).join(', ')})` };
}

// the cubes: along the stack's axis from its foot to its top, the runs of the fever's light, split by the dark lines
// between cubes (the spacer and the bevels), counted. The top cube shows its top face and its front: n cubes read as
// n + 1 runs.
function readCubes(im, foot, top, colour, stopY) {
  // from just under the foot, up past the top (to take in the top face), stopping short of the badge
  const y0 = foot[1] + 2, y1 = stopY - 2, prof = [];
  for (let y = Math.round(y0); y >= Math.round(y1); y--) {
    const t = (y - foot[1]) / (top[1] - foot[1]), x = Math.round(foot[0] + (top[0] - foot[0]) * t);
    // the brightest of three pixels across the axis: a stray dark pixel on a face does not split it
    let best = 0;
    for (let dx = -1; dx <= 1; dx++) {
      const i = (y * im.w + x + dx) * 4, r = im.rgba[i], g = im.rgba[i + 1], b = im.rgba[i + 2];
      const near = Math.hypot(r - colour[0], g - colour[1], b - colour[2]) < 150;
      best = Math.max(best, near ? lum(r, g, b) : 0);
    }
    prof.push(best);
  }
  const peak = Math.max(...prof);
  let runs = 0, on = false, onLen = 0;
  for (const v of prof) {
    const lit = v > peak * 0.55;
    if (lit && !on) on = true, onLen = 0;
    if (lit) onLen++;
    if (!lit && on) { on = false; if (onLen >= 2) runs++; }
  }
  if (on && onLen >= 2) runs++;
  return { cubes: Math.max(0, runs - 1), runs, prof };
}

function analyze(gpu, run) {
  const rec = JSON.parse(readFileSync(join(OUT, `${gpu}-${run.tag}.json`), 'utf8'));
  const im = readImage(join(OUT, `${gpu}-${run.tag}.png`));
  if (im.w !== 1920 || im.h !== 1080) throw new Error(`${gpu} ${run.tag}: a ${im.w}x${im.h} picture, expected 1920x1080 (native scale)`);
  if (!Array.isArray(rec.cubes) || !Array.isArray(rec.stacks) || !(rec.canvasW > 0)) throw new Error(`${gpu} ${run.tag}: the capture lacks the rules' cubes, the stacks or the canvas width`);
  const cubes = rec.cubes, k0 = im.w / rec.canvasW; // canvas units to picture pixels
  const stacks = rec.stacks.map((v, i) => (i % 9 === 0 ? v : v * k0));
  let wrongBadge = 0, wrongCubes = 0, total = 0, multi = 0, minRatio = Infinity, minH = Infinity;
  const lines = [];
  const crops = [];
  for (let i = 0; i < rec.ncity; i++)
    for (let c = 0; c < NCOL; c++) {
      const want = cubes[i * NCOL + c];
      const o = stacks.slice((i * NCOL + c) * 9, (i * NCOL + c) * 9 + 9);
      if (!want) { if (o[0]) lines.push(`city ${i} fever ${c}: the view drew ${o[0]} cubes where the rules have none`), wrongCubes++; continue; }
      total++, multi += want >= 2;
      if (o[0] !== want) { lines.push(`city ${i} fever ${c}: the view drew ${o[0]}, the rules have ${want}`); wrongCubes++; continue; }
      const b = readBadge(im, o.slice(5, 9), FEVER[c]);
      // up to just over the stack's top face (where the badge over it begins; a badge moved aside or higher, off a city's
      // name, leaves the scan the same length)
      const k = readCubes(im, [o[1], o[2]], [o[3], o[4]], FEVER[c], o[4] - 2 * k0);
      if (b.digit !== want) wrongBadge++, lines.push(`city ${i} fever ${c}: the badge reads ${b.digit ?? 'nothing'} for ${want} cubes ${b.why}`);
      else minRatio = Math.min(minRatio, b.ratio), minH = Math.min(minH, b.height);
      if (k.cubes !== want) wrongCubes++, lines.push(`city ${i} fever ${c}: the stack reads as ${k.cubes} cubes (${k.runs} lit runs) for ${want}${argv.includes('--profiles') ? ' ' + k.prof.map((v) => Math.round(v * 99)).join(',') : ''}`);
      crops.push({ i, c, o, want });
    }
  // the crops, native scale, side by side (to look at)
  const CW = 64, CH = 96, cols = 12, rows = Math.ceil(crops.length / cols) || 1;
  const sheet = new Uint8Array(cols * CW * rows * CH * 4);
  crops.forEach((cr, n) => {
    const cx = Math.round(cr.o[3]) - CW / 2, cy = Math.round(cr.o[4]) - CH / 2 - 6;
    for (let y = 0; y < CH; y++)
      for (let x = 0; x < CW; x++) {
        const sx = Math.min(im.w - 1, Math.max(0, cx + x)), sy = Math.min(im.h - 1, Math.max(0, cy + y));
        const si = (sy * im.w + sx) * 4, di = (((Math.floor(n / cols) * CH + y) * cols * CW) + (n % cols) * CW + x) * 4;
        sheet.set(im.rgba.subarray(si, si + 4), di);
      }
  });
  writePng(join(OUT, `${gpu}-${run.tag}-crops.png`), cols * CW, rows * CH, sheet);
  return { total, multi, wrongBadge, wrongCubes, minRatio, minH, lines, badgeHits: rec.badgeHits, labelHits: rec.labelHits, promptHits: rec.promptHits, panelHits: rec.panelHits, stackCover: rec.stackCover, stackCoverAt: rec.stackCoverAt };
}

let failed = 0;
const say = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
if (argv.includes('--make-digits')) { templates(); console.log(`wrote ${DIGITS}`); process.exit(0); }
for (const gpu of gpusArg(argv)) {
  for (const run of RUNS) if (!analyzeOnly) await capture(gpu, run);
  const a = analyze(gpu, RUNS[0]), k = analyze(gpu, RUNS[1]);
  for (const l of a.lines) console.log(`  ${gpu}: ${l}`);
  say(a.total >= 10 && a.multi >= 3, `${gpu}: the seeded mid-game has ${a.total} stacks on the map, ${a.multi} of two or three cubes`);
  say(a.wrongBadge === 0, `${gpu}: every badge reads the count of its stack (${a.total - a.wrongBadge} of ${a.total}; digits ${a.minH} px tall or more)`);
  say(a.minRatio >= 4.5, `${gpu}: the badge digits stand out from their plates at ${a.minRatio.toFixed(2)}:1 or more (WCAG 4.5:1)`);
  say(a.labelHits === 0, `${gpu}: no city's name overlaps another's (feverline.label_hits ${a.labelHits}; its control, FEVERLINE_TEST_OLD_LABELS=1, is in the final verify shots)`);
  say(a.badgeHits === 0, `${gpu}: no badge covers a city's name or another badge (feverline.badge_hits ${a.badgeHits})`);
  say(a.wrongCubes === 0, `${gpu}: every stack of cubes counts out to the rules count from the picture (${a.total - a.wrongCubes} of ${a.total})`);
  say(a.stackCover === 0, `${gpu}: no city's name covers a stack of cubes (feverline.stack_cover ${a.stackCover}${a.stackCover ? `, first city ${a.stackCoverAt >> 2} fever ${a.stackCoverAt & 3}` : ''})`);
  say(a.promptHits === 0, `${gpu}: the person's line under the map covers no city and no stack (feverline.prompt_hits ${a.promptHits})`);
  say(a.panelHits === 0, `${gpu}: the person's line under the map keeps off the agents' panels and the turn ring (feverline.prompt_panel_hits ${a.panelHits}; its control, FEVERLINE_TEST_BAR_ON_PANELS=1, is in the final verify shots)`);
  say(k.promptHits > 0, `CONTROL ${gpu}: the old four-line stack over the map (FEVERLINE_TEST_TALL_PROMPT=1) covers cities or stacks (feverline.prompt_hits ${k.promptHits})`);
  const controlFails = k.wrongBadge > 0 && k.wrongCubes > 0;
  say(controlFails, `CONTROL ${gpu}: plain merged cubes with no badge (FEVERLINE_TEST_PLAIN_CUBES=1) misread: badges ${k.wrongBadge} of ${k.total} wrong, cube counts ${k.wrongCubes} of ${k.total} wrong`);
}
process.exit(failed ? 1 : 0);
