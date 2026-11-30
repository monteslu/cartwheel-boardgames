// The contrast rule (games/common/boardkit/bk_contrast.h) measured on a rendered frame: each HUD text the kit's audit
// noted (bk_audit.h: box, colour, outline, size) against what the frame shows behind it.
//
//   const rows = measureFrame(img, audit)   // img: { w, h, rgba } (tools/lib/png.mjs readImage), audit: the bk.contrast JSON
//
// The ground of a text is the commonest colour in its box once the letters (pixels near the text's colour) and its
// outline are left out: the panel, band or table it sits on. Text with an outline of its own (at least
// OUTLINE_MIN of its size, mostly opaque) is read against the outline over that ground. A text whose colour shows
// nowhere in its box (covered by a later panel, or not drawn this frame) is "hidden" and not judged.
export const TEXT_CONTRAST = 4.5, TEXT_CONTRAST_LARGE = 3.0, TEXT_LARGE_PX = 42, OUTLINE_MIN = 0.08;
const FADED = 0.6; // text this transparent is fading in or out (a score popup, a banner): not judged (a dimmed log line, 0.75, is)

const lin = (v) => (v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4);
export const luminance = ([r, g, b]) => 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b);
export const over = ([r, g, b, a = 1], [R, G, B]) => [r * a + R * (1 - a), g * a + G * (1 - a), b * a + B * (1 - a), 1];
export function ratio(fg, bg) {
  const a = luminance(over(fg, bg)), b = luminance(bg);
  return a > b ? (a + 0.05) / (b + 0.05) : (b + 0.05) / (a + 0.05);
}
export const hex = (c) => '#' + c.slice(0, 3).map((v) => Math.round(Math.min(1, Math.max(0, v)) * 255).toString(16).padStart(2, '0')).join('');
const dist255 = (p, c) => Math.hypot(p[0] - c[0] * 255, p[1] - c[1] * 255, p[2] - c[2] * 255);

export function measureText(img, e) {
  const W = img.w, H = img.h, d = img.rgba;
  const x0 = Math.max(0, Math.floor(e.box[0] * W)), x1 = Math.min(W, Math.ceil(e.box[2] * W));
  const y0 = Math.max(0, Math.floor(e.box[1] * H)), y1 = Math.min(H, Math.ceil(e.box[3] * H));
  const row = { text: e.t, at: e.at, px: e.px, fill: hex(e.c), need: e.px >= TEXT_LARGE_PX ? TEXT_CONTRAST_LARGE : TEXT_CONTRAST };
  if (x1 - x0 < 3 || y1 - y0 < 3) return { ...row, skip: 'off screen' };
  if (e.c[3] < FADED) return { ...row, skip: 'fading' };
  const outlined = e.o[3] >= 0.6 && e.ow >= OUTLINE_MIN;
  const area = (x1 - x0) * (y1 - y0);
  let bins, n;
  // a text close to its ground in colour (the very thing the rule catches) leaves too little after the letters go:
  // then the commonest colour of the whole box is the ground (letters cover far less of a box than its ground)
  for (const strict of [true, false]) {
    bins = new Map(), n = 0;
    for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
      const i = (y * W + x) * 4, p = [d[i], d[i + 1], d[i + 2]];
      if (strict && dist255(p, e.c) < 60) continue;               // the letters (and their soft edges)
      if (strict && e.o[3] > 0 && dist255(p, e.o) < 40) continue; // the outline
      const k = ((p[0] >> 4) << 8) | ((p[1] >> 4) << 4) | (p[2] >> 4);
      let b = bins.get(k);
      if (!b) bins.set(k, (b = [0, 0, 0, 0]));
      b[0] += p[0], b[1] += p[1], b[2] += p[2], b[3]++, n++;
    }
    if (n >= area * 0.3) break;
  }
  if (!n) return { ...row, skip: 'no ground (box all text)' };
  let best = null;
  for (const b of bins.values()) if (!best || b[3] > best[3]) best = b;
  const bg = [best[0] / best[3] / 255, best[1] / best[3] / 255, best[2] / best[3] / 255, 1];
  const ground = outlined ? over(e.o, bg) : bg;
  // the letters must show: pixels of the text's colour over its ground
  const ink = over(e.c, ground);
  let lit = 0;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
    const i = (y * W + x) * 4;
    if (dist255([d[i], d[i + 1], d[i + 2]], ink) < 40) lit++;
  }
  if (lit < Math.max(4, area * 0.004)) return { ...row, skip: 'hidden', ground: hex(ground) };
  const r = ratio(e.c, ground);
  return { ...row, ground: hex(ground), outlined, groundShare: best[3] / n, ratio: r, ok: r >= row.need };
}

export function measureFrame(img, audit) {
  return (audit.texts || []).map((e) => measureText(img, e));
}
