// Lantern Harbor reads at the table camera: luminance and contrast measured on native-scale frames through romdev, on
// GL and WebGPU. The game reports where things are on screen this frame (game.look_px, view.h LOOK_*), so every
// number is taken where the thing really is:
//
//   frame       mean L* (CIE lightness, 0 black .. 100 white) and its spread (the standard deviation of L*)
//   board       seat 1's board: median L* of its face
//   piece       a barrel and a townsfolk resting on seat 1's board, a barrel in a moored ship's hold: the WCAG contrast
//               ratio of the piece (a disc at its centre) against what it sits on (a ring round it); a plot tile's face (as big
//               as its cell) against the board's face (its median)
//   boat        a moored ship's fore deck against the water round the ship (WCAG ratio)
//   plate       seat 1's name plate: its text (the 6% of pixels farthest from the panel) against the panel (median)
//   prompt      the prompt line the same way
//   seat inks   every seat colour the HUD draws as text or a frame, against the panel it sits on (computed: 4.5:1
//               for text under 24 px, 3:1 at 24 px and up and for a frame)
//
// Frames: the self-playing cart (four seats) mid-game, a three-seat match mid-game, and the title (frame mean only).
// Every frame and a 4K close-up of the boats (native-scale crop) are written to out/gate/lanternharbor-look.
// CONTROL that must fail: the same four-seat frame with the old dusk lighting (LANTERNHARBOR_LOOK=dusk).
//
//   node tests/lanternharbor-look.mjs [--gpu gl|webgpu|gl,webgpu] [--report]    (--report: numbers only, no limits)
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { gpusArg, openCart, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

if (!process.env.CW_GPU_SUITE_INNER && !process.argv.includes('--measure')) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lanternharbor-look', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const REPORT = process.argv.includes('--report');
const OUT = join(ROOT, 'out', 'gate', 'lanternharbor-look');
mkdirSync(OUT, { recursive: true });

// the limits a readable table meets (the old dusk look fails them)
const LIMIT = { frameL: 42, spreadL: 14, boardL: 50, piece: 2.0, boat: 2.0, text: 4.5, titleL: 30 };
const ROWS = ['board', 'plate', 'boat', 'barrel', 'plot', 'folk', 'prompt', 'ferry', 'deck', 'hold', 'canvas'];

// ── colour maths ──
const lin = (c) => { c /= 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; };
const LIN = Array.from({ length: 256 }, (_, i) => lin(i));
const Yof = (im, x, y) => { const i = (y * im.w + x) * 4; return 0.2126 * LIN[im.rgba[i]] + 0.7152 * LIN[im.rgba[i + 1]] + 0.0722 * LIN[im.rgba[i + 2]]; };
const Lstar = (Y) => (Y > 216 / 24389 ? 116 * Math.cbrt(Y) - 16 : Y * 24389 / 27);
const ratio = (a, b) => (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
const median = (v) => { const s = [...v].sort((a, b) => a - b); return s.length ? s[s.length >> 1] : NaN; };
const mean = (v) => v.reduce((a, b) => a + b, 0) / v.length;
const hexY = (h) => 0.2126 * LIN[h >> 16 & 255] + 0.7152 * LIN[h >> 8 & 255] + 0.0722 * LIN[h & 255];

function pixels(im, test) { /* Y of every pixel inside the screen that test(x, y) accepts (bounded by its box) */
  const out = [];
  const [x0, y0, x1, y1] = test.box.map(Math.round); /* whole pixels: a fractional index reads nothing */
  for (let y = Math.max(0, y0); y < Math.min(im.h, y1); y++)
    for (let x = Math.max(0, x0); x < Math.min(im.w, x1); x++) if (test(x, y)) out.push(Yof(im, x, y));
  return out;
}
const rectT = (x, y, w, h) => Object.assign(() => true, { box: [x, y, x + w, y + h] });
const discT = (cx, cy, r0, r1) => Object.assign((x, y) => { const d = Math.hypot(x - cx, y - cy); return d >= r0 && d < r1; }, { box: [Math.floor(cx - r1), Math.floor(cy - r1), Math.ceil(cx + r1), Math.ceil(cy + r1)] });

function frameStats(im) {
  const L = [];
  for (let y = 0; y < im.h; y += 2) for (let x = 0; x < im.w; x += 2) L.push(Lstar(Yof(im, x, y)));
  const m = mean(L);
  return { meanL: m, spreadL: Math.sqrt(mean(L.map((v) => (v - m) ** 2))) };
}
function pieceRatio(im, row) { /* a piece's disc against the ring of what it sits on */
  const [cx, cy, r] = row;
  if (!(cx >= 0) || !(r > 1)) return null;
  const inner = mean(pixels(im, discT(cx, cy, 0, r * 0.8))), ring = median(pixels(im, discT(cx, cy, r * 1.5, r * 2.2)));
  return ratio(inner, ring);
}
function textRatio(im, row) { /* the text against its panel: the 6% of pixels farthest from the panel's median */
  const [x, y, w, h] = row;
  if (!(x >= 0) || !(w >= 8)) return null;
  const v = pixels(im, rectT(x + 3, y + 3, w - 6, h - 6)), p = median(v);
  const far = [...v].sort((a, b) => Math.abs(b - p) - Math.abs(a - p)).slice(0, Math.max(8, Math.floor(v.length * 0.06)));
  return ratio(mean(far), p);
}
function boatRatio(im, row, deck) { /* the deck (the fore deck's patch when the game reports one, else the box's middle) against the water just above and below the boat's box */
  const [x, y, w, h] = row;
  if (!(x >= 0) || !(w >= 8)) return null;
  const hull = deck && deck[0] >= 0 ? median(pixels(im, rectT(deck[0] + 1, deck[1] + 1, Math.max(2, deck[2] - 2), Math.max(2, deck[3] - 2))))
    : median(pixels(im, rectT(x + Math.floor(w * 0.3), y + Math.floor(h * 0.35), Math.floor(w * 0.4), Math.max(2, Math.floor(h * 0.3)))));
  const band = Math.max(4, Math.floor(h * 0.25));
  const water = median([...pixels(im, rectT(x, y - band - 2, w, band)), ...pixels(im, rectT(x, y + h + 2, w, band))]);
  return ratio(hull, water);
}

// untilPrompt: step on in ranges of 10 frames (at most 300) until the prompt line shows: when the CPUs act depends on
// the seats' layout (they steer by the screen), so a fixed frame may land between turns
async function capture(app, gpu, frame, tag, env = '', untilPrompt = false) {
  const h = await openCart(app, { gpu, seed: 1, tag: `look-${tag}-${gpu}` });
  const file = join(OUT, `${gpu}-${tag}.png`);
  try {
    if (env) await h.command(`env ${env}`);
    /* the frames to ${frame} in one request with the fields read at its end (tests/lib/look.mjs), then the prompt's wait as
     * one input({op:'policy'}) looking now and every 10 frames, 30 at most */
    const d = await looker(h, ['game.look_px', 'game.players', 'game.round']);
    await d.step(frame - h.frame);
    const PROMPT = ROWS.indexOf('prompt') * 4;
    if (untilPrompt) await d.until(`(s, F) => (F['game.look_px'] || [])[${PROMPT}] >= 0`, { every: 10, limit: 300 });
    await h.shot(file);
    const st = d.F;
    const c = { file, look: st['game.look_px'] || [], players: st['game.players'], round: st['game.round'] };
    writeFileSync(file.replace(/\.png$/, '.json'), JSON.stringify(c));
    return { ...c, im: readImage(file) };
  } finally { await h.close(); }
}

function measure(c) {
  /* the rows are in canvas pixels; the screenshot may be drawn larger */
  const ci = ROWS.indexOf('canvas') * 4, cw = c.look?.[ci];
  if (!(cw > 0)) throw new Error(`${c.file}: the game reported no canvas size (game.look_px)`);
  const k = c.im.w / cw;
  const row = (name) => { const i = ROWS.indexOf(name); const r = (c.look || []).slice(i * 4, i * 4 + 4); return r[0] < 0 ? r : name === 'barrel' || name === 'plot' || name === 'folk' || name === 'hold' ? [r[0] * k, r[1] * k, r[2] * k, r[3]] : r.map((v) => v * k); };
  const f = frameStats(c.im);
  const b = row('board');
  const boardY = b[0] >= 0 ? median(pixels(c.im, rectT(b[0] + 4, b[1] + 4, b[2] - 8, b[3] - 8))) : null;
  const p = row('plot'); /* a plot tile is as big as the cell it lies in: its face against the board's face, not a ring of its neighbours */
  const m = { ...f, boardL: boardY == null ? null : Lstar(boardY),
    barrel: pieceRatio(c.im, row('barrel')), plot: p[0] >= 0 && boardY != null ? ratio(median(pixels(c.im, discT(p[0], p[1], 0, p[2] * 0.8))), boardY) : null, folk: pieceRatio(c.im, row('folk')),
    boat: boatRatio(c.im, row('boat'), row('deck')), hold: pieceRatio(c.im, row('hold')), plate: textRatio(c.im, row('plate')), prompt: textRatio(c.im, row('prompt')) };
  return m;
}
const fmt = (m) => Object.entries(m).map(([k, v]) => `${k} ${v == null ? '-' : v.toFixed(2)}`).join('  ');

// the 4K close-up of the harbour: the boats at native scale, cropped round boat 1 (the canvas is the 4K frame)
async function closeUp(gpu, app, frame) {
  const h = await openCart(app, { gpu, seed: null, tag: `look-close-${gpu}`, load: { preferredSize: { width: 3840, height: 2160 } } });
  const file = join(OUT, `${gpu}-harbour-4k.png`);
  try {
    await h.command('env LANTERNHARBOR_SEED=1 BK_NO_HUD=1');
    await h.step(frame - h.frame);
    await h.shot(file);
  } finally { await h.close(); }
  const im = readImage(file);
  const x0 = Math.floor(im.w * 0.08), y0 = Math.floor(im.h * 0.08), w = Math.floor(im.w * 0.84), hh = Math.floor(im.h * 0.22);
  const crop = new Uint8Array(w * hh * 4);
  for (let y = 0; y < hh; y++) crop.set(im.rgba.subarray(((y0 + y) * im.w + x0) * 4, ((y0 + y) * im.w + x0 + w) * 4), y * w * 4);
  writePng(join(OUT, `${gpu}-boats-native.png`), w, hh, crop);
  return file;
}

// --measure <frame.png> <rows.json>: the numbers of one saved frame (rows from a capture's .json; a frame of the old
// look measured with the rows of the same table and frame drawn by this build)
const mi = process.argv.indexOf('--measure');
if (mi > 0) {
  const look = JSON.parse(readFileSync(process.argv[mi + 2], 'utf8')).look;
  console.log(fmt(measure({ file: process.argv[mi + 1], im: readImage(process.argv[mi + 1]), look })));
  process.exit(0);
}

let failed = 0;
const check = (ok, msg) => { if (REPORT) { console.log(`info ${msg}`); return; } console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const passes = (m) => m.meanL >= LIMIT.frameL && m.spreadL >= LIMIT.spreadL && m.boardL >= LIMIT.boardL && [m.barrel, m.plot, m.folk].every((v) => v != null && v >= LIMIT.piece)
  && (m.boat == null || m.boat >= LIMIT.boat) && (m.hold == null || m.hold >= LIMIT.piece) && m.plate >= LIMIT.text && (m.prompt == null || m.prompt >= LIMIT.text);
const results = {};

// seat inks: the HUD draws seat colours as the cursor frame on the table and as plate dots; text in a seat colour sits
// on the dark plate panel. (boardkit bk_seat_color; the panel colour is view.c's plate.)
const SEATS = [0xe33b2e, 0x2b6fe8, 0x2fb350, 0xf5c21b], PANEL = 0x12101a;
for (const [i, s] of SEATS.entries()) {
  const r = ratio(hexY(s), hexY(PANEL));
  check(r >= 3, `seat ${i + 1} colour #${s.toString(16)} on the plate panel: ${r.toFixed(2)}:1 (3:1 for a frame or text of 24 px and up)`);
}

for (const gpu of gpusArg(process.argv)) {
  const four = await capture('lanternharbor_auto', gpu, 2100, 'four-seats');
  const three = await capture('lanternharbor', gpu, 1900, 'three-seats', 'LANTERNHARBOR_SEATS=c1,c1,c1 LANTERNHARBOR_SEED=1 LANTERNHARBOR_FAST=1', true);
  const title = await capture('lanternharbor', gpu, 400, 'title');
  const dusk = await capture('lanternharbor_auto', gpu, 2100, 'four-seats-dusk-control', 'LANTERNHARBOR_LOOK=dusk');
  await closeUp(gpu, 'lanternharbor_auto', 2100);
  const m4 = measure(four), m3 = measure(three), mt = frameStats(title.im), md = measure(dusk);
  results[gpu] = { four: m4, three: m3, title: mt, duskControl: md };
  console.log(`${gpu} four seats (round ${four.round}):  ${fmt(m4)}`);
  console.log(`${gpu} three seats (${three.players} players, round ${three.round}): ${fmt(m3)}`);
  console.log(`${gpu} title: ${fmt(mt)}`);
  console.log(`${gpu} dusk control: ${fmt(md)}`);
  for (const [name, m] of [['four seats', m4], ['three seats', m3]]) {
    check(m.meanL >= LIMIT.frameL, `${gpu} ${name}: frame mean L* ${m.meanL.toFixed(1)} (>= ${LIMIT.frameL})`);
    check(m.spreadL >= LIMIT.spreadL, `${gpu} ${name}: frame spread ${m.spreadL.toFixed(1)} (>= ${LIMIT.spreadL})`);
    check(m.boardL != null && m.boardL >= LIMIT.boardL, `${gpu} ${name}: board L* ${m.boardL?.toFixed(1)} (>= ${LIMIT.boardL})`);
    for (const k of ['barrel', 'plot', 'folk']) check(m[k] != null && m[k] >= LIMIT.piece, `${gpu} ${name}: ${k} against what it sits on ${m[k]?.toFixed(2)}:1 (>= ${LIMIT.piece})`);
    /* the ships sail in and out: a frame where none is moored (or none has a load) has no boat or hold to measure */
    if (m.hold != null) check(m.hold >= LIMIT.piece, `${gpu} ${name}: a barrel in a ship's hold against the hold ${m.hold.toFixed(2)}:1 (>= ${LIMIT.piece})`);
    if (m.boat != null) check(m.boat >= LIMIT.boat, `${gpu} ${name}: a moored ship's deck against the water ${m.boat.toFixed(2)}:1 (>= ${LIMIT.boat})`);
    check(m.plate != null && m.plate >= LIMIT.text, `${gpu} ${name}: plate text ${m.plate?.toFixed(2)}:1 (>= ${LIMIT.text})`);
    if (m.prompt != null) check(m.prompt >= LIMIT.text, `${gpu} ${name}: prompt text ${m.prompt?.toFixed(2)}:1 (>= ${LIMIT.text})`);
  }
  check([m4, m3].some((m) => m.prompt != null), `${gpu}: a prompt line was measured (a computer's turn shows none)`);
  check([m4, m3].some((m) => m.boat != null) && [m4, m3].some((m) => m.hold != null), `${gpu}: a moored ship and a loaded hold were measured (boat ${m4.boat ?? m3.boat ?? 'none'}, hold ${m4.hold ?? m3.hold ?? 'none'})`);
  check(three.players === 3, `${gpu}: the three-seat frame has three players (${three.players})`);
  check(mt.meanL >= LIMIT.titleL, `${gpu} title: frame mean L* ${mt.meanL.toFixed(1)} (>= ${LIMIT.titleL})`);
  check(!passes(md), `CONTROL ${gpu}: the old dusk lighting fails the limits (frame L* ${md.meanL.toFixed(1)}, board L* ${md.boardL?.toFixed(1)})`);
}
writeFileSync(join(OUT, 'look.json'), JSON.stringify(results, null, 1));
process.exit(failed ? 1 : 0);
