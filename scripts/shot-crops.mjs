#!/usr/bin/env node
// shot-crops.mjs: no launcher screenshot cuts a text or a piece of the HUD with its frame edge. Each game's art tool
// (games/<game>/tools/make-art.sh or make-cart-art.sh) cuts its screenshots out of 4K frames
// (`crop <frame> <W>x<H>+<X>+<Y> shot-N.jpg`, or a whole frame resized); scripts/art-shots.mjs with ART_TEXTS=1 writes
// beside each frame every text the HUD drew on it (the kit's text audit, bk_audit.h: <frame>.png.texts.json) and the
// same moment with the HUD hidden (<frame>.png.nohud.png). The pixels that differ between the two, gathered into
// connected pieces, are the HUD's panels, bars, buttons and tooltips. A text or a piece is cut when it meets the crop
// but is not inside it. The README screenshot (docs/screenshots/<game>.jpg) is a smaller copy of one of these shots,
// so it is covered too.
// Each shot is also cut close around one thing, so its words read at a third of 1920x1080 (a phone's view): a crop is
// at most TIGHT (2/3) of its frame's width (2560 of a 4K frame), and a whole frame is too wide. A crop line may name
// its focus, the part of the frame the shot is about, in its comment as `focus=<W>x<H>+<X>+<Y>`: the crop must hold it.
// Where the focus is one HUD panel too tall for such a crop, the comment says `wide=<why>` and the crop may be up to
// WIDE (4/5) of the frame's width.
//
//   node scripts/shot-crops.mjs <game> [...]          report every cut, too wide crop or focus left out; exit 1 on any
//   node scripts/shot-crops.mjs <game> [...] --fix    move each failing crop to the tightest 16:9 cut, from half the
//                                                     frame's width up to TIGHT, that holds its focus (no focus named: the
//                                                     old crop's centre) and keeps its edges CLEAR px from every text and
//                                                     piece (whole inside or whole outside), centred as near the focus as
//                                                     it can be, and rewrite the art tool's line. Where none is clean
//                                                     and the art tool has trim(), the line becomes a trim line (below).
//   node scripts/shot-crops.mjs --trim <frame.png> <WxH+X+Y> <out.png>
//                                                     a trim line's cut: the crop with every text and HUD piece its edge
//                                                     would cut left out (the HUD-less twin's pixels there: a map's place
//                                                     names near the edge, a seat panel half in). A trim may leave out
//                                                     nothing in its focus, and no text on a bar (the bar stays).
//
// A crop of `<frame>.png.nohud` cuts the frame's HUD-less twin: the HUD hidden for that shot, where the HUD is not what
// it is about. Words painted on the table's own pieces (card faces, tiles) are not HUD: look at each shot for those.
// CONTROL: --control checks Bottleworks' shot-1 cut from before this check (2560x1440+940+300 of the person frame),
// which halves the seat panels along its top edge: it must be reported cut; and the whole person frame, which must be
// reported too wide.
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const FIX = argv.includes('--fix');
const CONTROL = argv.includes('--control');
const TRIM = argv.includes('--trim');
const games = argv.filter((a) => !a.startsWith('--'));
const PAD = 4; // pixels of the 4K frame around a text's box (its outline)
const CLEAR = 6; // --fix: a new edge keeps this far from any text or HUD piece, in or out
const TRIM_GROW = 8; // --trim: px around a left-out box (its outline and shadow) also taken from the HUD-less twin
const TIGHT = 2 / 3; // the widest crop, as a share of the frame's width
const WIDE = 4 / 5; // the widest crop of a line that says wide=<why>
const BAND_ROWS = 4; // a band is at least this many cells high
const BAND = 0.9; // a row of HUD cells this share of the frame's width wide is part of a band
const CELL = 8, DIFF = 40, GROW = 1, MIN_CELLS = 6, OPEN = 2; // the HUD mask: 8 px cells, a channel off by 40, neighbours joined; solid: opened by 2 cells

/* the crops an art tool makes: [{line, frame, w, h, x, y, out, whole}] */
function crops(game) {
  const dir = join(ROOT, 'games', game, 'tools');
  const file = ['make-art.sh', 'make-cart-art.sh'].map((f) => join(dir, f)).find(existsSync);
  if (!file) throw new Error(`${game}: no art tool`);
  const src = readFileSync(file, 'utf8');
  const list = [];
  for (const m of src.matchAll(/^(crop|trim) (\S+) (\d+)x(\d+)\+(\d+)\+(\d+) (shot-\d+\.jpg)(.*)$/gm)) {
    const f = /focus=(\d+)x(\d+)\+(\d+)\+(\d+)/.exec(m[8]);
    list.push({ line: m[0], trim: m[1] === 'trim', frame: m[2], w: +m[3], h: +m[4], x: +m[5], y: +m[6], out: m[7],
      focus: f ? { x: +f[3], y: +f[4], w: +f[1], h: +f[2] } : null, tight: /wide=/.test(m[8]) ? WIDE : TIGHT });
  }
  for (const m of src.matchAll(/^convert "\$OUT\/(\S+)\.png" -resize 1920x1080! .*"\$ART\/(shot-\d+\.jpg)"/gm))
    list.push({ line: m[0], frame: m[1], whole: true, out: m[2] });
  return { file, list };
}

/* the HUD's pieces: where the frame and its HUD-less twin differ, as connected boxes. A bar across the whole frame
   (rows of cells that differ in one unbroken run over at least BAND of its width: the prompt bar along the foot,
   not a row of seat panels with gaps between them) is a band: a crop holds
   all of its height or none of it, and its sides may run through it as they run through the table (no close crop
   could hold an edge-to-edge bar whole); what stands out of it (a tooltip above the bar) is a piece of its own. Each piece
   keeps its cells. */
function hudPieces(a, b) {
  if (a.w !== b.w || a.h !== b.h) throw new Error('the HUD-less frame has another size');
  const cw = Math.ceil(a.w / CELL), ch = Math.ceil(a.h / CELL), on = new Uint8Array(cw * ch);
  for (let y = 0; y < a.h; y += 2)
    for (let x = 0; x < a.w; x += 2) {
      const i = 4 * (y * a.w + x);
      if (Math.abs(a.rgba[i] - b.rgba[i]) > DIFF || Math.abs(a.rgba[i + 1] - b.rgba[i + 1]) > DIFF || Math.abs(a.rgba[i + 2] - b.rgba[i + 2]) > DIFF)
        on[((y / CELL) | 0) * cw + ((x / CELL) | 0)] = 1;
    }
  const out = [];
  const run = (cy) => { let best = 0, n = 0; for (let cx = 0; cx < cw; cx++) n = on[cy * cw + cx] ? n + 1 : 0, best = Math.max(best, n); return best; };
  for (let cy = 0; cy < ch; cy++) {
    if (run(cy) < BAND * cw) continue;
    let y1 = cy;
    while (y1 + 1 < ch && run(y1 + 1) >= BAND * cw) y1++;
    for (let y = cy; y <= y1; y++) on.fill(0, y * cw, (y + 1) * cw); // (a thin one still parts what is above from below)
    if (y1 - cy + 1 < BAND_ROWS) { cy = y1; continue; } // a few rows only: the aligned edges of a row of panels, not a bar
    out.push({ t: `HUD band across the frame, ${(y1 - cy + 1) * CELL} high at y ${cy * CELL}`, band: true, x0: 0, y0: cy * CELL, x1: a.w, y1: Math.min(a.h, (y1 + 1) * CELL) });
    cy = y1;
  }
  // the solid parts (the mask opened by OPEN cells: panels, tooltips) and the thin rest (lines, shadows, small marks)
  // are pieces apart, so a shadow touching a tooltip does not make one piece of it and its neighbours
  const morph = (src, keep) => { // erode (keep = 1: every cell around on) or dilate (keep = 0: any cell around on)
    const dst = new Uint8Array(cw * ch);
    for (let cy = 0; cy < ch; cy++)
      for (let cx = 0; cx < cw; cx++) {
        let v = keep;
        for (let dy = -OPEN; dy <= OPEN && v === keep; dy++)
          for (let dx = -OPEN; dx <= OPEN; dx++) {
            const nx = cx + dx, ny = cy + dy, o = nx >= 0 && ny >= 0 && nx < cw && ny < ch && src[ny * cw + nx];
            if (keep ? !o : o) { v = 1 - keep; break; }
          }
        dst[cy * cw + cx] = v;
      }
    return dst;
  };
  const solid = morph(morph(on, 1), 0);
  for (let i = 0; i < on.length; i++) solid[i] &= on[i];
  const rest = on.map((v, i) => v & (1 - solid[i]));
  for (const m of [solid, rest]) {
    const seen = new Uint8Array(cw * ch);
    for (let s = 0; s < cw * ch; s++) {
      if (!m[s] || seen[s]) continue;
      let x0 = cw, y0 = ch, x1 = 0, y1 = 0, n = 0;
      const st = [s], cells = [];
      seen[s] = 1;
      while (st.length) {
        const c = st.pop(), cx = c % cw, cy = (c / cw) | 0;
        cells.push(c), n++, x0 = Math.min(x0, cx), y0 = Math.min(y0, cy), x1 = Math.max(x1, cx), y1 = Math.max(y1, cy);
        for (let dy = -GROW; dy <= GROW; dy++)
          for (let dx = -GROW; dx <= GROW; dx++) {
            const nx = cx + dx, ny = cy + dy;
            if (nx < 0 || ny < 0 || nx >= cw || ny >= ch) continue;
            const k = ny * cw + nx;
            if (m[k] && !seen[k]) seen[k] = 1, st.push(k);
          }
      }
      if (n >= MIN_CELLS) out.push({ t: `HUD piece ${(x1 - x0 + 1) * CELL}x${(y1 - y0 + 1) * CELL} at ${x0 * CELL},${y0 * CELL}`, x0: x0 * CELL, y0: y0 * CELL, x1: Math.min(a.w, (x1 + 1) * CELL), y1: Math.min(a.h, (y1 + 1) * CELL), cells, cw });
    }
  }
  return out;
}

/* the texts and HUD pieces of a frame, in its pixels */
function items(game, frame, png = join(ROOT, 'out', 'art', game, `${frame}.png`)) {
  if (frame.endsWith('.png.nohud')) { // a shot of the HUD-less twin (crop <frame>.png.nohud ...): no HUD to cut
    if (!existsSync(png)) throw new Error(`${game}: no ${png.slice(ROOT.length + 1)} (ART_TEXTS=1 scripts/art-shots.mjs)`);
    const img = readImage(png);
    return { W: img.w, H: img.h, t: [], img, bare: img };
  }
  for (const f of [png, png + '.texts.json', png + '.nohud.png'])
    if (!existsSync(f)) throw new Error(`${game}: no ${f.slice(ROOT.length + 1)} (ART_TEXTS=1 scripts/art-shots.mjs)`);
  const img = readImage(png), W = img.w, H = img.h;
  const a = JSON.parse(readFileSync(png + '.texts.json', 'utf8'));
  if (a.dropped) throw new Error(`${game} ${frame}: the audit dropped ${a.dropped} texts`);
  const t = a.texts.filter((e) => !e.covered && e.c[3] >= 0.25 && e.t.trim()).map((e) => ({
    t: `"${e.t.slice(0, 28)}"`, x0: Math.max(0, e.box[0] * W - PAD), y0: Math.max(0, e.box[1] * H - PAD), x1: Math.min(W, e.box[2] * W + PAD), y1: Math.min(H, e.box[3] * H + PAD),
  })).filter((e) => e.x1 > e.x0 && e.y1 > e.y0);
  const bare = readImage(png + '.nohud.png');
  return { W, H, t: t.concat(hudPieces(img, bare)), img, bare };
}

const cut = (c, t) => t.filter((e) => e.x1 > c.x && e.x0 < c.x + c.w && e.y1 > c.y && e.y0 < c.y + c.h && // meets the crop
  !((e.band || (e.x0 >= c.x && e.x1 <= c.x + c.w)) && e.y0 >= c.y && e.y1 <= c.y + c.h)); // but is not inside it (a band: its height)
/* every item well inside the crop or well outside it (an edge on the frame's own border needs no room) */
const clear = (c, W, H, t) => t.every((e) => {
  const inside = (e.band || (e.x0 >= c.x + (c.x > 0 ? CLEAR : 0) && e.x1 <= c.x + c.w - (c.x + c.w < W ? CLEAR : 0))) &&
    e.y0 >= c.y + (c.y > 0 ? CLEAR : 0) && e.y1 <= c.y + c.h - (c.y + c.h < H ? CLEAR : 0);
  const outside = e.x1 <= c.x - CLEAR || e.x0 >= c.x + c.w + CLEAR || e.y1 <= c.y - CLEAR || e.y0 >= c.y + c.h + CLEAR;
  return inside || outside;
});
const holds = (c, f) => f.x >= c.x && f.y >= c.y && f.x + f.w <= c.x + c.w && f.y + f.h <= c.y + c.h;
/* what a trim of crop k leaves out: what its edge cuts, whatever lies inside a cut piece (a panel goes whole, with
   its words), every small piece that meets a cut text (the bits of its plate, no larger than twice its box) and
   whatever small touches a left-out piece four times its size (a score box on a seat panel) */
function trimmed(k, t) {
  const hit = cut(k, t);
  for (let more = true; more;) {
    more = false;
    for (const e of t)
      if (!hit.includes(e) && !e.band && hit.some((p) => p.band ? false : p.t.startsWith('"')
        ? !e.t.startsWith('"') && e.x1 > p.x0 && e.x0 < p.x1 && e.y1 > p.y0 && e.y0 < p.y1 && (e.x1 - e.x0) * (e.y1 - e.y0) <= 2 * (p.x1 - p.x0) * (p.y1 - p.y0)
        : (e.x0 >= p.x0 && e.x1 <= p.x1 && e.y0 >= p.y0 && e.y1 <= p.y1) || (e.x1 >= p.x0 - CELL && e.x0 <= p.x1 + CELL && e.y1 >= p.y0 - CELL && e.y0 <= p.y1 + CELL
          && 4 * (e.x1 - e.x0) * (e.y1 - e.y0) <= (p.x1 - p.x0) * (p.y1 - p.y0)))) hit.push(e), more = true;
  }
  return hit;
}
/* what is wrong with cut k of a W wide frame (focus: the part it must hold, or null) */
function problems(k, W, focus, t, trim, tight = TIGHT) {
  const hit = trim ? trimmed(k, t) : cut(k, t), why = [];
  if (trim) { // the cut ones are left out of the shot (trimmed), so none may lie mostly in its focus, and a text on a band
    // (the bar stays, so its words could not be left out) may not be cut at all
    const bands = t.filter((e) => e.band);
    const onBand = hit.filter((e) => bands.some((b) => e.y1 > b.y0 && e.y0 < b.y1));
    if (onBand.length) why.push(`${onBand.length} on a bar cut by the frame edge: ${onBand.slice(0, 3).map((e) => e.t).join(', ')}`);
    const share = (e) => (Math.max(0, Math.min(e.x1, focus.x + focus.w) - Math.max(e.x0, focus.x)) * Math.max(0, Math.min(e.y1, focus.y + focus.h) - Math.max(e.y0, focus.y))) / ((e.x1 - e.x0) * (e.y1 - e.y0));
    const lost = focus ? hit.filter((e) => share(e) >= 0.5) : [];
    if (lost.length) why.push(`trims ${lost.length} in its focus: ${lost.slice(0, 3).map((e) => e.t).join(', ')}`);
  } else if (hit.length) why.push(`${hit.length} cut by the frame edge: ${hit.slice(0, 3).map((e) => e.t).join(', ')}`);
  if (k.w > W * tight) why.push(`too wide (${k.w} of ${W}, at most ${Math.floor(W * tight)}): its words would not read on a phone`);
  if (focus && !holds(k, focus)) why.push('its focus is not inside it');
  return why;
}
/* the tightest clean 16:9 cut holding the focus, from half the frame's width up to TIGHT, centred nearest the focus */
function tightest(c, W, H, t) {
  const ok = c.trim ? (k) => !problems(k, W, c.focus, t, true, c.tight).length : (k) => clear(k, W, H, t);
  const f = c.focus || { x: c.x + c.w / 2, y: c.y + c.h / 2, w: 0, h: 0 }, fx = f.x + f.w / 2, fy = f.y + f.h / 2;
  for (let w = Math.ceil(W / 2 / 64) * 64; w <= Math.floor(W * (c.tight || TIGHT)); w += 64) {
    const h = (w * 9) / 16;
    if (h > H) break;
    let best = null;
    for (let y = 0; y <= H - h; y += 8)
      for (let x = 0; x <= W - w; x += 8) {
        const k = { x, y, w, h };
        if (!holds(k, f)) continue;
        const score = Math.abs(x + w / 2 - fx) + Math.abs(y + h / 2 - fy);
        if (best && score >= best.score) continue;
        if (ok(k)) best = { ...k, score };
      }
    if (best) return best;
  }
  return null;
}

/* --trim <frame.png> <WxH+X+Y> <out.png>: the crop with every text and HUD piece its edge would cut left out: inside
   those boxes the shot takes the HUD-less twin's pixels (the same paused moment, so only the HUD differs), except
   where a text or piece the crop holds whole lies */
if (TRIM) {
  const [png, geo, out] = argv.filter((a) => a !== '--trim');
  const m = /^(\d+)x(\d+)\+(\d+)\+(\d+)$/.exec(geo);
  const k = { w: +m[1], h: +m[2], x: +m[3], y: +m[4] };
  const { W, t, img, bare } = items('', '', resolve(png));
  const hit = trimmed(k, t), keep = t.filter((e) => !hit.includes(e));
  const mask = new Uint8Array(k.w * k.h); // 1: from the twin
  const paint = (e, g, v) => {
    for (let y = Math.max(0, Math.floor(e.y0 - g - k.y)); y < Math.min(k.h, Math.ceil(e.y1 + g - k.y)); y++)
      mask.fill(v, y * k.w + Math.max(0, Math.floor(e.x0 - g - k.x)), y * k.w + Math.max(0, Math.min(k.w, Math.ceil(e.x1 + g - k.x))));
  };
  const each = (e, g, v) => { // a piece by its own cells, a text or a band by its box
    if (!e.cells) return paint(e, g, v);
    for (const c of e.cells) paint({ x0: (c % e.cw) * CELL, y0: ((c / e.cw) | 0) * CELL, x1: (c % e.cw + 1) * CELL, y1: (((c / e.cw) | 0) + 1) * CELL }, g, v);
  };
  for (const e of hit) each(e, TRIM_GROW, 1);
  for (const e of keep) each(e, 0, 0); // (a band too: the bar stays whole, nothing on it is cut)
  const rgba = new Uint8Array(k.w * k.h * 4);
  for (let y = 0; y < k.h; y++)
    for (let x = 0; x < k.w; x++) {
      const i = 4 * ((k.y + y) * W + k.x + x);
      rgba.set((mask[y * k.w + x] ? bare : img).rgba.subarray(i, i + 4), 4 * (y * k.w + x));
    }
  writePng(out, k.w, k.h, rgba);
  console.log(`${out}: ${geo}, ${hit.length} texts and HUD pieces the edge would cut left out: ${hit.map((e) => e.t).join(", ")}`);
  process.exit(0);
}

let bad = 0;
if (CONTROL) {
  const { W, H, t } = items('bottleworks', 'person');
  const a = problems({ x: 940, y: 300, w: 2560, h: 1440 }, W, null, t).filter((w) => w.includes('cut by'));
  console.log(a.length ? `CONTROL Bottleworks' old shot-1 cut: ${a[0]}, caught` : `FAIL CONTROL Bottleworks' old shot-1 cut cuts nothing`);
  const b = problems({ x: 0, y: 0, w: W, h: H }, W, null, t).filter((w) => w.includes('too wide'));
  console.log(b.length ? `CONTROL the whole person frame: ${b[0]}, caught` : `FAIL CONTROL the whole person frame passes as close`);
  process.exit(a.length && b.length ? 0 : 1);
}
for (const game of games) {
  const { file, list } = crops(game);
  let src = readFileSync(file, 'utf8');
  if (!list.length) { console.log(`FAIL ${game}: no crops found in ${file}`); bad++; continue; }
  for (const c of list) {
    const { W, H, t } = items(game, c.frame);
    const k = c.whole ? { x: 0, y: 0, w: W, h: H } : c;
    const why = problems(k, W, c.focus, t, c.trim, c.tight || TIGHT);
    const at = c.whole ? 'the whole frame' : `${c.w}x${c.h}+${c.x}+${c.y}`;
    if (!why.length) { console.log(`ok   ${game} ${c.out}: ${at}${c.tight > TIGHT ? ' (wide: one tall panel)' : ''}, ${c.trim ? `${trimmed(k, t).length} the edge would cut trimmed` : 'nothing cut'} (${t.length} texts and HUD pieces)${c.focus ? ', holds its focus' : ''}`); continue; }
    if (!FIX || c.whole) { bad++; console.log(`FAIL ${game} ${c.out}: ${at}: ${why.join('; ')}`); continue; }
    let n = tightest(c, W, H, t), line0 = c.line;
    if (!n && !c.trim && /^trim\(\) \{/m.test(src)) { // no clean cut: a trim line, if the art tool has trim()
      n = tightest({ ...c, trim: true }, W, H, t);
      if (n) line0 = c.line.replace(/^crop /, 'trim '), why.push('no clean cut: trimmed');
    }
    if (!n) {
      bad++;
      // what stops the widest cut centred on the focus (as near as the frame allows)
      const f = c.focus || { x: c.x + c.w / 2, y: c.y + c.h / 2, w: 0, h: 0 }, w = Math.floor((W * (c.tight || TIGHT)) / 64) * 64, h = (w * 9) / 16;
      const m = { w, h, x: Math.max(0, Math.min(W - w, Math.round(f.x + f.w / 2 - w / 2))), y: Math.max(0, Math.min(H - h, Math.round(f.y + f.h / 2 - h / 2))) };
      const stop = problems(m, W, c.focus, t, c.trim || /^trim\(\) \{/m.test(src), c.tight || TIGHT).filter((p) => !p.startsWith('too wide'));
      console.log(`FAIL ${game} ${c.out}: ${at}: ${why.join('; ')}; no clean cut up to ${w} wide holds its focus (${w}x${h}+${m.x}+${m.y}: ${stop.join('; ') || 'clean, but its edges are too near'}): move the focus, hide the HUD for the shot or restage it`);
      continue;
    }
    const line = line0.replace(`${c.w}x${c.h}+${c.x}+${c.y}`, `${n.w}x${n.h}+${n.x}+${n.y}`);
    src = src.replace(c.line, line);
    console.log(`fixed ${game} ${c.out}: ${at} -> ${n.w}x${n.h}+${n.x}+${n.y} (was: ${why.join('; ')})`);
  }
  if (FIX) writeFileSync(file, src);
}
process.exit(bad ? 1 : 0);
