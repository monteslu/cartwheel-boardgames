// Ochre Row's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01 (seed 2), so the script stands alone without out/; a
// newer out/tutorial/ochrerow/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"ending":[{"name":"scene claim","frame":1095},{"name":"claimed","frame":1469},{"name":"scene tips","frame":2378},{"name":"scene results","frame":3673},{"name":"end","frame":4570}],"main":[{"name":"scene goal","frame":2},{"name":"scene table","frame":1308},{"name":"scene gather","frame":2878},{"name":"scene free","frame":3299},{"name":"scene paid","frame":3735},{"name":"pay","frame":4168},{"name":"scene refine","frame":4402},{"name":"refine steps","frame":4708},{"name":"scene swap","frame":5132},{"name":"swap plaques","frame":5598},{"name":"scene rest","frame":6062},{"name":"end","frame":6481}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/ochrerow/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'ochrerow',
  title: 'Ochre Row',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#d19a3a',
  tagline: 'Turn cheap ochre into fine pigments, and sell them to the painters for points.',
};

const LOG = ['or.flow', 'or.seat', 'or.phase', 'or.ui_mode', 'or.decisions', 'or.turns', 'or.goods', 'or.hands', 'or.played', 'or.ncomm',
  'or.score', 'or.pad_kinds', 'or.over', 'or.finished', 'or.winner'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 21.76, at: [0.60, 8.86, 14.30, 17.14] },
  table: { dur: 26.16, at: [0.60, 8.16, 11.85, 15.13, 20.27] },
  gather: { dur: 10.96, at: [0.60, 5.64] },
  free: { dur: 11.76, at: [0.60, 4.28, 8.44] },
  paid: { dur: 13.32, at: [0.60, 5.43, 9.53] },
  swap: { dur: 17.14, at: [0.60, 6.18, 11.42] },
  refine: { dur: 13.82, at: [0.60, 5.51, 9.59] },
  rest: { dur: 9.24, at: [0.60, 4.30] },
  claim: { dur: 21.39, at: [0.60, 5.65, 8.84, 16.29] },
  results: { dur: 14.45, at: [0.60, 7.26] },
  tips: { dur: 16.65, at: [0.60, 5.38, 10.00] },
};
const fr = (s) => Math.round(s * 60);

/** a clip's first frame: the mark of the schedule last built (out/tutorial/ochrerow/<capture>-built.json), else the fallback */
function fromMark(capture, name, fallback, after = 0) {
  try {
    const m = JSON.parse(builtText(capture)).marks.find((x) => x.name === name);
    if (m) return m.frame + after;
  } catch { /* not built here yet */ }
  return fallback;
}

// Shots at the narrated moments, from the marks of the schedule just built (out/tutorial/ochrerow/<capture>-built.json,
// written by scenario.mjs build before the check runs): [mark name, seconds after it]. Once a build is looked at, these
// become fixed frame lists.
function shotsAt(capture, frames, list) {
  let marks;
  try { marks = JSON.parse(builtText(capture)).marks; } catch { return []; }
  const out = [];
  for (const [name, sec] of list) {
    const m = marks.find((x) => x.name === name);
    if (m) out.push(Math.min(frames, m.frame + fr(sec)));
  }
  return [...new Set(out)].sort((a, b) => a - b);
}

// the table's targets (game.h) and the kinds of move choosing one starts (or.kind; rules.h OR_MV_*)
const TG = { COMM: 0, ROW: 5, HAND: 11, GOOD: 35, REST: 39, OK: 40, ALT: 41, ALT2: 42 };
const MV = { gather: 1, refine: 2, swap: 3, take: 4, claim: 5, rest: 6, drop: 7 };
const UI = { BROWSE: 0, REFINE: 1, SWAP: 2, PAY: 3 };

/** the lit targets, their kinds and their spots on the picture */
function lit(s) {
  const n = s['or.active_n'], out = [];
  for (let i = 0; i < n; i++) out.push({ t: s['or.active'][i], kind: s['or.kind'][i], x: s['or.active_xy'][2 * i], y: s['or.active_xy'][2 * i + 1] });
  return out;
}
const isLit = (s, t) => lit(s).some((x) => x.t === t);
/** the person (Amber, seat 0) to act, nothing half chosen */
const myTurn = (s) => s['or.flow'] === 1 && s['or.seat'] === 0 && s['or.phase'] === 0 && !s['or.cpu_seat'] && s['or.active_n'] > 0 && s['or.ui_mode'] === UI.BROWSE && !s['or.over'];

/** a press at an absolute frame (as soon as it can when that frame has passed) */
async function pressAt(play, at, button = 'south') { await play.tapAt(at, button, { settle: 8 }); }

/** walk the cursor with the d-pad to a lit target, one press every `gap` frames, toward it on the picture */
async function walkTo(play, target, gap = 10) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 30; n++) {
    const cur = s['or.cursor'];
    if (cur === target) return s;
    const L = lit(s), to = L.find((x) => x.t === target), from = L.find((x) => x.t === cur);
    if (!to) throw new Error(`build: target ${target} is not lit (${L.map((x) => x.t)})`);
    if (!from) { await play.tap('right', { after: gap, settle: 6 }); s = await play.state(); continue; }
    const dx = to.x - from.x, dy = to.y - from.y;
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up', dy > 0 ? 'up' : 'down', dx > 0 ? 'left' : 'right']
      : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left', dx > 0 ? 'left' : 'right', dy > 0 ? 'up' : 'down'];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[0];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: gap, len: 3, settle: 6 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${target} (at ${s['or.cursor']})`);
}
/** walk to a target, then confirm at frame `at` */
async function chooseAt(play, target, at) {
  await walkTo(play, target);
  await pressAt(play, at);
}
/** the first lit hand card of a kind */
const handOf = (s, kind) => (lit(s).find((x) => x.t >= TG.HAND && x.t < TG.GOOD && x.kind === kind) || {}).t;

/** a scene's steps: a failure marks MISSED and the build carries on to the end */
async function step(play, id, fn) {
  try { await fn(); } catch (e) {
    await play.mark(`MISSED ${id}: ${String(e && e.message || e).slice(0, 160)}`);
    await settleTurn(play);
  }
}
/** after a miss: step back out of a half-made choice, then finish the person's turn on whatever the cursor offers */
async function settleTurn(play) {
  try {
    const d0 = (await play.state())['or.decisions'];
    for (let i = 0; i < 8; i++) {
      const s = await play.state();
      if (s['or.flow'] !== 1 || s['or.over'] || s['or.seat'] !== 0 || s['or.cpu_seat'] || s['or.decisions'] > d0) return;
      if (s['or.ui_mode'] !== UI.BROWSE && i < 2) await play.tap('east', { after: 4, settle: 8 });
      else await play.tap('south', { after: 4, settle: 10 });
    }
  } catch { /* the next scene's wait says where it stands */ }
}
const waitTurn = (play, what) => play.waitFor(myTurn, { every: 4, limit: 3000, what });

export const captures = {
  // A person (Amber) on one pad against a Normal computer trader (Indigo), seed 2, the computer quick (OCHREROW_FAST).
  // The how-to-play card, the table, then Amber's first six turns, one move kind a turn, each at the moment the
  // narration names it: play the gather card (the cursor starts on it), take the free first trade card (in this seed a
  // swap: three ochre for a cinnabar and a malachite), take the second card leaving a cube on the first, play the
  // starting refine card (ochre to cinnabar, then that cube on to malachite), play the swap once, and rest. Seed 2 was
  // picked with a headless run of the rules and the computer (every computer level and search seed tried): the free
  // card is that swap in each, and she can pay for it on her fifth turn.
  main: {
    app: 'ochrerow',
    seed: 1,
    env: { OCHREROW_SEATS: 'p,c1', OCHREROW_SEED: '2', OCHREROW_FAST: '1', OCHREROW_ONE_MATCH: '1' },
    log: LOG,
    frames: 8400,
    pad: [[1272, 'south'], [3288, 'south'], [3465, 'up'], [3712, 'south'], [4071, 'up'], [4090, 'right'], [4157, 'south'], [4283, 'south'], [4391, 'south'], [4508, 'down'], [4527, 'left'], [4697, 'south'], [4865, 'south'], [4886, 'right'], [5013, 'south'], [5121, 'south'], [5238, 'down'], [5257, 'left'], [5587, 'south'], [6057, 'south'], [6174, 'right'], [6193, 'right'], [6212, 'right'], [6231, 'down'], [6386, 'south']],
    expect: [
      { frame: 8400, state: { 'or.pad_kinds': (v) => v[MV.gather] >= 1 && v[MV.take] >= 2 && v[MV.rest] >= 1 }, why: 'gather, two takes and a rest played from the pad' },
      { frame: 8400, state: { 'or.pad_kinds': (v) => v[MV.refine] >= 1 }, why: 'the refine played from the pad' },
      { frame: 8400, state: { 'or.pad_kinds': (v) => v[MV.swap] >= 1 }, why: 'the swap played from the pad' },
      { frame: 8400, state: { 'or.flow': 1, 'or.decisions': (v) => v >= 10 }, why: 'the match goes on, ten moves or more made' },
    ],
    shots: shotsAt('main', 8400, [['scene goal', 3], ['scene table', 2], ['scene table', 16], ['scene gather', 3], ['scene gather', 9],
      ['scene free', 1.5], ['scene free', 7.5], ['scene paid', 6.5], ['pay', 1.5], ['scene paid', 12], ['scene refine', 4], ['refine steps', 1], ['scene refine', 9.2], ['scene refine', 13.5], ['scene swap', 4], ['swap plaques', 1], ['scene swap', 11.5], ['scene rest', 3], ['scene rest', 8.5]]),
    async build(play) {
      const marks = {};
      const sc = async (id) => { marks[id] = await play.now(); await play.mark(`scene ${id}`); return marks[id]; };
      // the how-to-play card opens with the match: the goal scene runs over it, and it closes at its end
      let G = 0;
      await step(play, 'goal', async () => {
        await play.waitFor((s) => s['or.flow'] === 0 && s['or.in_match'] !== 0, { every: 2, what: 'the how-to-play card' });
        G = await sc('goal');
        await pressAt(play, G + fr(T.goal.dur - 0.6));
      });
      // the table, Amber to move; the cursor stands on her gather card
      let S = 0;
      await step(play, 'table', async () => {
        await waitTurn(play, "Amber's first turn");
        await play.until(G + fr(T.goal.dur));
        S = await sc('table');
      });
      await step(play, 'gather', async () => {
        await play.until(S + fr(T.table.dur));
        const A = await sc('gather');
        const s = await play.state(), g = handOf(s, MV.gather);
        if (g === undefined) throw new Error('build: no gather card lit');
        await chooseAt(play, g, A + fr(T.gather.at[1] + 1.2));
        await play.waitFor((x) => x['or.pad_kinds'][MV.gather] >= 1, { every: 2, limit: 60, what: 'the gather' });
      });
      // Indigo's turn passes; then the free card
      await step(play, 'free', async () => {
        await waitTurn(play, "Amber's second turn");
        const A = await sc('free');
        await play.until(A + fr(T.free.at[0] + 2.0));
        await chooseAt(play, TG.ROW, A + fr(T.free.at[1] + 2.6));
        await play.waitFor((s) => s['or.pad_kinds'][MV.take] >= 1, { every: 2, limit: 120, what: 'the free take' });
      });
      await step(play, 'paid', async () => {
        await waitTurn(play, "Amber's third turn");
        const A = await sc('paid');
        await play.until(A + fr(T.paid.at[1]));
        await chooseAt(play, TG.ROW + 1, A + fr(T.paid.at[1] + 1.6));
        let s = await play.waitFor((x) => x['or.ui_mode'] === UI.PAY, { every: 2, limit: 60, what: 'the pay step' });
        await play.mark('pay');
        // leave an ochre on the first card, then Take card
        const g = lit(s).find((x) => x.t === TG.GOOD) ? TG.GOOD : lit(s).find((x) => x.t > TG.GOOD && x.t < TG.REST).t;
        await chooseAt(play, g, A + fr(T.paid.at[2] - 0.4));
        s = await play.state();
        if (s['or.ui_mode'] === UI.PAY) await chooseAt(play, TG.OK, A + fr(T.paid.at[2] + 1.4));
        await play.waitFor((x) => x['or.pad_kinds'][MV.take] >= 2, { every: 2, limit: 120, what: 'the paid take' });
      });
      await step(play, 'refine', async () => {
        await waitTurn(play, "Amber's fourth turn");
        const A = await sc('refine');
        let s = await play.state();
        const c = handOf(s, MV.refine);
        if (c === undefined) throw new Error('build: the refine card is not lit');
        await play.until(A + fr(T.refine.at[0] + 1.0));
        await chooseAt(play, c, A + fr(T.refine.at[1] - 0.6));
        s = await play.waitFor((x) => x['or.ui_mode'] === UI.REFINE, { every: 2, limit: 60, what: 'the refine steps' });
        await play.mark('refine steps');
        // one ochre up to cinnabar, then that cinnabar up to malachite
        await chooseAt(play, TG.GOOD, A + fr(T.refine.at[1] + 2.2));
        s = await play.state();
        if (s['or.ui_mode'] === UI.REFINE) await chooseAt(play, isLit(s, TG.GOOD + 1) ? TG.GOOD + 1 : TG.GOOD, A + fr(T.refine.at[2] + 0.6));
        s = await play.state();
        if (s['or.ui_mode'] === UI.REFINE) await chooseAt(play, TG.OK, A + fr(T.refine.at[2] + 2.4));
        await play.waitFor((x) => x['or.pad_kinds'][MV.refine] >= 1, { every: 2, limit: 120, what: 'the refine' });
      });
      // the free card is a swap: three ochre for a cinnabar and a malachite, played once
      await step(play, 'swap', async () => {
        await waitTurn(play, "Amber's fifth turn");
        const A = await sc('swap');
        const s = await play.state(), c = handOf(s, MV.swap);
        if (c === undefined) throw new Error(`build: no swap card she can pay for (lit ${lit(s).map((x) => `${x.t}:${x.kind}`)})`);
        await play.until(A + fr(T.swap.at[0] + 1.0));
        await chooseAt(play, c, A + fr(T.swap.at[1] + 1.4));
        const x = await play.waitFor((y) => y['or.ui_mode'] === UI.SWAP || y['or.pad_kinds'][MV.swap] >= 1, { every: 2, limit: 60, what: 'the swap plaques' });
        await play.mark('swap plaques');
        if (x['or.ui_mode'] === UI.SWAP) await chooseAt(play, TG.OK, A + fr(T.swap.at[2] + 4.0));
        await play.waitFor((y) => y['or.pad_kinds'][MV.swap] >= 1, { every: 2, limit: 120, what: 'the swap' });
      });
      await step(play, 'rest', async () => {
        await waitTurn(play, "Amber's sixth turn");
        const A = await sc('rest');
        await play.until(A + fr(T.rest.at[0] + 1.0));
        await chooseAt(play, TG.REST, A + fr(T.rest.at[1] + 1.0));
        await play.waitFor((x) => x['or.pad_kinds'][MV.rest] >= 1, { every: 2, limit: 120, what: 'the rest' });
      });
      await play.until(Math.min(8400 - 2, (await play.now()) + 90));
      await play.mark('end');
    },
  },
  // The match played on to its end at a brisk pace, seed 11 against an Easy trader: the person confirms what the
  // cursor offers every dozen frames (as the newcomer gate does), but walks to a commission and claims it whenever one
  // is lit; the first claim is slowed down for the narration. The results card stays up (OCHREROW_ONE_MATCH).
  ending: {
    app: 'ochrerow',
    seed: 1,
    env: { OCHREROW_SEATS: 'p,c0', OCHREROW_SEED: '11', OCHREROW_FAST: '1', OCHREROW_ONE_MATCH: '1' },
    log: LOG,
    frames: 7800,
    pad: [[8, 'south'], [27, 'south'], [42, 'south'], [57, 'south'], [72, 'south'], [87, 'south'], [108, 'south'], [123, 'south'], [138, 'south'], [153, 'south'], [168, 'south'], [195, 'south'], [210, 'south'], [225, 'south'], [240, 'south'], [261, 'south'], [276, 'south'], [291, 'south'], [306, 'south'], [339, 'south'], [354, 'south'], [375, 'south'], [390, 'south'], [405, 'south'], [420, 'south'], [435, 'south'], [450, 'south'], [465, 'south'], [480, 'south'], [507, 'south'], [522, 'south'], [537, 'south'], [552, 'south'], [567, 'south'], [582, 'south'], [597, 'south'], [612, 'south'], [627, 'south'], [660, 'south'], [675, 'south'], [690, 'south'], [705, 'south'], [720, 'south'], [747, 'south'], [762, 'south'], [777, 'south'], [804, 'south'], [819, 'south'], [834, 'south'], [849, 'south'], [864, 'south'], [879, 'south'], [894, 'south'], [909, 'south'], [930, 'south'], [945, 'south'], [960, 'south'], [975, 'south'], [996, 'south'], [1011, 'south'], [1026, 'south'], [1041, 'south'], [1056, 'south'], [1071, 'south'], [1086, 'south'], [1237, 'up'], [1256, 'up'], [1275, 'left'], [1458, 'south'], [2382, 'up'], [2395, 'up'], [2408, 'south'], [2429, 'south'], [2444, 'south'], [2463, 'south'], [2478, 'south'], [2505, 'south'], [2526, 'south'], [2547, 'south'], [2562, 'south'], [2583, 'south'], [2598, 'south'], [2613, 'south'], [2628, 'south'], [2649, 'south'], [2664, 'south'], [2691, 'south'], [2706, 'south'], [2721, 'south'], [2736, 'south'], [2751, 'south'], [2766, 'south'], [2781, 'south'], [2802, 'south'], [2817, 'south'], [2832, 'south'], [2853, 'south'], [2874, 'south'], [2889, 'south'], [2904, 'south'], [2919, 'south'], [2934, 'south'], [2949, 'south'], [2964, 'south'], [2997, 'south'], [3012, 'south'], [3027, 'south'], [3042, 'south'], [3063, 'south'], [3078, 'south'], [3093, 'south'], [3108, 'south'], [3123, 'south'], [3138, 'south'], [3153, 'south'], [3166, 'left'], [3179, 'up'], [3192, 'left'], [3205, 'left'], [3218, 'left'], [3231, 'up'], [3244, 'left'], [3257, 'south'], [3278, 'south'], [3293, 'south'], [3308, 'south'], [3323, 'south'], [3342, 'up'], [3355, 'up'], [3368, 'south'], [3395, 'south'], [3416, 'south'], [3437, 'south'], [3452, 'south'], [3473, 'south'], [3488, 'south'], [3503, 'south'], [3518, 'south'], [3539, 'south'], [3554, 'south'], [3569, 'south'], [3584, 'south'], [3599, 'south'], [3612, 'up'], [3625, 'right'], [3638, 'right'], [3651, 'up'], [3664, 'south']],
    expect: [
      { frame: 7800, state: { 'or.flow': 2, 'or.finished': 1 }, why: 'the match ended; the results card is up' },
      { frame: 7800, state: { 'or.pad_kinds': (v) => v[MV.claim] >= 1 }, why: 'Amber claimed a commission from the pad' },
      { frame: 7800, state: { 'or.score': (v) => v[0] > v[1] }, why: 'Amber ends ahead of the Easy trader' },
    ],
    shots: shotsAt('ending', 7800, [['scene claim', 2], ['scene claim', 5.5], ['claimed', 1], ['claimed', 6], ['scene tips', 3], ['scene tips', 12],
      ['scene results', 2], ['scene results', 10]]),
    async build(play) {
      let claimed = false;
      await step(play, 'ending', async () => {
        await play.waitFor((s) => s['or.flow'] === 0, { every: 2, what: 'the how-to-play card' });
        await play.tap('south', { after: 6, settle: 10 });
        for (;;) {
          const s = await play.state(), f = s['cw.frame'];
          if (s['or.flow'] === 2 || s['or.over']) break;
          if (f > 7000) throw new Error('build: the match did not end in time');
          const mine = s['or.flow'] === 1 && s['or.seat'] === 0 && !s['or.cpu_seat'] && s['or.active_n'] > 0;
          if (!mine) { await play.wait(6); continue; }
          const comm = s['or.phase'] === 0 && s['or.ui_mode'] === UI.BROWSE && lit(s).find((x) => x.kind === MV.claim);
          if (comm && !claimed) {
            claimed = true;
            const A = await play.now();
            await play.mark('scene claim');
            await play.until(A + fr(T.claim.at[0] + 1.6));
            await chooseAt(play, comm.t, A + fr(T.claim.at[1] + 0.4));
            await play.mark('claimed');
            await play.until(A + fr(T.claim.dur));
            await play.mark('scene tips');
            continue;
          }
          if (comm) { await walkTo(play, comm.t, 4); await play.tap('south', { after: 4, settle: 6 }); continue; }
          await play.tap('south', { after: 6, settle: 6 });
        }
      });
      await step(play, 'results', async () => {
        await play.waitFor((s) => s['or.flow'] === 2, { every: 4, limit: 900, what: 'the results card' });
        const E = await play.now();
        await play.mark('scene results');
        await play.until(Math.min(7800 - 2, E + fr(T.results.dur) + 30));
      });
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame (two traders; the camera never moves). Measured on art/shot-2.jpg and
// shot-3.jpg; the how-to-play card and the results card from their sizes in main.c (hud_howto, hud_results).
export const targets = {
  howtoGrades: { box: [440, 262, 1040, 72] },     // the four pigments across the card's top
  howtoTurn: { box: [460, 360, 1000, 250] },      // the one-thing-a-turn list
  howtoEnd: { box: [460, 600, 1000, 120] },       // ten cubes at most; the end and the points
  commissions: { box: [236, 192, 692, 156] },
  coins: { box: [282, 128, 232, 66] },
  firstComm: { box: [238, 192, 144, 154] },
  tradeRow: { box: [194, 380, 878, 168] },
  rowFirst: { box: [196, 380, 152, 166] },
  rowSecond: { box: [342, 380, 152, 166] },
  bowls: { box: [180, 590, 470, 116] },
  plaque: { box: [640, 614, 186, 70] },
  hand: { box: [104, 726, 336, 236] },
  played: { box: [996, 730, 262, 248] },
  amberMat: { box: [1206, 144, 480, 382] },
  amberChest: { box: [1214, 182, 176, 340] },
  amberScore: { box: [1484, 150, 120, 40] },
  indigoMat: { box: [1240, 532, 548, 486] },
  topBanner: { box: [466, 8, 768, 96] },
  prompt: { box: [466, 1016, 988, 58] },
  results: { box: [528, 356, 864, 368] },
};

// Clips: game frames of the captures (out/tutorial/ochrerow/<capture>-built.json marks).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Ochre Row, a game of colors and paintings.', say: 'Welcome! Let\'s learn how to play ochre, row, a game of colors and paintings.' },
    { text: 'You are a pigment trader. Turn plain ochre into finer colors, and sell them to painters for points.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 2) }, lines: [
    { text: 'Pigments come in four grades. Yellow ochre is the cheapest, then red cinnabar, green malachite, and blue lapis, the finest.', ring: 'howtoGrades' },
    { text: 'On your turn you do just one thing: play a card, take a card, rest, or claim a commission.', ring: 'howtoTurn' },
    { text: 'The trader with the most points at the end wins.', ring: 'howtoEnd' },
    { text: 'Every hand is open, so you can always see what your rival could do next.' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 1308) }, lines: [
    { text: 'Here is the table. Along the top are the commissions: paintings that want certain cubes. The big number is their points.', ring: 'commissions' },
    { text: 'The first two also carry a gold coin and a silver coin.', ring: 'coins' },
    { text: 'Below them is the row of trade cards you can take.', ring: 'tradeRow' },
    { text: 'We play Amber. Her hand sits along the front, and her played cards go to the right.', ring: [{ target: 'hand', for: 3.2 }, { target: 'played', at: 3.4 }], caption: 'top' },
    { text: 'Her cubes sit in her chest on the right, and the computer trader, Indigo, is just below.', ring: [{ target: 'amberChest', for: 3.0 }, { target: 'indigoMat', at: 3.2 }] },
  ] },
  { id: 'gather', clip: { capture: 'main', from: fromMark('main', 'scene gather', 2878) }, lines: [
    { text: 'Everyone starts with two cards. A gather card simply adds the cubes it shows.', ring: 'hand', caption: 'top' },
    { text: 'The cursor starts on it, so Amber plays it, and two ochre drop into her chest.', ring: [{ target: 'hand', for: 2.6 }, { target: 'amberChest', at: 3.0 }], caption: 'top' },
  ] },
  { id: 'free', clip: { capture: 'main', from: fromMark('main', 'scene free', 3299) }, lines: [
    { text: 'Then the computer takes its turn, and it comes back to Amber.', ring: 'indigoMat' },
    { text: 'The first card in the trade row is free. She takes it into her hand.', ring: 'rowFirst' },
    { text: 'Any cubes lying on a card you take come with it.', ring: 'tradeRow' },
  ] },
  { id: 'paid', clip: { capture: 'main', from: fromMark('main', 'scene paid', 3735) }, lines: [
    { text: 'A card further along costs something: one cube left on each card before it.', ring: 'tradeRow' },
    { text: 'Amber wants the second card, so she leaves an ochre on the first one.', ring: [{ target: 'rowSecond', for: 2.6 }, { target: 'rowFirst', at: 2.8 }] },
    { text: 'That cube waits there for whoever takes the first card later.', ring: 'rowFirst' },
  ] },
  { id: 'refine', clip: { capture: 'main', from: fromMark('main', 'scene refine', 4402) }, lines: [
    { text: 'A refine card raises your cubes. Each step moves one cube up one grade.', ring: 'hand', caption: 'top' },
    { text: 'This one has two steps. Amber raises an ochre to cinnabar.', ring: 'amberChest' },
    { text: 'Then the same cube again, to malachite, and the card is done.', ring: 'amberChest' },
  ] },
  { id: 'swap', clip: { capture: 'main', from: fromMark('main', 'scene swap', 5132) }, lines: [
    { text: 'Swap cards trade cubes. Pay the ones on top of the card, and get the ones below the arrow.', ring: 'hand', caption: 'top' },
    { text: 'The free card Amber took is a swap: three ochre for a cinnabar and a malachite.', say: 'The free card Amber took, is a swap: three ochre for a cinnabar and a malachite.', ring: 'hand', caption: 'top' },
    { text: 'You can swap once, or again and again, as long as you can pay. Amber swaps once.', ring: [{ target: 'plaque', for: 4.0 }, { target: 'amberChest', at: 4.2 }] },
  ] },
  { id: 'rest', clip: { capture: 'main', from: fromMark('main', 'scene rest', 6062) }, lines: [
    { text: 'Played cards stay on the right. To use them again, rest.', ring: 'played', caption: 'top' },
    { text: 'Resting brings every played card back to your hand, and takes your whole turn.', ring: ['played', 'hand'], caption: 'top' },
  ] },
  { id: 'claim', clip: { capture: 'ending', from: fromMark('ending', 'scene claim', 1095) }, lines: [
    { text: 'When your cubes match a commission, claim it. Pay its cubes, and the painting is yours.', ring: 'commissions' },
    { text: 'Amber has the cubes for this one, so she claims it.', ring: 'amberChest' },
    { text: 'The first commission in the row also earns a gold coin, worth three points, and the second a silver coin, worth one.', ring: ['firstComm', 'coins'] },
    { text: 'One more rule: you can keep ten cubes at most. Past ten, you put some back.', ring: 'amberChest' },
  ] },
  { id: 'results', clip: { capture: 'ending', from: fromMark('ending', 'scene results', 3673) }, lines: [
    { text: 'When a trader claims their sixth commission, the round is played out, so everyone has the same number of turns.', ring: 'amberScore' },
    { text: 'Then add up your commissions, your coins, and one point for each cube that is not ochre. The most points wins!', ring: 'results' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: fromMark('main', 'scene rest', 6062, fr(T.rest.dur)) }, lines: [
    { text: 'A few tips. Take cards that work together, like a gather that feeds a swap.', ring: 'tradeRow' },
    { text: 'Watch the commissions, and grab the ones with coins before your rival does.', ring: ['commissions', 'coins'] },
    { text: 'And near the end, raise your leftover ochre. Only the red, green and blue ones are worth points.', ring: 'amberChest' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to open your shop. Have fun!' },
  ] },
];
