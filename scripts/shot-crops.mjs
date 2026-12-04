#!/usr/bin/env node
// shot-crops.mjs: no launcher screenshot cuts a text or a piece of the HUD with its frame edge. Each game's art tool
// (games/<game>/tools/make-art.sh or make-cart-art.sh) cuts its screenshots out of 4K frames
// (`crop <frame> <W>x<H>+<X>+<Y> shot-N.jpg`, or a whole frame resized); scripts/art-shots.mjs with ART_TEXTS=1 writes
// beside each frame every text the HUD drew on it (the kit's text audit, bk_audit.h: <frame>.png.texts.json) and the
// same moment with the HUD hidden (<frame>.png.nohud.png). The pixels that differ between the two, gathered into
// connected pieces, are the HUD's panels, bars, buttons and tooltips. A text or a piece is cut when it meets the crop
// but is not inside it. The README screenshot (docs/screenshots/<game>.jpg) is a smaller copy of one of these shots,
// so it is covered too.
//
//   node scripts/shot-crops.mjs <game> [...]          report every cut, exit 1 on any
//   node scripts/shot-crops.mjs <game> [...] --fix    move each failing crop to the nearest one that cuts nothing and
//                                                     keeps its edges CLEAR px from every text and piece (the same 16:9
//                                                     shape; the same size first, keeping at least 80% of the old cut,
//                                                     then larger, up to the whole frame) and rewrite the art tool's line
//
// Words painted on the table's own pieces (card faces, tiles) are not HUD: look at each shot for those.
// CONTROL: --control checks Bottleworks' shot-1 cut from before this check (2560x1440+940+300 of the person frame),
// which halves the seat panels along its top edge: it must be reported cut.
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const FIX = argv.includes('--fix');
const CONTROL = argv.includes('--control');
const games = argv.filter((a) => !a.startsWith('--'));
const PAD = 4; // pixels of the 4K frame around a text's box (its outline)
const CLEAR = 40; // --fix: a new edge keeps this far from any text or HUD piece, in or out
const CELL = 8, DIFF = 40, GROW = 2, MIN_CELLS = 6; // the HUD mask: 8 px cells, a channel off by 40, grown 2 cells

/* the crops an art tool makes: [{line, frame, w, h, x, y, out, whole}] */
function crops(game) {
  const dir = join(ROOT, 'games', game, 'tools');
  const file = ['make-art.sh', 'make-cart-art.sh'].map((f) => join(dir, f)).find(existsSync);
  if (!file) throw new Error(`${game}: no art tool`);
  const src = readFileSync(file, 'utf8');
  const list = [];
  for (const m of src.matchAll(/^crop (\S+) (\d+)x(\d+)\+(\d+)\+(\d+) (shot-\d+\.jpg)/gm))
    list.push({ line: m[0], frame: m[1], w: +m[2], h: +m[3], x: +m[4], y: +m[5], out: m[6] });
  for (const m of src.matchAll(/^convert "\$OUT\/(\S+)\.png" -resize 1920x1080! .*"\$ART\/(shot-\d+\.jpg)"/gm))
    list.push({ line: m[0], frame: m[1], whole: true, out: m[2] });
  return { file, list };
}

/* the HUD's pieces: where the frame and its HUD-less twin differ, as connected boxes */
function hudPieces(a, b) {
  if (a.w !== b.w || a.h !== b.h) throw new Error('the HUD-less frame has another size');
  const cw = Math.ceil(a.w / CELL), ch = Math.ceil(a.h / CELL), on = new Uint8Array(cw * ch);
  for (let y = 0; y < a.h; y += 2)
    for (let x = 0; x < a.w; x += 2) {
      const i = 4 * (y * a.w + x);
      if (Math.abs(a.rgba[i] - b.rgba[i]) > DIFF || Math.abs(a.rgba[i + 1] - b.rgba[i + 1]) > DIFF || Math.abs(a.rgba[i + 2] - b.rgba[i + 2]) > DIFF)
        on[((y / CELL) | 0) * cw + ((x / CELL) | 0)] = 1;
    }
  const seen = new Uint8Array(cw * ch), out = [];
  for (let s = 0; s < cw * ch; s++) {
    if (!on[s] || seen[s]) continue;
    let x0 = cw, y0 = ch, x1 = 0, y1 = 0, n = 0;
    const st = [s];
    seen[s] = 1;
    while (st.length) {
      const c = st.pop(), cx = c % cw, cy = (c / cw) | 0;
      n++, x0 = Math.min(x0, cx), y0 = Math.min(y0, cy), x1 = Math.max(x1, cx), y1 = Math.max(y1, cy);
      for (let dy = -GROW; dy <= GROW; dy++)
        for (let dx = -GROW; dx <= GROW; dx++) {
          const nx = cx + dx, ny = cy + dy;
          if (nx < 0 || ny < 0 || nx >= cw || ny >= ch) continue;
          const k = ny * cw + nx;
          if (on[k] && !seen[k]) seen[k] = 1, st.push(k);
        }
    }
    if (n >= MIN_CELLS) out.push({ t: `HUD piece ${(x1 - x0 + 1) * CELL}x${(y1 - y0 + 1) * CELL} at ${x0 * CELL},${y0 * CELL}`, x0: x0 * CELL, y0: y0 * CELL, x1: Math.min(a.w, (x1 + 1) * CELL), y1: Math.min(a.h, (y1 + 1) * CELL) });
  }
  return out;
}

/* the texts and HUD pieces of a frame, in its pixels */
function items(game, frame) {
  const png = join(ROOT, 'out', 'art', game, `${frame}.png`);
  for (const f of [png, png + '.texts.json', png + '.nohud.png'])
    if (!existsSync(f)) throw new Error(`${game}: no ${f.slice(ROOT.length + 1)} (ART_TEXTS=1 scripts/art-shots.mjs)`);
  const img = readImage(png), W = img.w, H = img.h;
  const a = JSON.parse(readFileSync(png + '.texts.json', 'utf8'));
  if (a.dropped) throw new Error(`${game} ${frame}: the audit dropped ${a.dropped} texts`);
  const t = a.texts.filter((e) => !e.covered && e.c[3] >= 0.25 && e.t.trim()).map((e) => ({
    t: `"${e.t.slice(0, 28)}"`, x0: Math.max(0, e.box[0] * W - PAD), y0: Math.max(0, e.box[1] * H - PAD), x1: Math.min(W, e.box[2] * W + PAD), y1: Math.min(H, e.box[3] * H + PAD),
  })).filter((e) => e.x1 > e.x0 && e.y1 > e.y0);
  return { W, H, t: t.concat(hudPieces(img, readImage(png + '.nohud.png'))) };
}

const cut = (c, t) => t.filter((e) => e.x1 > c.x && e.x0 < c.x + c.w && e.y1 > c.y && e.y0 < c.y + c.h && // meets the crop
  !(e.x0 >= c.x && e.x1 <= c.x + c.w && e.y0 >= c.y && e.y1 <= c.y + c.h)); // but is not inside it
const overlap = (a, b) => Math.max(0, Math.min(a.x + a.w, b.x + b.w) - Math.max(a.x, b.x)) * Math.max(0, Math.min(a.y + a.h, b.y + b.h) - Math.max(a.y, b.y));
/* every item well inside the crop or well outside it (an edge on the frame's own border needs no room) */
const clear = (c, W, H, t) => t.every((e) => {
  const inside = e.x0 >= c.x + (c.x > 0 ? CLEAR : 0) && e.y0 >= c.y + (c.y > 0 ? CLEAR : 0) &&
    e.x1 <= c.x + c.w - (c.x + c.w < W ? CLEAR : 0) && e.y1 <= c.y + c.h - (c.y + c.h < H ? CLEAR : 0);
  const outside = e.x1 <= c.x - CLEAR || e.x0 >= c.x + c.w + CLEAR || e.y1 <= c.y - CLEAR || e.y0 >= c.y + c.h + CLEAR;
  return inside || outside;
});
function nearest(c, W, H, t) {
  let best = null;
  for (let w = c.w; w < W + 64; w += 64) {
    if (w > W) w = W; // the whole frame last
    const h = Math.round((w * 9) / 16);
    if (h > H) break;
    for (let y = 0; y <= H - h; y += 8)
      for (let x = 0; x <= W - w; x += 8) {
        const k = { x, y, w, h };
        if (overlap(k, c) < 0.8 * c.w * c.h) continue;
        const score = Math.abs(x + w / 2 - (c.x + c.w / 2)) + Math.abs(y + h / 2 - (c.y + c.h / 2));
        if (best && score >= best.score) continue;
        if (clear(k, W, H, t)) best = { ...k, score };
      }
    if (best) return best.w >= 0.9 * W ? { x: 0, y: 0, w: W, h: H } : best; // the smallest clean cut (nearly whole: whole)
  }
  return null;
}

let bad = 0;
if (CONTROL) {
  const { t } = items('bottleworks', 'person');
  const n = cut({ x: 940, y: 300, w: 2560, h: 1440 }, t).length;
  console.log(n ? `CONTROL Bottleworks' old shot-1 cut: ${n} texts and HUD pieces cut, caught` : `FAIL CONTROL Bottleworks' old shot-1 cut cuts nothing`);
  process.exit(n ? 0 : 1);
}
for (const game of games) {
  const { file, list } = crops(game);
  let src = readFileSync(file, 'utf8');
  if (!list.length) { console.log(`FAIL ${game}: no crops found in ${file}`); bad++; continue; }
  for (const c of list) {
    const { W, H, t } = items(game, c.frame);
    const k = c.whole ? { x: 0, y: 0, w: W, h: H } : c;
    const hit = cut(k, t);
    if (!hit.length) { console.log(`ok   ${game} ${c.out}: ${c.whole ? 'the whole frame' : `${c.w}x${c.h}+${c.x}+${c.y}`}, nothing cut (${t.length} texts and HUD pieces)`); continue; }
    const words = hit.slice(0, 3).map((e) => e.t).join(', ');
    if (!FIX || c.whole) { bad++; console.log(`FAIL ${game} ${c.out}: ${hit.length} cut by the frame edge: ${words}`); continue; }
    const n = nearest(c, W, H, t);
    if (!n) { bad++; console.log(`FAIL ${game} ${c.out}: ${hit.length} cut (${words}) and no clean crop near it`); continue; }
    const line = c.line.replace(`${c.w}x${c.h}+${c.x}+${c.y}`, `${n.w}x${n.h}+${n.x}+${n.y}`);
    src = src.replace(c.line, line);
    console.log(`fixed ${game} ${c.out}: ${c.w}x${c.h}+${c.x}+${c.y} -> ${n.w}x${n.h}+${n.x}+${n.y} (was cutting ${words})`);
  }
  if (FIX) writeFileSync(file, src);
}
process.exit(bad ? 1 : 0);
