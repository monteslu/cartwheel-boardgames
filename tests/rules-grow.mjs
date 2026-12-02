// The rules card grows out of the button hint that opens it (games/common/boardkit/bk_rules.h), through romdev on
// GL and WebGPU.
//
//   node tests/rules-grow.mjs [game ...] [--gpu gl|webgpu|gl,webgpu] [--probe-only] [--no-probe] [--shots]
//
// The probe (one cart, BK_RULES_PROBE=1): four prompt lines on a black panel, each with the rules glyph in it (left,
// centred, right aligned, and on the second line of two; players 0 and 1 on the pad: the games bind no keys), and the rects the kit worked
// out for them (bk.rules_probe). On the screenshot the glyph's lit pixels must lie inside each rect (2 px slack) and
// cover most of it, with no lit pixel in the empty spaces either side of it. CONTROLS that must fail: each rect moved
// right by its own width, and the first line's rect worked out the naive way (the text before the token measured as
// plain words, its markup counted as letters).
//
// Each game: a person's seat against a CPU (<GAME>_SEATS=p,c1); a card that opens as the match begins is shot as it
// grows (from the bottom middle) and closed; then, once the game draws its rules hint (bk.rules: the glyph drawn in
// the last frames), the hint's button is pressed: the card must open from that glyph (bk.rules_from 1 and the origin
// is the glyph's rect), shots 3, 6, 10 and 24 frames after the press; then confirm closes it, shots 3, 6 and 10
// frames on, and it must close back into a glyph or where it came from. A game with no rules hint in play (its card
// opens from the pause menu or at the start) is listed with where its card grows from. CONTROL that must fail: the
// first hint game again with BK_RULES_IGNORE_HINT=1 (the glyph never used) does not open from its hint.
// Pictures: out/gate/rules-grow/<game>-<gpu>-*.png.
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, inPairs, ROOT } from './lib/romdev.mjs';
import { runBot } from './lib/bot.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'rules-grow', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const OUT = join(ROOT, 'out', 'gate', 'rules-grow');
mkdirSync(OUT, { recursive: true });
const valued = new Set(['--gpu']);
const names = argv.filter((a, i) => !a.startsWith('--') && !valued.has(argv[i - 1]));
// the games whose prompt line carries the rules glyph in play, and those whose card opens otherwise
export const HINT = ['cupola', 'feverline', 'firsthearth', 'hoardwake', 'kilowattcountry', 'lampline', 'lanternharbor', 'larchmere', 'mandible',
  'rosewindow', 'sevenfoldvale', 'smalti', 'sunpeaktrail', 'tideholm', 'tramontane', 'vinewright', 'wealdmark'];
export const OTHER = ['ashlar', 'atlasmarch', 'bottleworks', 'cinderrun', 'crokinole', 'facet', 'kitamae', 'northlightfair', 'ochrerow',
  'saltmark', 'smokestack', 'worsted'];
const SEATS = { crokinole: 'CRK_SEATS', northlightfair: 'NF_SEATS' };
const games = names.length ? names : [...HINT, ...OTHER];
for (const g of games) if (!HINT.includes(g) && !OTHER.includes(g)) { console.error(`FAIL unknown game ${g}`); process.exit(1); }
const shots = argv.includes('--shots');

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const FROM = ['none', 'its hint glyph', 'the pause menu (screen middle)', 'the start (bottom middle)'];

// ── the probe ─────────────────────────────────────────────────────────
function lit(img, x, y) {
  const i = (y * img.w + x) * 4, d = img.rgba;
  return d[i] + d[i + 1] + d[i + 2] > 150;
}
// the lit pixels in a window: their bounding box and count
function inkBox(img, x0, y0, x1, y1) {
  let n = 0, bx0 = 1e9, by0 = 1e9, bx1 = -1, by1 = -1;
  for (let y = Math.max(0, Math.floor(y0)); y < Math.min(img.h, Math.ceil(y1)); y++)
    for (let x = Math.max(0, Math.floor(x0)); x < Math.min(img.w, Math.ceil(x1)); x++)
      if (lit(img, x, y)) n++, bx0 = Math.min(bx0, x), by0 = Math.min(by0, y), bx1 = Math.max(bx1, x), by1 = Math.max(by1, y);
  return { n, x0: bx0, y0: by0, x1: bx1 + 1, y1: by1 + 1 };
}
// the glyph at rect r (canvas units, k pixels each): lit inside, nothing lit in the gaps either side, most of it covered
function glyphAt(img, r, k) {
  const R = { x0: r[0] * k, y0: r[1] * k, x1: (r[0] + r[2]) * k, y1: (r[1] + r[3]) * k };
  const gap = r[3] * k * 0.9; // the spaces either side are wider than this
  const win = inkBox(img, R.x0 - gap, R.y0 - 0.15 * r[3] * k, R.x1 + gap, R.y1 + 0.15 * r[3] * k);
  if (!win.n) return { ok: false, why: 'nothing lit there' };
  const s = 2 + k;
  const inside = win.x0 >= R.x0 - s && win.x1 <= R.x1 + s && win.y0 >= R.y0 - s && win.y1 <= R.y1 + s;
  const cover = Math.min((win.x1 - win.x0) / (R.x1 - R.x0), (win.y1 - win.y0) / (R.y1 - R.y0));
  return { ok: inside && cover >= 0.6, why: `lit ${win.x0}..${win.x1} x ${win.y0}..${win.y1} for rect ${R.x0.toFixed(1)}..${R.x1.toFixed(1)} x ${R.y0.toFixed(1)}..${R.y1.toFixed(1)}, cover ${cover.toFixed(2)}` };
}

async function probe(gpu) {
  const h = await openCart('feverline', { gpu, seed: 1, tag: `probe-${gpu}` });
  try {
    await h.command('env FEVERLINE_SEATS=p,c1 BK_RULES_PROBE=1');
    await h.step(90);
    const png = join(OUT, `probe-${gpu}.png`);
    await h.shot(png);
    const p = (await h.state())['bk.rules_probe'];
    const img = readImage(png), k = img.w / p[20];
    check(p[22] === 1 && p[2] > 0, `${gpu} probe: the kit drew its four lines (canvas ${p[20]} x ${p[21]}, ${img.w} px wide)`);
    for (let i = 0; i < 4; i++) {
      const r = p.slice(i * 4, i * 4 + 4), g = glyphAt(img, r, k);
      check(g.ok, `${gpu} probe line ${i + 1}: the glyph lies in the kit's rect (${g.why})`);
      const moved = glyphAt(img, [r[0] + r[2], r[1], r[2], r[3]], k);
      check(!moved.ok, `CONTROL ${gpu} probe line ${i + 1}: the rect moved right by its own width is not the glyph (${moved.why}): ${moved.ok ? 'MISSED' : 'caught'}`);
    }
    const naive = glyphAt(img, p.slice(16, 20), k);
    check(!naive.ok, `CONTROL ${gpu} probe: the naive rect (markup measured as words) misses the glyph (${naive.why}): ${naive.ok ? 'MISSED' : 'caught'}`);
  } finally { await h.close(); }
}

// ── a game ────────────────────────────────────────────────────────────
// The wait for a card, its close and the wait for the hint run inside romdev as one bot (tests/lib/bot.mjs,
// input({op:'policy'})): it reads bk.rules and cw.frame at each look, exactly the steps and presses the old loop made.
let F = null;
function* act(steps) { F = yield { steps }; }
const rulesOf = () => {
  const f = F['bk.rules'];
  return { from: f[0], t: f[1], origin: f.slice(2, 6), hint: f.slice(6, 10), card: f.slice(10, 14), age: f[14], closeFrom: f[15], opens: f[16], isHint: f[18], frame: F['cw.frame'] };
};
/* a tap one frame on (3 frames held), the frames up to `at + until` run: the old h.timeline([tap(now + 1, b)], at + until) */
function* tapNext(R, b, until, record = true) {
  const at = F['cw.frame'] + 1;
  if (record) R.presses.push([b, at]);
  yield* act([{ frames: 1 }, { ports: [{ [b]: true }], frames: 3 }, ...(until > 3 ? [{ frames: until - 3 }] : [])]);
  return at;
}
function* rulesBot(R) {
  function* shot(n) { if (A.shots && !A.control) yield { shot: `${A.tag}-${n}` }; }
  let r = rulesOf();
  // a card that opens as the match begins: shot as it grows
  for (let n = 0; n < 40 && r.t === 0 && r.opens === 0; n++) { yield* act([{ frames: 6 }]); r = rulesOf(); }
  if (r.opens > 0 && r.from) {
    R.start = r.from;
    if (r.t < 1) { yield* shot('start-a'); yield* act([{ frames: 4 }]); yield* shot('start-b'); }
    yield* act([{ frames: 30 }]);
    r = rulesOf();
    if (!A.control) yield* shot('start-open');
    // close it
    for (let n = 0; n < 4 && r.t > 0; n++) {
      yield* tapNext(R, 'south', 6);
      r = rulesOf();
      if (n === 0 && r.t > 0 && r.t < 1) yield* shot('start-close');
      yield* act([{ frames: 30 }]);
      r = rulesOf();
    }
  }
  R.r = r;
  if (!A.isHint) return;
  // wait for the hint on screen with the card closed, then press its button. A screen before play (a setup card, a
  // window to choose) may show no hint or ignore the press: confirm moves it on, and a card that opens then is closed
  for (let tries = 0, idle = 0; tries < 8 && !R.hint; ) {
    if (r.t > 0) { yield* tapNext(R, 'south', 30); r = rulesOf(); continue; }
    if (!(r.age >= 0 && r.age <= 1)) {
      if (++idle % 8 === 0) yield* tapNext(R, 'south', 6);
      else yield* act([{ frames: 15 }]);
      r = rulesOf();
      if (idle > 80) break;
      continue;
    }
    const pre = r.hint;
    const at = yield* tapNext(R, 'north', 3, false);
    r = rulesOf();
    if (r.t > 0) { R.hint = pre; R.pressAt = at; R.presses.push(['north', at]); break; }
    tries++;
    yield* tapNext(R, 'south', 20);
    r = rulesOf();
  }
  R.r = r;
}
const BOT_SRC = [`let F = null; ${act} const rulesOf = ${rulesOf}; ${tapNext} ${rulesBot}`, `function* main(A0, f, R) { F = f; yield* rulesBot(R); }`].join('\n');
const FIELDS = ['bk.rules', 'cw.frame'];

async function game(name, gpu, { control = false } = {}) {
  const tag = `${name}-${gpu}${control ? '-control' : ''}`;
  const h = await openCart(name, { gpu, seed: 1, tag });
  const toRules = (s) => {
    const f = s['bk.rules'];
    if (!f) throw new Error(`${name}: no bk.rules field (does it link bk_rules?)`);
    return { from: f[0], t: f[1], origin: f.slice(2, 6), hint: f.slice(6, 10), card: f.slice(10, 14), age: f[14], closeFrom: f[15], opens: f[16], isHint: f[18], frame: s['cw.frame'] };
  };
  /* frames run in one sequence, bk.rules read in the same call */
  const run = async (steps) => toRules((await call('input', { op: 'sequence', fields: FIELDS, steps: steps.map((s) => ({ input: { ports: [s.b ? { [s.b]: true } : {}] }, frames: s.frames })) }, h.session)).fields);
  const shot = async (n) => { if (shots && !control) await h.shot(join(OUT, `${tag}-${n}.png`)); };
  const res = { name, gpu };
  try {
    await h.command(`env ${SEATS[name] || `${name.toUpperCase()}_SEATS`}=p,c1${control ? ' BK_RULES_IGNORE_HINT=1' : ''}`);
    if (!(await h.state())['bk.rules']) throw new Error(`${name}: no bk.rules field (does it link bk_rules?)`);
    const b = await runBot(h, { src: BOT_SRC, args: { tag, shots, control, isHint: HINT.includes(name), R: { presses: [] } }, fields: FIELDS, maxFrames: 60000, shotDir: shots ? OUT : null });
    const R = b.result;
    res.presses = R.presses || [];
    if (R.start) res.start = R.start;
    let r = R.r;
    if (!HINT.includes(name)) {
      res.ok = r.opens > 0;
      check(res.ok, `${tag}: the card opened (from ${FROM[r.from] || r.from}) and closed (t ${r.t})`);
      return res;
    }
    const hint = R.hint || null;
    if (hint) res.pressAt = R.pressAt;
    if (!check(hint, `${tag}: the rules hint's button opens the card (t ${r.t}, age ${r.age}, frame ${r.frame})`)) return res;
    let mid;
    if (shots && !control) {
      await shot('open-03');
      mid = await run([{ frames: 3 }]);
      await shot('open-06');
      await h.step(4);
      await shot('open-10');
      r = await run([{ frames: 14 }]);
      await shot('open-24');
    } else {
      mid = await run([{ frames: 3 }]);
      r = await run([{ frames: 18 }]);
    }
    res.from = r.from, res.origin = r.origin, res.hint = hint, res.card = r.card, res.mid = mid.t;
    const same = r.origin.every((v, i) => Math.abs(v - hint[i]) < 0.01);
    const line = `${tag}: the card opened from ${FROM[r.from] || r.from}: origin ${r.origin.map((v) => v.toFixed(1)).join(',')}, the hint glyph ${hint.map((v) => v.toFixed(1)).join(',')}, card ${r.card.map((v) => v.toFixed(0)).join(',')}, half way at frame 6 (t ${mid.t.toFixed(2)}), open at 24 (t ${r.t})`;
    if (control) { check(!(r.from === 1 && same), `CONTROL ${line}: ${r.from === 1 && same ? 'MISSED' : 'caught'}`); return res; }
    res.ok = check(r.from === 1 && r.isHint === 1 && same && mid.t > 0 && mid.t < 1 && r.t === 1 && r.card[2] > 200, line);
    // close: a tap one frame on, then 3, 6 and 10 frames on (shots), and 30 in all
    if (shots) {
      await run([{ frames: 1 }, { b: 'south', frames: 3 }]);
      await shot('close-03');
      await h.step(3);
      await shot('close-06');
      await h.step(4);
      await shot('close-10');
      r = await run([{ frames: 20 }]);
    } else r = await run([{ frames: 1 }, { b: 'south', frames: 3 }, { frames: 27 }]);
    check(r.t === 0 && (r.closeFrom === 1 || r.closeFrom === res.from), `${tag}: confirm closes it back into ${FROM[r.closeFrom] || r.closeFrom} (t ${r.t})`);
    return res;
  } finally { await h.close(); }
}

const gpus = gpusArg(argv);
const results = [];
for (const gpu of gpus) {
  if (!argv.includes('--no-probe')) await probe(gpu);
  if (argv.includes('--probe-only')) continue;
  const tasks = games.map((g) => () => game(g, gpu).catch((e) => { check(false, `${g}-${gpu}: ${e.message}`); return { name: g, gpu, error: e.message }; }));
  results.push(...await inPairs(tasks, 2));
  const firstHint = games.find((g) => HINT.includes(g));
  if (firstHint) await game(firstHint, gpu, { control: true }).catch((e) => check(false, `control ${firstHint}-${gpu}: ${e.message}`));
}
console.log('RESULTS ' + JSON.stringify(results));
if (!shots && !failed) rmSync(OUT, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
