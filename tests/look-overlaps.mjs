// Things drawn over the players' panels and prompt bars: each scenario plays a game through romdev to the moment the
// overlap showed and reads the kit's text audit of the frame (bk_audit.h: every text drawn, where, and whether a fill
// drawn after it in the same pass covers its middle), so an overlap is measured, not guessed from pixels.
//
//   node tests/look-overlaps.mjs [scenario ...] [--gpu gl|webgpu] [--out out/look-overlaps] [--old-carts DIR]
//
// Scenarios (each fails on any of its violations, and when what it looks at never showed):
//   tideholm-fliers   the self-playing cart, four seats: cards flying from a land to a hand never cover a number or a
//                     word on the panels down the left (a covered text whose middle is in the panel column)
//   lanternharbor-badges  the self-playing cart: the "+1" lantern and coin badges never touch a board (game.board_px)
//   facet-ghost       a person's turn with a card chosen: the line naming the move covers no seat's name bar
//   ashlar-tips, atlasmarch-tips, hoardwake-tips  the tooltip swept over every thing in turn (BK_TIP_SWEEP), and in
//                     Hoardwake the pointer resting on the Gate Hall: the box the kit drew (bk.tip_box) hides no other
//                     seat's panel words, nor Hoardwake's prompt bar or the dragon's panel
//   larchmere-tips    the self-playing cart, four seats, the tooltip swept over every thing: no box hides another seat's
//                     plate words (name, points, farmhands, silver; the plates as drawn, lm.plate_px); the plate of the
//                     estate the thing is on is that seat's own (a box too tall for the gap between plates may cover it)
//   tideholm-tips     the self-playing cart, four seats on the Wildwater island, the tooltip swept over every thing: no
//                     box hides the words of a seat's panel down the left that is not the thing's own
//   tideholm-setup-tips  a person choosing the island on the setup card, the pointer resting on each island plaque: the
//                     card's title and the seats' panels stay clear
//   cupola-tips       a person's turn, the tooltip swept over every thing: the computer's panel and the line under the
//                     panels saying what happens now stay clear (the Gate Hall fix's pattern)
//   atlasmarch-dice   the self-playing cart: the words under the dice ("attack -1, defence -2") show only while that
//                     attack is being fought, and never say "-0"
// CONTROLS that must fail: lanternharbor-badges with LANTERNHARBOR_TEST_POPUP_ON_BOARD=1 (the badges drawn on the
// boards) and the tooltip scenarios with BK_TIP_TEST_NO_AVOID=1 (the kit's avoided rectangles left out), always run;
// --old-carts DIR runs the other scenarios on the carts built before the changes and exits 0 only when each fails.
// Pictures and findings: <out>/<gpu>-<scenario>-f<frame>.png / .json.
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { player } from './lib/play.mjs';
import { stepTo, seq, tapPlan } from './lib/ranges.mjs';

const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--out', '--old-carts']);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const GPU = opt('--gpu', 'gl');
const OUT = resolve(ROOT, opt('--out', 'out/look-overlaps'));
const OLD = argv.includes('--old-carts') ? opt('--old-carts') : null;
const wanted = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'look-overlaps', process.execPath, ...process.argv.slice(1)],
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
const mid = (t) => [(t.box[0] + t.box[2]) / 2, (t.box[1] + t.box[3]) / 2];
const inZone = (t, zones) => { const [x, y] = mid(t); return zones.some(([x0, y0, x1, y1]) => x >= x0 && x <= x1 && y >= y0 && y <= y1); };
const covered = (a) => (a?.texts || []).filter((t) => t.covered && !t.transient);
/* a tooltip judge: the box the kit drew this frame (bk.tip_box) against the words of the protected zones (a third of a
 * text's height hidden counts); the frame counts as seen when a box was drawn */
function tipJudge(zonesOf, what, more = []) {
  const j = (a, st) => {
    const zones = typeof zonesOf === 'function' ? zonesOf(st) : zonesOf;
    const b = st['bk.tip_box'] || [];
    if (!(b[2] > 0 && b[4] > 0)) return { bad: [], seen: 0 };
    const r = [b[0] / b[4], b[1] / b[5], (b[0] + b[2]) / b[4], (b[1] + b[3]) / b[5]];
    /* the zone the thing itself is in (a part of a panel) is its own: the box may cover the rest of it; and a thing in a
     * panel boxed in by others (Hoardwake's dragon panel under the seats, beside the prompt bar) may have to hide a sliver
     * of a neighbour: there a zone counts only when the box hides a quarter of it or more */
    const tx = (b[6] + b[8] / 2) / b[4], ty = (b[7] + b[9] / 2) / b[5];
    const inOwn = zones.some(([x0, y0, x1, y1]) => tx >= x0 && tx <= x1 && ty >= y0 && ty <= y1);
    const share = ([x0, y0, x1, y1]) => {
      const w = Math.min(r[2], x1) - Math.max(r[0], x0), hh = Math.min(r[3], y1) - Math.max(r[1], y0);
      return w > 0 && hh > 0 ? (w * hh) / ((x1 - x0) * (y1 - y0)) : 0;
    };
    const others = zones.filter(([x0, y0, x1, y1]) => !(tx >= x0 && tx <= x1 && ty >= y0 && ty <= y1)).filter((z) => !inOwn || share(z) >= 0.25);
    const hit = (a?.texts || []).filter((t) => !/bk_tip\.c/.test(t.at) && inZone(t, others)).filter((t) => {
      const w = Math.min(r[2], t.box[2]) - Math.max(r[0], t.box[0]), hh = Math.min(r[3], t.box[3]) - Math.max(r[1], t.box[1]);
      return w > 0 && hh > (t.box[3] - t.box[1]) / 3;
    });
    const foc = num(st['bk.tip_focus']);
    const f2 = (q) => q.map((x) => x.toFixed(3)).join(',');
    return { bad: hit.map((t) => `"${t.t}" (${t.at}, at ${f2(t.box)}) under the tooltip (thing ${foc}, box ${f2(r)}) on ${what}`), seen: 1 };
  };
  j.fields = ['bk.tip_box', 'bk.tip_focus', ...more];
  return j;
}
const range = (a, b, step) => { const o = []; for (let f = a; f <= b; f += step) o.push(f); return o; };

/* one run: open, switches, then at each frame the audit (and a picture at the frames in `shots`); `judge` returns the
 * frame's violations (strings) and whether the thing looked at showed */
async function sampled(app, env, frames, shots, tag, judge, { before } = {}) {
  const h = await openCart(app, { gpu: GPU, tag });
  const res = { bad: [], seen: 0, frames: 0 };
  const names = ['bk.contrast', ...(judge.fields || [])];
  try {
    await h.command(`env BK_CONTRAST_AUDIT=1 ${Object.entries(env).map(([k, v]) => `${k}=${v}`).join(' ')}`);
    if (before) await before(h);
    let at = await h.now();
    for (const f of frames) {
      /* one request a look: the step to the frame and the fields read after it */
      let st;
      if (f > at) st = (await stepTo(h, f - at, { fields: names })).fields || {}, at = f;
      else st = Object.fromEntries(await Promise.all(names.map(async (n) => [n, await h.read(n)])));
      if (shots.includes(f)) await h.shot(join(OUT, `${GPU}-${tag}-f${f}.png`));
      const a = decodeField(st['bk.contrast']);
      const j = judge(a, st, f);
      res.frames++;
      if (j.seen) res.seen++;
      for (const b of j.bad) res.bad.push(`frame ${f}: ${b}`);
      if (j.bad.length && (res.shots = (res.shots || 0) + 1) <= 6) await h.shot(join(OUT, `${GPU}-${tag}-f${f}-overlap.png`)); /* the first six */
    }
  } finally { await h.close(); }
  return res;
}

const SCENARIOS = {
  'tideholm-fliers': {
    async run(tag) {
      const zone = [[0, 0, 0.24, 0.87]];
      const judge = (a) => {
        const c = covered(a).filter((t) => inZone(t, zone));
        return { bad: c.map((t) => `"${t.t}" (${t.at}) covered on a panel`), seen: 1 };
      };
      return sampled('tideholm_auto', { TIDEHOLM_SEATS: 'c1,c2,c0,c1', TIDEHOLM_SEED: '3' }, range(900, 2400, 30), [2100], tag, judge);
    },
  },
  'lanternharbor-badges': {
    switchControl: { LANTERNHARBOR_TEST_POPUP_ON_BOARD: '1' },
    async run(tag, extra = {}) {
      const judge = (a, st) => {
        const px = st['game.board_px'] || [];
        const boards = [];
        for (let i = 0; i + 3 < 16; i += 4) if (px[i + 2] > 0) boards.push(px.slice(i, i + 4));
        const badges = (a?.texts || []).filter((t) => /^[+-]\d+$/.test(t.t) && /view\.c/.test(t.at));
        const W = px[16], H = px[17]; /* the canvas the boards are measured on */
        if (!(W > 0 && H > 0)) throw new Error('no game.board_px canvas size (a cart before the badges moved?)');
        const bad = [];
        for (const t of badges) {
          const [x0, y0, x1, y1] = [t.box[0] * W, t.box[1] * H, t.box[2] * W, t.box[3] * H];
          for (const [bx, by, bw, bh] of boards)
            if (x0 < bx + bw && bx < x1 && y0 < by + bh && by < y1) { bad.push(`badge "${t.t}" (${t.at}) on a board at ${bx},${by} ${bw}x${bh}`); break; }
        }
        return { bad, seen: badges.length ? 1 : 0 };
      };
      judge.fields = ['game.board_px'];
      return sampled('lanternharbor_auto', { LANTERNHARBOR_SEED: '1', ...extra }, range(1200, 2700, 20), [2100], tag, judge);
    },
  },
  'facet-ghost': {
    async run(tag) {
      const bars = /pts$|stones$|^(Guild|Player|Odile|Pieter|Sabine|Joost)/;
      const judge = (a, st) => {
        const c = covered(a).filter((t) => bars.test(t.t));
        return { bad: c.map((t) => `"${t.t}" (${t.at}) covered on a name bar`), seen: num(st['facet.ui_mode']) === 1 ? 1 : 0 };
      };
      judge.fields = ['facet.ui_mode'];
      /* the person picks the market's first card with the pointer: the card is chosen, its plaques up, the move named */
      const before = async (h) => {
        await h.step(120);
        const P = await player(h, { prefixes: ['facet.'] });
        const s = await P.look();
        const i = (s.active || []).slice(0, s.active_n).indexOf(6);
        if (i < 0) throw new Error('the market\'s first card is not on the table');
        await P.click(s.active_xy[2 * i], s.active_xy[2 * i + 1], 30); /* the first click points at it */
        await P.click(s.active_xy[2 * i], s.active_xy[2 * i + 1], 40); /* the second chooses it */
      };
      const h0 = await sampled('facet', { FACET_SEATS: 'p,c1,c1,c1', FACET_SEED: '2', FACET_NO_HOWTO: '1' }, [240], [240], tag, judge, { before });
      return h0;
    },
  },
  'ashlar-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* four computer seats at the table's own pace: the box swept over every card, wonder and panel part in turn */
      const zones = [[0, 0, 0.225, 0.13], [0.775, 0, 1, 0.13], [0, 0.715, 0.225, 0.845], [0.775, 0.715, 1, 0.845]];
      return sampled('ashlar', { ASHLAR_SEATS: 'c1,c2,c0,c1', ASHLAR_SEED: '5', ASHLAR_HELP: '0', BK_TIP_SWEEP: '1', ...extra }, range(300, 900, 4), [], tag, tipJudge(zones, 'a seat panel'));
    },
  },
  'atlasmarch-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* three computer seats (the widest panels), the box swept over the map, the hand and the panels */
      const zones = [[0, 0, 0.344, 0.135], [0.345, 0, 0.665, 0.135], [0.666, 0, 1, 0.135]]; /* the three panels */
      return sampled('atlasmarch_auto', { ATLASMARCH_SEATS: 'c1,c1,c1', ATLASMARCH_SEED: '3', BK_TIP_SWEEP: '1', ...extra }, range(1200, 1800, 4), [], tag, tipJudge(zones, 'a seat panel'));
    },
  },
  'hoardwake-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* a person's first turn against two computers, the box swept over every room, card and panel; then the pointer
       * resting on the Gate Hall (the box that covered the prompt bar) */
      const zones = [[340 / 1280, 568 / 720, 944 / 1280, 620 / 720], [0, 0.215, 0.255, 0.418], [0, 0.42, 0.255, 0.625], [0, 470 / 720, 0.255, 712 / 720]];
      const env = { HOARDWAKE_SEATS: 'p,c1,c1', HOARDWAKE_SEED: '1', HOARDWAKE_HELP: '0', ...extra };
      const a = await sampled('hoardwake', { ...env, BK_TIP_SWEEP: '1' }, range(300, 700, 4), [], tag, tipJudge(zones, 'the prompt bar or a panel'));
      const b = await sampled('hoardwake', { ...env, BK_TIP_POINTER: '0.318,0.68' }, [420], [420], `${tag}-gatehall`, tipJudge(zones, 'the prompt bar or a panel'));
      return { bad: [...a.bad, ...b.bad.map((x) => `Gate Hall, ${x}`)], seen: a.seen + b.seen, frames: a.frames + b.frames };
    },
  },
  'cupola-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* a person's turn against a computer, the box swept over every space, builder, label and panel: the computer's
       * panel (right) and the line under the panels saying what happens now stay clear */
      const zones = [[0, 0.01, 0.5, 0.155], [0.5, 0.01, 1, 0.155], [0.2, 0.16, 0.8, 0.225]];
      return sampled('cupola', { CUPOLA_SEATS: 'p,c1', CUPOLA_SEED: '3', CUPOLA_HELP: '0', CUPOLA_GIFTS: '0', BK_TIP_SWEEP: '1', ...extra }, range(300, 700, 4), [400], tag, tipJudge(zones, 'a seat panel or the line under them'));
    },
  },
  'larchmere-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* four computer seats, the box swept over every space, tile, die, plate part and the season track */
      const plates = (st) => {
        const p = st['lm.plate_px'] || [];
        const W = p[16], H = p[17];
        if (!(W > 0 && H > 0)) throw new Error('no lm.plate_px canvas size (a cart before the plates were published?)');
        const z = [];
        for (let i = 0; i < 16; i += 4) if (p[i + 2] > 0) z.push([p[i] / W, p[i + 1] / H, (p[i] + p[i + 2]) / W, (p[i + 1] + p[i + 3]) / H]);
        /* the plate of the estate the thing is on (the nearest plate above it, across it) is that seat's own words: a box
         * too tall for the gap between two plates may cover it, never another seat's */
        const b = st['bk.tip_box'] || [];
        const tx = (b[6] + b[8] / 2) / b[4], ty = (b[7] + b[9] / 2) / b[5];
        let own = -1;
        z.forEach(([x0, y0, x1], k) => { if (tx >= x0 && tx <= x1 && y0 <= ty && (own < 0 || y0 > z[own][1])) own = k; });
        return z.filter((_, k) => k !== own);
      };
      return sampled('larchmere_auto', { LARCHMERE_SEED: '5', BK_TIP_SWEEP: '1', ...extra }, range(600, 1400, 4), [1000], tag, tipJudge(plates, 'another seat\'s plate', ['lm.plate_px']));
    },
  },
  'tideholm-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* four computer seats, the box swept over every land, token, harbour, piece and panel part: the panels down the
       * left (th_hud_panel_rect with four seats) */
      const h = (0.832 - 0.01 * 3) / 4, zones = [0, 1, 2, 3].map((i) => [0.008, 0.012 + (h + 0.01) * i, 0.236, 0.012 + (h + 0.01) * i + h]);
      return sampled('tideholm_auto', { TIDEHOLM_SEATS: 'c1,c2,c0,c1', TIDEHOLM_SEED: '5', TIDEHOLM_MAP: 'wild', BK_TIP_SWEEP: '1', ...extra }, range(900, 1700, 4), [1300], tag, tipJudge(zones, 'a seat panel'));
    },
  },
  'tideholm-setup-tips': {
    switchControl: { BK_TIP_TEST_NO_AVOID: '1' },
    async run(tag, extra = {}) {
      /* a person and two computers on the setup card (no map named: people choose the island), the box swept over the
       * island plaques: the card's title bar and the three panels (th_hud_panel_rect with three seats) */
      const zones = [[0.3, 0.02, 0.78, 0.09], ...[0, 1, 2].map((i) => [0.008, 0.012 + 0.28 * i, 0.258, 0.012 + 0.28 * i + 0.27])];
      /* the pointer resting on each island plaque down the pier in turn (shares of the canvas), a box beside each */
      const plaques = ['0.855,0.28', '0.862,0.345', '0.87,0.415', '0.88,0.485', '0.89,0.555', '0.9,0.625'];
      const res = { bad: [], seen: 0, frames: 0 };
      for (const [k, at] of plaques.entries()) {
        const r = await sampled('tideholm', { TIDEHOLM_SEATS: 'p,c1,c1', TIDEHOLM_SEED: '5', BK_TIP_POINTER: at, ...extra }, range(200, 240, 8), [240], `${tag}-p${k}`, tipJudge(zones, 'the island card\'s title or a seat panel'));
        res.bad.push(...r.bad.map((x) => `plaque ${k}, ${x}`)), res.seen += r.seen, res.frames += r.frames;
      }
      return res;
    },
  },
  'atlasmarch-dice': {
    async run(tag) {
      const FIGHT = new Set([6, 7, 8, 9]); /* AM_PH_ATTACK, BATTLE, OCCUPY, DRAW */
      const judge = (a, st) => {
        const lab = (a?.texts || []).filter((t) => /attack .*defence/.test(t.t));
        const ph = num(st['am.phase']);
        const bad = [];
        for (const t of lab) {
          if (/-0\b/.test(t.t)) bad.push(`"${t.t}" says -0`);
          if (!FIGHT.has(ph)) bad.push(`"${t.t}" shown in phase ${ph}, after the fighting`);
        }
        return { bad, seen: lab.length ? 1 : 0 };
      };
      judge.fields = ['am.phase'];
      return sampled('atlasmarch_auto', { ATLASMARCH_SEATS: 'c1,c1,c1,c1', ATLASMARCH_SEED: '3' }, range(900, 3300, 40), [1800], tag, judge);
    },
  },
};
for (const w of wanted) if (!SCENARIOS[w]) { console.error(`FAIL no scenario ${w}`); process.exit(1); }

let failed = 0;
const summary = [];
for (const name of wanted.length ? wanted : Object.keys(SCENARIOS)) {
  const S = SCENARIOS[name];
  const runs = [];
  if (OLD) {
    if (S.switchControl) continue; /* its control is a switch, run with it (the old carts have no such field) */
    runs.push({ kind: 'old', tag: `${name}-old`, fn: async () => { process.env.BG_CART_DIR = OLD; try { return await S.run(`${name}-old`); } finally { delete process.env.BG_CART_DIR; } } });
  } else {
    runs.push({ kind: 'now', tag: name, fn: () => S.run(name) });
    if (S.switchControl) runs.push({ kind: 'control', tag: `${name}-control`, fn: () => S.run(`${name}-control`, S.switchControl) });
  }
  for (const r of runs) {
    let res;
    try { res = await r.fn(); } catch (e) { res = { error: e.message, bad: [], seen: 0, frames: 0 }; }
    summary.push({ scenario: name, run: r.kind, ...res });
    writeFileSync(join(OUT, `${GPU}-${r.tag}.json`), JSON.stringify(res, null, 1));
    const shown = res.bad.slice(0, 6).join('; ');
    if (r.kind === 'now') {
      const ok = !res.error && res.seen > 0 && res.bad.length === 0;
      if (!ok) failed++;
      console.log(`${ok ? 'ok  ' : 'FAIL'} ${name} [${GPU}]: ${res.error ? res.error : `${res.bad.length} overlap(s) in ${res.frames} frame(s), the thing looked at shown in ${res.seen}`}${shown ? ': ' + shown : ''}`);
    } else {
      const caught = !res.error && res.bad.length > 0;
      if (!caught) failed++;
      console.log(`${caught ? 'CONTROL' : 'FAIL CONTROL'} ${name} [${GPU}] ${r.kind === 'old' ? 'on the carts before the change' : 'with ' + JSON.stringify(S.switchControl)}: ${res.error ? res.error : `${res.bad.length} overlap(s) in ${res.frames} frame(s)`}${caught ? ': caught' : ': NOT caught'}${shown ? ' (' + shown + ')' : ''}`);
    }
  }
}
writeFileSync(join(OUT, `${GPU}-summary.json`), JSON.stringify(summary, null, 1));
process.exit(failed ? 1 : 0);
