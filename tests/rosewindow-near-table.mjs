// Rose Window: the near table, between the four windows and the screen's foot, reads as an oak table. In play the lit
// panes glow in their windows and throw no colour on the table (view.c): the patches of light they threw before ran
// together into a smeared band of colours over the near table. The oak there is drawn at 2048 so it stays sharp.
//
//   node tests/rosewindow-near-table.mjs [--gpu gl|webgpu|gl,webgpu]
//
// The self-playing cart (four CPU seats, seed 1) at frame 1800 (round 6: most panes set and lit), the table alone
// (BK_NO_HUD=1), captured through romdev at 1920 x 1080. In the band under the windows (the lowest 20% of the frame) a
// pixel reads as oak when red >= green >= blue (the oak's browns), as tinted where not (a violet, blue or green cast
// over the wood). The check: under TINT_MAX of the band is tinted.
// CONTROL that must fail: ROSEWINDOW_TEST_OLD_SPILL=1 (the light thrown on the table as before) tints more than TINT_MAX.
// Pictures: out/gate/rosewindow-near-table/<gpu>-<run>.png.
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const OUT = join(ROOT, 'out/gate/rosewindow-near-table');
const FRAME = 1800, BAND = 0.2, TINT_MAX = 0.1;
mkdirSync(OUT, { recursive: true });

async function capture(gpu, run, extra) {
  const h = await openCart('rosewindow_auto', { gpu, tag: `rw-near-${run}` });
  try {
    await h.command(`env ROSEWINDOW_SEATS=c1,c2,c0,c1 BK_NO_HUD=1${extra ? ' ' + extra : ''}`);
    await h.step(FRAME - h.frame);
    const file = join(OUT, `${gpu}-${run}.png`);
    await h.shot(file);
    return { im: readImage(file), lit: (await h.state())['game.lit_panes'] };
  } finally { await h.close(); }
}

function tinted(im) {
  const y0 = Math.round(im.h * (1 - BAND));
  let n = 0, t = 0;
  for (let y = y0; y < im.h; y++)
    for (let x = 0; x < im.w; x++) {
      const o = (y * im.w + x) * 4, r = im.rgba[o], g = im.rgba[o + 1], b = im.rgba[o + 2];
      n++;
      if (!(r >= g && g >= b)) t++;
    }
  return t / n;
}

let failed = 0;
for (const gpu of gpusArg(process.argv)) {
  const now = await capture(gpu, 'now', '');
  const old = await capture(gpu, 'control', 'ROSEWINDOW_TEST_OLD_SPILL=1');
  if (now.im.w !== 1920 || now.im.h !== 1080) { failed++; console.log(`FAIL ${gpu}: captured ${now.im.w} x ${now.im.h}, not 1920 x 1080`); continue; }
  if (!(now.lit >= 20)) { failed++; console.log(`FAIL ${gpu}: only ${now.lit} panes lit at frame ${FRAME} (the check needs the windows mostly set)`); continue; }
  const a = tinted(now.im), b = tinted(old.im);
  const ok = a < TINT_MAX, caught = b >= TINT_MAX;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${gpu}: ${(a * 100).toFixed(1)}% of the near table tinted (under ${TINT_MAX * 100}%), ${now.lit} panes lit`);
  console.log(`${caught ? 'CONTROL' : 'FAIL CONTROL'} ${gpu}: the light thrown on the table as before tints ${(b * 100).toFixed(1)}%${caught ? ': caught' : ': NOT caught'}`);
  if (!ok || !caught) failed++;
  writeFileSync(join(OUT, `${gpu}.json`), JSON.stringify({ gpu, frame: FRAME, band: BAND, tintMax: TINT_MAX, now: a, control: b, lit: now.lit }, null, 2));
}
process.exit(failed ? 1 : 0);
