// The results card at the end of a match, in every game whose card is light paper: its "play again" / "title" line
// is plain words in the card's ink with the engine's glyphs beside them (bk_prompt_plain), not the engine's prompt
// text, whose dark outline smears dark words on light paper into a bold blur with a dark halo; and the glyphs show
// even when every seat is a computer's and nobody has touched a device (the line drew no glyph then).
//
//   node tests/end-panels.mjs [game ...] [--gpu gl|webgpu] [--out out/end-panels] [--carts DIR --expect-fail]
//
// Each game's self-playing cart (four computer seats, its fast switch) plays one match through romdev; the check steps
// in spans and reads the kit's text audit (bk_audit.h: every text drawn, its outline and the file and line that drew
// it) until the card's prompt line is drawn, steps on while the card settles, takes the frame and reads the audit and
// the engine's glyph count of that very frame (prompt.count). A game fails when its card's line has an outline, when
// no glyph is drawn beside it, or when the card never comes. Pictures: <out>/<gpu>-<game>.png and a native-scale crop
// of the line, <gpu>-<game>-line.png.
//
// CONTROL: --carts with the carts built before the change and --expect-fail: exits 0 only when every game fails there
// (the old line was the outlined prompt text, with no glyph on a computers' table).
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { stepTo } from './lib/ranges.mjs';
import { readImage, writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--out', '--carts']);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const GPU = opt('--gpu', 'gl');
const OUT = resolve(ROOT, opt('--out', 'out/end-panels'));
const EXPECT_FAIL = argv.includes('--expect-fail');
if (argv.includes('--carts')) process.env.BG_CART_DIR = opt('--carts');

// each game: its self-playing cart's switches (a seed, the fast pace, one match held where the game has the switch) and
// how many frames a match takes at most
const GAMES = {
  rosewindow: { env: { ROSEWINDOW_SEED: '3', ROSEWINDOW_FAST: '1' }, over: 'game.over', max: 12000 },
  smalti: { env: { SMALTI_SEED: '3', SMALTI_FAST: '1' }, over: 'game.over', max: 12000 },
  lanternharbor: { env: { LANTERNHARBOR_SEED: '1', LANTERNHARBOR_FAST: '1' }, over: 'game.over', max: 12000 },
  wealdmark: { env: { WEALDMARK_SEED: '3', WEALDMARK_FAST: '1' }, over: 'game.over', max: 12000 },
  larchmere: { env: { LARCHMERE_SEED: '1', LARCHMERE_FAST: '1' }, over: 'game.over', max: 12000 },
  vinewright: { env: { VINEWRIGHT_SEED: '1', VINEWRIGHT_FAST: '1' }, over: 'game.over', max: 12000 },
  facet: { env: { FACET_SEED: '2', FACET_ONE_MATCH: '1' }, over: 'facet.over', max: 15000 },
  northlightfair: { env: { NF_SEED: '2', NF_FAST: '1', NF_ONE_MATCH: '1' }, over: 'nf.finished', max: 15000 },
  ochrerow: { env: { OCHREROW_SEED: '2', OCHREROW_FAST: '1', OCHREROW_ONE_MATCH: '1' }, over: 'or.over', max: 15000 },
  lampline: { env: { LAMPLINE_SEED: '4', LAMPLINE_FAST: '1' }, over: 'lampline.over', max: 20000 },
};
const games = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));
for (const g of games) if (!GAMES[g]) { console.error(`FAIL no end-panel entry for ${g}`); process.exit(1); }

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'end-panels', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
mkdirSync(OUT, { recursive: true });

function decodeField(v) {
  if (v == null) return null;
  let s = v;
  if (Array.isArray(v)) s = Buffer.from(v).toString('utf8');
  else if (typeof v === 'object' && typeof v.hex === 'string') s = Buffer.from(v.hex, 'hex').toString('utf8');
  else if (typeof v === 'object') s = v.text ?? v.string ?? JSON.stringify(v);
  if (typeof s === 'string' && /^[0-9a-f]+$/i.test(s) && s.length % 2 === 0 && !s.startsWith('{')) s = Buffer.from(s, 'hex').toString('utf8');
  s = String(s);
  const z = s.indexOf('\0');
  return JSON.parse(z >= 0 ? s.slice(0, z) : s);
}
const num = (v) => (Array.isArray(v) ? v[0] : v);
// the card's prompt line: what it says (the audit keeps a text's first 32 characters)
const END_LINE = /play again|to the title|\} title/;

let failed = 0, judged = 0;
for (const game of games.length ? games : Object.keys(GAMES)) {
  const G = GAMES[game];
  let h, why = '';
  try {
    h = await openCart(`${game}_auto`, { gpu: GPU, tag: `end-${game}` });
    await h.command(`env BK_CONTRAST_AUDIT=1 ${Object.entries(G.env).map(([k, v]) => `${k}=${v}`).join(' ')}`);
    /* one step until the match is over (its field), then the card's fade and the line's wait (twelve seconds at most) */
    const r = await stepTo(h, G.max, { stopWhen: { field: G.over, atLeast: 1, every: 6 } });
    if (!r.stopped) throw new Error(`no results card by frame ${G.max}`);
    await h.now();
    let line = null, seen = [];
    for (let k = 0; k < 12 && !line; k++) {
      await h.step(60);
      const tx = decodeField(await h.read('bk.contrast'))?.texts || [];
      line = tx.find((t) => END_LINE.test(t.t));
      seen = tx.map((t) => t.t);
    }
    if (!line) throw new Error(`the match ended (frame ${h.frame}) and no results line came (texts: ${seen.slice(0, 12).join(' | ')})`);
    await h.step(30); // the line faded in
    const png = join(OUT, `${GPU}-${game}.png`);
    await h.shot(png);
    const audit = decodeField(await h.read('bk.contrast'));
    const st = await h.state();
    const recs = (audit?.texts || []).filter((t) => END_LINE.test(t.t));
    const glyphs = num(st['prompt.count']) ?? 0;
    if (!recs.length) throw new Error(`the results line went by frame ${h.frame}`);
    const outlined = recs.filter((t) => t.ow > 0 || t.prompt);
    // the line's words at native scale, with a margin (the glyphs sit beside them)
    const img = readImage(png);
    /* the whole line: every text on the row of the matched words (the glyphs sit between them) */
    const r0 = recs.reduce((m, t) => [Math.min(m[0], t.box[1]), Math.max(m[1], t.box[3])], [1, 0]);
    const row = (audit?.texts || []).filter((t) => (t.box[1] + t.box[3]) / 2 > r0[0] && (t.box[1] + t.box[3]) / 2 < r0[1]);
    const b = row.reduce((m, t) => [Math.min(m[0], t.box[0]), Math.min(m[1], t.box[1]), Math.max(m[2], t.box[2]), Math.max(m[3], t.box[3])], [1, 1, 0, 0]);
    const x0 = Math.max(0, Math.floor(b[0] * img.w) - 80), x1 = Math.min(img.w, Math.ceil(b[2] * img.w) + 80);
    const y0 = Math.max(0, Math.floor(b[1] * img.h) - 16), y1 = Math.min(img.h, Math.ceil(b[3] * img.h) + 16);
    const crop = new Uint8Array((x1 - x0) * (y1 - y0) * 4);
    for (let y = y0; y < y1; y++) crop.set(img.rgba.subarray((y * img.w + x0) * 4, (y * img.w + x1) * 4), (y - y0) * (x1 - x0) * 4);
    writePng(join(OUT, `${GPU}-${game}-line.png`), x1 - x0, y1 - y0, crop);
    judged++;
    const words = recs.map((t) => `"${t.t}" at ${t.at}`).join(', ');
    if (outlined.length) why = `the line has the prompt's dark outline (${outlined.map((t) => `"${t.t}" ow ${t.ow} at ${t.at}`).join(', ')})`;
    else if (glyphs < 1) why = `no glyph drawn beside the line (prompt.count ${glyphs}): ${words}`;
    writeFileSync(join(OUT, `${GPU}-${game}.json`), JSON.stringify({ game, frame: h.frame, glyphs, recs, why }, null, 1));
    if (why) { failed++; console.log(`FAIL ${game} [${GPU}] frame ${h.frame}: ${why}`); }
    else console.log(`ok   ${game} [${GPU}] frame ${h.frame}: ${words}, plain words, ${glyphs} glyph(s)`);
  } catch (e) {
    failed++;
    console.log(`FAIL ${game} [${GPU}]: ${e.message}`);
  }
  if (h) await h.close();
}
if (EXPECT_FAIL) {
  const n = games.length || Object.keys(GAMES).length;
  /* every old cart judged must fail; one whose audit cannot hold the card (before the kit's audit grew: Lampline's
   * map fills it) is reported, not judged, and at most one may be */
  const caught = judged >= n - 1 && failed === n;
  console.log(caught ? `CONTROL the old carts' results lines: caught (${judged} judged, all failed${judged < n ? `; ${n - judged} not judged` : ''})` : `FAIL CONTROL not caught: ${n - failed} of ${n} old carts passed, ${n - judged} not judged`);
  process.exit(caught ? 0 : 1);
}
process.exit(failed ? 1 : 0);
