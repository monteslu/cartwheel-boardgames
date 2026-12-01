// Vinewright's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'vinewright',
  title: 'Vinewright',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#dc6b85',
  tagline: 'Grow a hillside vineyard through the seasons, make wine and fill orders.',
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
};
const fr = (s) => Math.round(s * 60);

// The frames the builds marked (out/tutorial/vinewright/<capture>-built.json, the pool job of 2026-12-01): the clips
// start on them and the expect entries and shots follow them. The ending capture's person never filled an order (the
// build's pick ranks drawing orders too low: she held none after the first), so it has no fill mark; its frames 2980
// and 3040 (year seven, winter) stand in for the tips.
const M = { 'scene spring': 84, 'scene table': 84, 'scene summer': 878, 'scene plant': 2156, 'scene fall': 3711, 'scene winter': 4037, 'scene make': 4366, 'scene year': 4717, end: 5197 };
const E = { over: 5290, end: 5590 };

// the table's targets: a move's game.target_code is type * 10000 + a * 100 + b (rules.h M_*, the actions A_*); a vine
// card to plant 200000 + its kind; put back 210000
const MT = { WAKE: 0, PLACE: 1, PASS: 2, DONE: 3, PLANT: 4, BUILD: 5, HARVEST: 6, MAKE: 7, FILL: 8, DECK: 16 };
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
  // The same table played to the end with short waits (VINEWRIGHT_FAST): the person picks by the help card's pipeline
  // (plant, harvest, make wine, fill orders; two summer workers, the rest kept for winter) as soon as each choice is
  // offered. Marks: her first order filled, the last year, the end.
  ending: {
    app: 'vinewright',
    seed: 1,
    env: { VINEWRIGHT_SEATS: 'p,c1', VINEWRIGHT_SEED: '5', VINEWRIGHT_FAST: '1' },
    log: LOG,
    frames: 9000,
    pad: [[22, 'right'], [34, 'south'], [71, 'down'], [83, 'down'], [95, 'down'], [107, 'down'], [119, 'down'], [131, 'south'], [144, 'south'], [157, 'south'], [200, 'south'], [231, 'down'], [243, 'down'], [255, 'down'], [267, 'down'], [279, 'down'], [291, 'south'], [352, 'right'], [364, 'south'], [392, 'down'], [404, 'south'], [417, 'south'], [430, 'down'], [442, 'down'], [454, 'south'], [467, 'south'], [516, 'right'], [528, 'south'], [550, 'south'], [581, 'south'], [606, 'down'], [618, 'down'], [630, 'down'], [642, 'south'], [661, 'right'], [673, 'south'], [701, 'down'], [713, 'south'], [726, 'south'], [748, 'down'], [760, 'down'], [772, 'south'], [785, 'south'], [822, 'south'], [835, 'south'], [848, 'south'], [861, 'south'], [895, 'right'], [907, 'south'], [944, 'south'], [981, 'south'], [1000, 'down'], [1012, 'down'], [1024, 'down'], [1036, 'south'], [1085, 'right'], [1097, 'south'], [1125, 'down'], [1137, 'south'], [1150, 'south'], [1172, 'down'], [1184, 'down'], [1196, 'down'], [1208, 'south'], [1221, 'south'], [1240, 'south'], [1253, 'south'], [1266, 'south'], [1279, 'south'], [1325, 'south'], [1347, 'south'], [1378, 'south'], [1409, 'down'], [1421, 'down'], [1433, 'down'], [1445, 'south'], [1494, 'right'], [1506, 'south'], [1537, 'down'], [1549, 'south'], [1562, 'south'], [1593, 'south'], [1606, 'south'], [1619, 'south'], [1632, 'south'], [1645, 'south'], [1679, 'right'], [1691, 'south'], [1722, 'south'], [1753, 'south'], [1790, 'down'], [1802, 'down'], [1814, 'south'], [1860, 'right'], [1872, 'south'], [1900, 'down'], [1912, 'south'], [1925, 'south'], [1953, 'south'], [1981, 'south'], [1994, 'south'], [2007, 'south'], [2020, 'south'], [2033, 'south'], [2076, 'south'], [2107, 'down'], [2119, 'down'], [2131, 'down'], [2143, 'down'], [2155, 'left'], [2167, 'down'], [2179, 'south'], [2192, 'south'], [2205, 'south'], [2224, 'right'], [2236, 'up'], [2248, 'south'], [2261, 'down'], [2273, 'down'], [2285, 'down'], [2297, 'down'], [2309, 'south'], [2334, 'right'], [2346, 'south'], [2380, 'south'], [2393, 'south'], [2421, 'down'], [2433, 'down'], [2445, 'down'], [2457, 'south'], [2470, 'south'], [2528, 'south'], [2541, 'south'], [2575, 'right'], [2587, 'south'], [2621, 'down'], [2633, 'down'], [2645, 'down'], [2657, 'down'], [2669, 'south'], [2682, 'south'], [2695, 'south'], [2729, 'south'], [2748, 'down'], [2760, 'down'], [2772, 'down'], [2784, 'down'], [2796, 'down'], [2808, 'south'], [2857, 'right'], [2869, 'south'], [2900, 'down'], [2912, 'south'], [2925, 'south'], [2953, 'down'], [2965, 'down'], [2977, 'down'], [2989, 'south'], [3002, 'south'], [3021, 'south'], [3034, 'south'], [3131, 'right'], [3143, 'south'], [3165, 'down'], [3177, 'down'], [3189, 'down'], [3201, 'down'], [3213, 'south'], [3226, 'south'], [3239, 'south'], [3261, 'south'], [3292, 'down'], [3304, 'down'], [3316, 'down'], [3328, 'down'], [3340, 'south'], [3386, 'right'], [3398, 'south'], [3426, 'down'], [3438, 'south'], [3451, 'south'], [3479, 'down'], [3491, 'down'], [3503, 'down'], [3515, 'south'], [3528, 'south'], [3556, 'south'], [3569, 'south'], [3603, 'right'], [3615, 'south'], [3649, 'south'], [3671, 'down'], [3683, 'down'], [3695, 'down'], [3707, 'left'], [3719, 'down'], [3731, 'south'], [3744, 'south'], [3757, 'south'], [3794, 'down'], [3806, 'down'], [3818, 'down'], [3830, 'down'], [3842, 'south'], [3894, 'right'], [3906, 'south'], [3937, 'down'], [3949, 'south'], [3962, 'south'], [4002, 'south'], [4051, 'south'], [4064, 'south'], [4077, 'south'], [4123, 'right'], [4135, 'south'], [4157, 'down'], [4169, 'down'], [4181, 'down'], [4193, 'down'], [4205, 'south'], [4218, 'south'], [4231, 'south'], [4250, 'south'], [4272, 'down'], [4284, 'down'], [4296, 'south'], [4372, 'right'], [4384, 'south'], [4421, 'down'], [4433, 'south'], [4446, 'south'], [4465, 'south'], [4478, 'south'], [4491, 'south'], [4504, 'south'], [4538, 'right'], [4550, 'south'], [4581, 'south'], [4603, 'south'], [4628, 'down'], [4640, 'south'], [4707, 'right'], [4719, 'south'], [4756, 'down'], [4768, 'south'], [4781, 'south'], [4800, 'south'], [4813, 'south'], [4826, 'south'], [4839, 'south'], [4852, 'south'], [4910, 'south'], [4938, 'down'], [4950, 'down'], [4962, 'down'], [4974, 'left'], [4986, 'down'], [4998, 'south'], [5011, 'south'], [5024, 'south'], [5043, 'south'], [5062, 'down'], [5074, 'down'], [5086, 'south'], [5141, 'right'], [5153, 'south'], [5196, 'down'], [5208, 'south'], [5221, 'south'], [5240, 'south'], [5253, 'south'], [5266, 'south'], [5279, 'south']],
    expect: [
      { frame: 3060, state: { 'game.score': (sc) => sc[0] >= 1 && sc[1] >= 8 }, why: 'year seven: Alba has a point, Bruno more' },
      { frame: E.over + 30, state: { 'game.over': 1 }, why: 'the game is over' },
    ],
    shots: [...new Set([2980, 3040, E.over - 60, E.over + 60, E.over + 200].filter((f) => f > 0 && f <= 9000))].sort((a, b) => a - b),
    async build(play) {
      let filled = false;
      await step(play, 'game', async () => {
        await playOn(play, () => false, { limit: 8600, onPick: async (c) => { if (!filled && typeOf(c) === MT.FILL) { filled = true; await play.mark('fill'); } } });
      });
      const s = await play.state();
      if (s['game.over'] === 1) await play.mark('over');
      else await play.mark('MISSED over: the game did not end by frame 8600');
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
  { id: 'fill', clip: { capture: 'main', from: M['scene make'] + 300, to: M['scene make'] + 360 }, lines: [
    { text: 'Fill a wine order with the right wines. You pick which ones go. It pays points now, and steady income every year.', ring: [{ target: 'fillAction', for: 2.4 }, { target: 'albaHand', at: 2.6 }] },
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
  { id: 'tips', clip: { capture: 'ending', from: 2900 }, lines: [
    { text: 'A few tips. Plant early, so you have grapes to harvest every winter.', ring: 'albaFields' },
    { text: 'Train workers early. More workers means more actions every season.', ring: 'winterActions' },
    { text: 'And keep a worker for the fill action. Orders are where most points come from.', ring: 'winterActions' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to grow your vineyard. Have fun!' },
  ] },
];
