// Vinewright's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

export const meta = {
  game: 'vinewright',
  title: 'Vinewright',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#dc6b85',
  tagline: 'Grow a hillside vineyard through the seasons, make wine and fill orders.',
  heardAs: { cellar: ['seller'] }, // said right; the recognizer spells the same sound another way
};

const LOG = ['game.year', 'game.season', 'game.phase', 'game.turn', 'game.mode', 'game.busy', 'game.moves', 'game.cpu_moves',
  'game.score', 'game.ntargets', 'game.over'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  spring: { dur: 13.23, at: [0.60, 5.26] },
  summer: { dur: 21.30, at: [0.60, 7.14, 14.19] },
  plant: { dur: 20.00, at: [0.60, 7.69, 12.01] },
  fall: { dur: 9.48, at: [0.60, 4.76] },
  winter: { dur: 15.41, at: [0.60, 7.01] },
  make: { dur: 11.97, at: [0.60, 4.60] },
  fill: { dur: 15.79, at: [0.60, 7.33, 10.96] },
};
const fr = (s) => Math.round(s * 60);

// The frames the builds marked (out/tutorial/vinewright/<capture>-built.json, the pool job of 2026-12-01): the clips
// start on them and the expect entries and shots follow them.
const M = { 'scene spring': 84, 'scene table': 84, 'scene summer': 878, 'scene plant': 2156, 'scene fall': 3711, 'scene winter': 4037, 'scene make': 4366, 'scene year': 4717, end: 5197 };
// The ending capture's marks (the pool job of 2026-12-01): a newer out/tutorial/vinewright/ending-built.json (a rebuild)
// takes their place.
const E_BUILT = { fill: 1940, over: 4054, end: 4354 };
function endingMark(name) {
  try {
    const m = JSON.parse(readFileSync(new URL('../../../out/tutorial/vinewright/ending-built.json', import.meta.url), 'utf8')).marks.find((x) => x.name === name);
    if (m) return m.frame;
  } catch { /* not built here */ }
  return E_BUILT[name];
}
const E = { fill: endingMark('fill'), over: endingMark('over'), end: endingMark('end') };

// the table's targets: a move's game.target_code is type * 10000 + a * 100 + b (rules.h M_*, the actions A_*); a vine
// card to plant 200000 + its kind; put back 210000
const MT = { WAKE: 0, PLACE: 1, PASS: 2, DONE: 3, PLANT: 4, BUILD: 5, HARVEST: 6, MAKE: 7, FILL: 8, WINE: 14, DECK: 16 };
const ACT = { VINE: 0, TOUR: 1, BUILD: 2, SVISIT: 3, SELL: 4, PLANT: 5, ORDER: 6, HARVEST: 7, TRAIN: 8, WVISIT: 9, MAKE: 10, FILL: 11, JOBS: 12, PLOUGH: 13 };
const PH = { WAKE: 1, PLACE: 2, TASK: 3, FALL: 4, TRIM: 5 };
const SEASON = { SPRING: 0, SUMMER: 1, FALL: 2, WINTER: 3 };
const codes = (s) => s['game.target_code'].slice(0, s['game.ntargets']);
const typeOf = (c) => (c >= 200000 ? -1 : Math.floor(c / 10000));
const argOf = (c) => Math.floor((c % 10000) / 100);
const mine = (s) => s['game.turn'] === 0 && !s['game.busy'] && s['game.ntargets'] > 0 && !s['game.over'] && !s['game.help'];
/** the first target whose code passes */
const find = (s, pred) => codes(s).findIndex(pred);
const placeOn = (s, a) => find(s, (c) => typeOf(c) === MT.PLACE && argOf(c) === a);

/** what a person who follows the help card's pipeline (plant, harvest, make wine, fill orders) picks: the target's worth */
function worth(c, s, placedThisSummer) {
  if (c >= 210000) return -1;
  if (c >= 200000) return 50; // a vine card to plant
  const t = typeOf(c), a = argOf(c);
  const summer = s['game.season'] === SEASON.SUMMER;
  switch (t) {
  case MT.WAKE: return a === 1 ? 12 : a === 0 ? 8 : 10 - a; // a vine card, else early
  case MT.PLACE: {
    if (summer && placedThisSummer >= 2) return 0;
    const v = { [ACT.FILL]: 90, [ACT.MAKE]: 80, [ACT.PLANT]: 75, [ACT.HARVEST]: 70, [ACT.VINE]: 40, [ACT.BUILD]: 35, [ACT.ORDER]: 30,
      [ACT.TRAIN]: 28, [ACT.SVISIT]: 25, [ACT.WVISIT]: 25, [ACT.TOUR]: 20, [ACT.PLOUGH]: 15, [ACT.JOBS]: 10, [ACT.SELL]: 5 };
    return v[a] ?? 5;
  }
  case MT.PASS: return summer && placedThisSummer >= 2 ? 100 : 1;
  case MT.DONE: return 2;
  case MT.FILL: return 90;
  case MT.PLANT: case MT.HARVEST: case MT.MAKE: return 60;
  case MT.BUILD: return 40 + (a === 0 ? 5 : 0);
  case MT.DECK: return a === 3 ? 50 : 40;
  default: return 30;
  }
}
const bestTarget = (s, placed) => { const c = codes(s); let b = 0; c.forEach((x, i) => { if (worth(x, s, placed) > worth(c[b], s, placed)) b = i; }); return b; };

/** walk the cursor with the d-pad to target i, one press at a time, toward it on the screen */
async function walkTo(play, i) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 40; n++) {
    const cur = s['game.cursor'];
    if (cur === i) return;
    const px = s['game.target_px'];
    if (cur < 0) { await play.tap('right', { after: 2, len: 3, settle: 7 }); s = await play.state(); continue; }
    const dx = px[2 * i] - px[2 * cur], dy = px[2 * i + 1] - px[2 * cur + 1];
    const h = dx > 0 ? 'right' : 'left', v = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h, v] : [v, h];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[n % 2];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 7 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${i} (at ${s['game.cursor']})`);
}
async function choose(play, i, at) {
  if (i < 0) throw new Error('build: that choice is not on the table');
  await walkTo(play, i);
  if (at) await play.tapAt(at, 'south');
  else await play.tap('south', { after: 2, len: 3, settle: 8 });
}
const ready = (play, what, limit = 3000) => play.waitFor(mine, { every: 3, limit, what });
/** one scene's steps: a step that cannot be reached marks MISSED and the build carries on */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String((e && e.message) || e).slice(0, 160)}`); }
}
/** the person plays on by worth until pred(state) holds (checked before each choice) */
async function playOn(play, until, { limit = 9000, every = 3, onPick } = {}) {
  let placed = 0, season = -1, year = -1;
  for (;;) {
    const s = await play.waitFor((x) => mine(x) || until(x) || x['game.over'] === 1 || x['cw.frame'] >= limit, { every, limit: 4000, what: 'a choice' });
    if (until(s) || s['game.over'] === 1 || s['cw.frame'] >= limit) return s;
    if (s['game.season'] !== season || s['game.year'] !== year) placed = 0, season = s['game.season'], year = s['game.year'];
    const i = bestTarget(s, placed);
    const c = codes(s)[i];
    if (onPick) await onPick(c, s);
    if (typeOf(c) === MT.PLACE) placed++;
    await choose(play, i);
  }
}

/** play on by worth to the moment pred names (a failure when the game ends or the frames run out first) */
async function reach(play, pred) {
  const s = await playOn(play, pred, { limit: 8400 });
  if (!pred(s)) throw new Error(`build: never reached (year ${s['game.year']}, season ${s['game.season']}, phase ${s['game.phase']})`);
  return s;
}

// Alba's picks in the ending capture, as target index:code (the ending capture says where they come from)
const PLAN = '5:500 9:10500 0:200000 1:40001 8:20000 1:160300 1:10700 0:60100 0:10602 0:10800 1:100 11:10500 0:200001 1:40101 3:10300 0:110100 1:120100 1:10100 3:20000 0:160200 1:10700 0:60100 1:11000 1:70101 1:70002 5:500 4:10200 4:50600 7:20000 1:160300 5:11000 0:70002 2:10900 0:113400 1:10702 0:60100 0:11200 1:200 10:20000 0:160200 4:10900 1:113700 0:60100 4:70202 4:11102 1:81100 2:20000 2:200 10:20000 1:160300 9:11100 0:80400 0:140004 7:11002 2:70202 0:10700 0:60100 1:20000 5:150211 4:500 10:20000 0:160200 8:11000 1:70102 0:70002 2:11100 0:81100 1:11200 1:11200 0:10800 5:500 6:10302 1:110600 0:50000 4:20000 1:160300 0:10700 0:60100 0:10900 1:113000 0:120000 0:150114 0:11200 0:11200 0:11200';

export const captures = {
  // One person (Alba) on one pad against a Normal computer (Bruno), year one at the game's own pace: the dawn row
  // (a vine card), a vine planted in summer, then a pass to keep workers for winter; a winter visitor drawn in fall;
  // a field harvested and wine made in winter; the year's end. Each choice waits on its line, and the cursor walks to
  // it with the d-pad (the game's cursor starts on the first choice, so a person picks with the d-pad).
  main: {
    app: 'vinewright',
    seed: 1,
    env: { VINEWRIGHT_SEATS: 'p,c1', VINEWRIGHT_SEED: '5' },
    log: LOG,
    frames: 9000,
    pad: [[86, 'right'], [556, 'south'], [2158, 'down'], [2170, 'down'], [2182, 'down'], [2194, 'down'], [2206, 'down'], [2312, 'south'], [2420, 'south'], [2516, 'south'], [3358, 'down'], [3370, 'down'], [3382, 'down'], [3394, 'down'], [3406, 'down'], [3418, 'south'], [3713, 'right'], [3927, 'south'], [4039, 'down'], [4229, 'south'], [4337, 'south'], [4368, 'down'], [4380, 'down'], [4546, 'south'], [4666, 'south'], [4706, 'south']],
    expect: [
      { frame: M['scene spring'] + 20, state: { 'game.year': 1, 'game.season': SEASON.SPRING, 'game.turn': 0 }, why: 'year one, spring: Alba picks a dawn row' },
      { frame: M['scene summer'] + 20, state: { 'game.season': SEASON.SUMMER, 'game.turn': 0 }, why: 'summer: Alba places a worker' },
      { frame: M['scene fall'] + 10, state: { 'game.season': SEASON.FALL }, why: 'fall: the visitor decks' },
      { frame: M['scene winter'] + 10, state: { 'game.season': SEASON.WINTER, 'game.turn': 0 }, why: 'winter' },
      { frame: M['scene year'] + 60, state: { 'game.year': 2 }, why: 'year two began' },
    ],
    shots: [...new Set([M['scene spring'] + 60, M['scene spring'] + fr(T.spring.at[1] + 4), M['scene summer'] + 60, M['scene plant'] + fr(T.plant.at[0] + 3.5),
      M['scene plant'] + fr(T.plant.at[0] + 5.5), M['scene plant'] + fr(T.plant.at[1] + 2), M['scene fall'] + fr(3), M['scene winter'] + fr(4),
      M['scene make'] + fr(3), M['scene make'] + fr(6), M['scene year'] + 30, M['scene year'] + 200].filter((f) => f > 0 && f <= 9000))].sort((a, b) => a - b),
    async build(play) {
      let S = 0;
      await step(play, 'spring', async () => {
        const s = await play.waitFor((x) => mine(x) && x['game.phase'] === PH.WAKE, { every: 2, limit: 2000, what: 'the dawn track' });
        S = s['cw.frame'];
        await play.mark('scene spring');
        await play.mark('scene table');
        const row1 = find(s, (c) => typeOf(c) === MT.WAKE && argOf(c) === 1);
        await choose(play, row1 >= 0 ? row1 : find(s, (c) => typeOf(c) === MT.WAKE), S + fr(T.spring.at[1] + 2.6));
      });
      await step(play, 'summer', async () => {
        const s = await reach(play, (x) => mine(x) && x['game.phase'] === PH.PLACE && x['game.season'] === SEASON.SUMMER);
        const U = Math.max(s['cw.frame'], S + fr(T.spring.dur));
        await play.until(U);
        await play.mark('scene summer');
        const P = U + fr(T.summer.dur);
        await play.until(P);
        await play.mark('scene plant');
        await choose(play, placeOn(await play.state(), ACT.PLANT), P + fr(T.plant.at[0] + 2.0));
        let x = await ready(play, 'the vine cards');
        await choose(play, find(x, (c) => c >= 200000 && c < 210000), P + fr(T.plant.at[0] + 3.8));
        x = await ready(play, 'the fields');
        await choose(play, find(x, (c) => typeOf(c) === MT.PLANT), P + fr(T.plant.at[0] + 5.4));
        x = await ready(play, 'the next choice');
        if (x['game.phase'] === PH.TASK && find(x, (c) => typeOf(c) === MT.DONE) >= 0) await choose(play, find(x, (c) => typeOf(c) === MT.DONE));
        await play.until(P + fr(T.plant.dur));
        // the rest of summer: pass (keep the workers for winter)
        x = await play.waitFor((y) => mine(y) || y['game.season'] !== SEASON.SUMMER, { every: 3, limit: 3000, what: 'summer going on' });
        if (mine(x) && x['game.season'] === SEASON.SUMMER) await choose(play, find(x, (c) => typeOf(c) === MT.PASS));
      });
      await step(play, 'fall', async () => {
        const s = await reach(play, (x) => mine(x) && x['game.season'] === SEASON.FALL);
        const F = s['cw.frame'];
        await play.mark('scene fall');
        await choose(play, find(s, (c) => typeOf(c) === MT.DECK && argOf(c) === 3), F + fr(T.fall.at[0] + 3.0));
      });
      await step(play, 'winter', async () => {
        const s = await reach(play, (x) => mine(x) && x['game.phase'] === PH.PLACE && x['game.season'] === SEASON.WINTER);
        const W = s['cw.frame'];
        await play.mark('scene winter');
        await choose(play, placeOn(s, ACT.HARVEST), W + fr(T.winter.at[0] + 2.6));
        let x = await ready(play, 'the fields to harvest');
        await choose(play, find(x, (c) => typeOf(c) === MT.HARVEST), W + fr(T.winter.at[0] + 4.4));
        x = await ready(play, 'the next choice');
        if (x['game.phase'] === PH.TASK && find(x, (c) => typeOf(c) === MT.DONE) >= 0) await choose(play, find(x, (c) => typeOf(c) === MT.DONE));
      });
      await step(play, 'make', async () => {
        const s = await reach(play, (x) => mine(x) && x['game.phase'] === PH.PLACE && x['game.season'] === SEASON.WINTER);
        const K = s['cw.frame'];
        await play.mark('scene make');
        await choose(play, placeOn(s, ACT.MAKE), K + fr(T.make.at[0] + 2.4));
        const x = await ready(play, 'the recipes');
        await choose(play, find(x, (c) => typeOf(c) === MT.MAKE), K + fr(T.make.at[0] + 4.4));
      });
      // the rest of the year by worth, to the year's end
      await step(play, 'year', async () => {
        await playOn(play, (x) => x['game.year'] >= 2, { limit: 8400 });
        await play.waitFor((x) => x['game.year'] >= 2, { every: 3, limit: 1200, what: 'year two' });
        await play.mark('scene year');
      });
      await play.until(Math.min(8950, (await play.now()) + 480));
      await play.mark('end');
    },
  },
  // The same table played to the end with short waits (VINEWRIGHT_FAST), Bruno again at Normal. Alba's picks are a
  // fixed plan (target index and what it is, checked at every pick): a headless run of the cart's own match (the rules,
  // the chance seed and Bruno's search as the cart makes them) with Alba choosing by a Normal search, which plants,
  // harvests, makes wine and fills three orders, and wins 20 to 14 in year seven. Her first fill is paced to the fill
  // scene's lines: the fill action, the order, then its wine. Marks: that fill, the end.
  ending: {
    app: 'vinewright',
    seed: 1,
    env: { VINEWRIGHT_SEATS: 'p,c1', VINEWRIGHT_SEED: '5', VINEWRIGHT_FAST: '1' },
    log: LOG,
    frames: 4400,
    pad: [[22, 'right'], [34, 'right'], [46, 'right'], [58, 'right'], [70, 'right'], [82, 'south'], [139, 'down'], [151, 'down'], [163, 'down'], [175, 'down'], [187, 'south'], [200, 'south'], [213, 'right'], [225, 'south'], [254, 'down'], [266, 'down'], [278, 'down'], [290, 'south'], [325, 'right'], [337, 'south'], [366, 'up'], [378, 'up'], [390, 'south'], [403, 'south'], [424, 'south'], [437, 'south'], [484, 'right'], [496, 'south'], [517, 'down'], [529, 'down'], [541, 'down'], [553, 'down'], [565, 'right'], [577, 'down'], [589, 'south'], [602, 'south'], [615, 'right'], [627, 'south'], [668, 'down'], [680, 'down'], [692, 'down'], [704, 'south'], [717, 'south'], [730, 'right'], [742, 'south'], [765, 'south'], [778, 'down'], [790, 'down'], [802, 'down'], [814, 'south'], [831, 'south'], [860, 'down'], [872, 'south'], [885, 'south'], [906, 'down'], [918, 'south'], [931, 'right'], [943, 'south'], [956, 'right'], [968, 'south'], [1031, 'right'], [1043, 'right'], [1055, 'right'], [1067, 'right'], [1079, 'right'], [1091, 'south'], [1162, 'down'], [1174, 'down'], [1186, 'south'], [1199, 'right'], [1211, 'right'], [1223, 'right'], [1235, 'right'], [1247, 'south'], [1284, 'down'], [1296, 'down'], [1308, 'down'], [1320, 'south'], [1357, 'right'], [1369, 'south'], [1406, 'down'], [1418, 'down'], [1430, 'south'], [1443, 'south'], [1462, 'down'], [1474, 'down'], [1486, 'left'], [1498, 'south'], [1511, 'south'], [1530, 'up'], [1542, 'up'], [1554, 'south'], [1567, 'south'], [1580, 'south'], [1625, 'right'], [1637, 'south'], [1672, 'down'], [1684, 'down'], [1696, 'down'], [1708, 'down'], [1720, 'down'], [1732, 'south'], [1759, 'south'], [1810, 'down'], [1822, 'down'], [1834, 'south'], [1847, 'right'], [1859, 'south'], [1872, 'south'], [1885, 'right'], [1897, 'down'], [1909, 'south'], [1942, 'down'], [1954, 'down'], [1966, 'down'], [2096, 'south'], [2109, 'right'], [2240, 'south'], [2269, 'down'], [2281, 'left'], [2293, 'south'], [2366, 'right'], [2378, 'right'], [2390, 'south'], [2449, 'down'], [2461, 'down'], [2473, 'down'], [2485, 'down'], [2497, 'down'], [2509, 'south'], [2548, 'right'], [2560, 'south'], [2613, 'down'], [2625, 'down'], [2637, 'down'], [2649, 'down'], [2661, 'south'], [2674, 'south'], [2687, 'south'], [2736, 'down'], [2748, 'down'], [2760, 'down'], [2772, 'down'], [2784, 'south'], [2797, 'right'], [2809, 'right'], [2821, 'south'], [2840, 'up'], [2852, 'south'], [2865, 'south'], [2884, 'left'], [2896, 'south'], [2909, 'right'], [2921, 'right'], [2933, 'right'], [2945, 'right'], [2957, 'right'], [2969, 'south'], [3012, 'south'], [3059, 'down'], [3071, 'down'], [3083, 'down'], [3095, 'down'], [3107, 'down'], [3119, 'south'], [3186, 'south'], [3227, 'down'], [3239, 'down'], [3251, 'right'], [3263, 'down'], [3275, 'south'], [3288, 'right'], [3300, 'south'], [3313, 'south'], [3358, 'down'], [3370, 'down'], [3382, 'south'], [3395, 'south'], [3414, 'down'], [3426, 'south'], [3439, 'south'], [3452, 'up'], [3464, 'south'], [3499, 'right'], [3511, 'right'], [3523, 'right'], [3535, 'right'], [3547, 'right'], [3559, 'south'], [3622, 'down'], [3634, 'down'], [3646, 'right'], [3658, 'down'], [3670, 'south'], [3683, 'right'], [3695, 'south'], [3708, 'south'], [3737, 'down'], [3749, 'down'], [3761, 'down'], [3773, 'down'], [3785, 'south'], [3820, 'right'], [3832, 'south'], [3861, 'south'], [3874, 'south'], [3919, 'south'], [3932, 'right'], [3944, 'south'], [3957, 'south'], [3970, 'south'], [4003, 'south'], [4030, 'south'], [4043, 'south']],
    expect: [
      { frame: E.fill + fr(T.fill.at[1]), state: { 'game.pad_types': (v) => v[MT.FILL] >= 1 }, why: 'Alba filled a wine order from the pad' },
      { frame: E.over + 30, state: { 'game.over': 1 }, why: 'the game is over' },
      { frame: E.over + 30, state: { 'game.score': (sc) => sc[0] >= 20 && sc[0] > sc[1] && sc[1] >= 10 }, why: 'Alba won, Bruno not far behind' },
    ],
    shots: [...new Set([E.fill + fr(1), E.fill + fr(T.fill.at[0] + 3.2), E.fill + fr(T.fill.at[0] + 5.2), E.fill + fr(T.fill.at[1] + 1),
      E.over - 1000, E.over - 400, E.over + 60, E.over + 200].filter((f) => f > 0 && f <= 9000))].sort((a, b) => a - b),
    async build(play) {
      const plan = PLAN.split(' ').map((x) => x.split(':').map(Number));
      let timed = null;
      await step(play, 'game', async () => {
        for (let k = 0; k < plan.length; k++) {
          const [i, code] = plan[k];
          const s = await play.waitFor((x) => mine(x) || x['game.over'] === 1, { every: 2, limit: 4000, what: `Alba's pick ${k}` });
          if (s['game.over'] === 1) throw new Error(`build: the game ended before pick ${k}`);
          const c = codes(s);
          if (c[i] !== code) throw new Error(`build: pick ${k} wants ${code} at ${i}, the table has ${c[i]} (${c.join(',')})`);
          if (!timed && typeOf(code) === MT.PLACE && argOf(code) === ACT.FILL) {
            const F = s['cw.frame'];
            await play.mark('fill');
            timed = [F + fr(T.fill.at[0] + 2.0), F + fr(T.fill.at[0] + 4.4), F + fr(T.fill.at[0] + 6.0), F + fr(T.fill.at[0] + 7.2)];
          }
          const t = typeOf(code);
          const paced = timed && timed.length && (t === MT.PLACE || t === MT.FILL || t === MT.WINE);
          if (timed && !paced) timed.length = 0;
          await choose(play, i, paced ? timed.shift() : undefined);
        }
      });
      const s = await play.waitFor((x) => x['game.over'] === 1, { every: 3, limit: 3000, what: 'the end of the game' }).catch(() => null);
      if (s) await play.mark('over');
      else await play.mark('MISSED over: the game did not end after the plan');
      await play.until(Math.min(8990, (await play.now()) + 300));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves. Measured on this run's own two-player shots (the
// pool job of 2026-12-01), before the icon polish now in progress: re-measure after it lands.
export const targets = {
  banner: { box: [700, 6, 520, 52] },          // the year, the season, first to 20 points
  board: { box: [688, 204, 546, 656] },
  dawn: { box: [700, 204, 522, 48] },
  summerActions: { box: [708, 288, 254, 334] },
  winterActions: { box: [964, 288, 244, 394] },
  plantAction: { box: [710, 578, 204, 48] },
  harvestAction: { box: [966, 362, 204, 48] },
  wineAction: { box: [966, 522, 204, 48] },
  fillAction: { box: [966, 578, 204, 48] },
  decks: { box: [710, 728, 504, 96] },
  albaEstate: { box: [38, 308, 654, 414] },
  albaFields: { box: [88, 318, 434, 134] },
  albaHand: { box: [58, 564, 344, 154] },
  albaCellar: { box: [508, 314, 184, 134] },
  albaPoints: { box: [334, 530, 344, 50] },
  brunoEstate: { box: [1228, 308, 654, 414] },
  prompt: { box: [50, 1010, 1820, 62] },
  result: { box: [392, 224, 1140, 632] },
};

const from = (name, back = 0) => Math.max(1, M[name] - back);

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Vinewright.' },
    { text: 'Grow a hillside vineyard over the years, make wine, and fill wine orders for points.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: from('scene table'), to: M['scene table'] + 240 }, lines: [
    { text: 'The year someone reaches twenty points is the last one, and the most points wins.', ring: 'banner', caption: 'bottom-left' },
    { text: 'Each of you has an estate: three fields for vines, rows for grapes and wine, and a hand of cards, all face up.', ring: 'albaEstate' },
    { text: 'Here you play Alba, against a computer winemaker, Bruno.', ring: [{ target: 'albaEstate', for: 2.0 }, { target: 'brunoEstate', at: 2.2 }] },
    { text: 'Your coins, steady income and points sit beside your name.', ring: 'albaPoints' },
    { text: 'In the middle is the board: the dawn track on top, then the summer and winter actions.', ring: [{ target: 'dawn', for: 2.6 }, { target: 'summerActions', at: 2.8 }, { target: 'winterActions', at: 2.8 }] },
  ] },
  { id: 'spring', clip: { capture: 'main', from: from('scene spring') }, lines: [
    { text: 'Each year starts in spring. Everyone picks a free row of the dawn track.', ring: 'dawn' },
    { text: 'An early row plays first all year. A later row brings a better gift: a card, a coin, a point, or an extra worker.', ring: 'dawn' },
  ] },
  { id: 'summer', clip: { capture: 'main', from: from('scene summer') }, lines: [
    { text: 'In summer and winter, you take turns sending one worker at a time to an action, or passing for the season.', ring: 'summerActions' },
    { text: 'Each action has room for one worker. Your foreman is a special worker who fits anywhere, even on a full action.', ring: 'summerActions' },
    { text: 'You start with three workers and the foreman, so choose carefully. Workers you use in summer are gone for winter.', ring: 'albaEstate' },
  ] },
  { id: 'plant', clip: { capture: 'main', from: from('scene plant') }, lines: [
    { text: 'Plant puts a vine card from your hand into one of your fields. Some vines need a trellis or a water channel first.', ring: [{ target: 'plantAction', for: 2.4 }, { target: 'albaHand', at: 2.6, for: 1.8 }, { target: 'albaFields', at: 4.6 }] },
    { text: 'Each field holds vines up to its number: five, six, or seven.', ring: 'albaFields' },
    { text: 'The other summer actions draw vine cards, give tours for coins, build structures, play summer visitors, or sell grapes.', ring: 'summerActions' },
  ] },
  { id: 'fall', clip: { capture: 'main', from: from('scene fall') }, lines: [
    { text: 'In fall, everyone draws a visitor card, from summer or winter.', ring: 'decks' },
    { text: 'Visitors are played on the visitor actions, each for a one time bonus.', ring: 'albaHand' },
  ] },
  { id: 'winter', clip: { capture: 'main', from: from('scene winter') }, lines: [
    { text: 'Winter is for wine. Harvest turns a field\'s vines into grapes, worth the total of the vines in it.', ring: [{ target: 'harvestAction', for: 2.4 }, { target: 'albaFields', at: 2.6 }] },
    { text: 'The other winter actions draw wine orders, train a new worker for next year, play winter visitors, or do odd jobs for a coin.', ring: 'winterActions' },
  ] },
  { id: 'make', clip: { capture: 'main', from: from('scene make') }, lines: [
    { text: 'Then make wine from your grapes: red from red, white from white.', ring: [{ target: 'wineAction', for: 2.4 }, { target: 'albaCellar', at: 2.6 }] },
    { text: 'A wine is worth the grapes that made it. A stone cellar lets you make blush wine, and a deep cellar, sparkling.', ring: 'albaCellar' },
  ] },
  { id: 'fill', clip: { capture: 'ending', from: Math.max(1, E.fill - 20) }, lines: [
    { text: 'Fill a wine order with the right wines from your cellar. It pays points now, and steady income every year.', ring: [{ target: 'fillAction', for: 2.4 }, { target: 'albaHand', at: 2.6 }] },
    { text: 'Each order card shows the wines it wants, and what it pays.', ring: 'albaHand' },
    { text: 'Visitors from your hand help along the way, with all kinds of bonuses.', ring: 'albaHand' },
  ] },
  { id: 'year', clip: { capture: 'main', from: from('scene year', 30) }, lines: [
    { text: 'At the end of the year, grapes and wines age by one, and your steady income pays out. Hands over seven cards are cut to seven.', ring: 'albaEstate' },
    { text: 'Then a new spring begins, and the seasons go round again.', ring: 'banner', caption: 'bottom-left' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: Math.max(1, E.over - 60) }, lines: [
    { text: 'The year someone reaches twenty points is the last. Then the most points wins!', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: Math.max(1, E.over - 1000), to: E.over - 120 }, lines: [
    { text: 'A few tips. Plant early, so you have grapes to harvest every winter.', ring: 'albaFields' },
    { text: 'Train workers early. More workers means more actions every season.', ring: 'winterActions' },
    { text: 'And keep a worker for the fill action. Orders are where most points come from.', ring: 'winterActions' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to grow your vineyard. Have fun!' },
  ] },
];
