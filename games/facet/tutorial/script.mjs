// Facet's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a newer
// out/tutorial/facet/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"main":[{"name":"card at 2 (nominal 4)","frame":2},{"name":"scene goal","frame":2},{"name":"scene table","frame":942},{"name":"scene take3","frame":3149},{"name":"took three","frame":4076},{"name":"scene cpu","frame":4282},{"name":"scene take2","frame":4652},{"name":"took two","frame":5100},{"name":"scene reserve","frame":5221},{"name":"set aside","frame":5638},{"name":"scene buy","frame":6222},{"name":"turn 4","frame":6322},{"name":"turn 5","frame":6603},{"name":"a card glows","frame":6691},{"name":"fulfilled","frame":6963},{"name":"end","frame":9000}],"ending":[{"name":"turn 1","frame":2},{"name":"turn 2","frame":150},{"name":"turn 3","frame":331},{"name":"turn 4","frame":495},{"name":"turn 5","frame":673},{"name":"turn 6","frame":954},{"name":"turn 7","frame":1116},{"name":"turn 8","frame":1340},{"name":"turn 9","frame":1518},{"name":"turn 10","frame":1718},{"name":"turn 11","frame":1868},{"name":"turn 12","frame":2132},{"name":"turn 13","frame":2296},{"name":"turn 14","frame":2558},{"name":"turn 15","frame":2788},{"name":"turn 16","frame":2940},{"name":"turn 17","frame":3104},{"name":"turn 18","frame":3306},{"name":"turn 19","frame":3502},{"name":"turn 20","frame":3649},{"name":"turn 21","frame":3847},{"name":"turn 22","frame":4011},{"name":"turn 23","frame":4189},{"name":"turn 24","frame":4353},{"name":"turn 25","frame":4551},{"name":"turn 26","frame":4727},{"name":"turn 27","frame":4951},{"name":"turn 28","frame":5091},{"name":"last turn","frame":5337},{"name":"patron joined","frame":5537},{"name":"over","frame":5617},{"name":"end","frame":9000}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/facet/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'facet',
  title: 'Facet',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e8c46a',
  tagline: 'Gather cut stones, fulfill commissions, and win the patrons over.',
};

const P = 'facet.';
const LOG = ['flow', 'seat', 'turns', 'over', 'finished', 'winners', 'points', 'nres', 'hand', 'cards', 'cursor', 'ui_mode', 'npick',
  'ok_on', 'alt_on', 'moves'].map((k) => P + k);
// the targets on the table (game.h TG_*): the stone stacks, the market cards (tier * 4 + slot), the decks, the cards
// set aside, the stones on the mover's mat, the patrons, the main plaque (Take, Fulfil, Hand back, Welcome) and Set aside
const TG = { BANK: 0, CARD: 6, DECK: 18, RES: 21, HAND: 24, PATRON: 30, OK: 40, ALT: 41 };
const UI = { browse: 0, card: 1, handback: 2, patron: 3 };
const mine = (s) => s[P + 'flow'] === 1 && s[P + 'seat'] === 0 && !s[P + 'over'] && s[P + 'active_n'] > 0;

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 15.66, at: [0.6, 6.99, 11.34] },
  table: { dur: 36.78, at: [0.6, 6, 9.79, 14.44, 20.49, 26.35, 31.74] },
  take3: { dur: 18.88, at: [0.6, 6.28, 12.86] },
  cpu: { dur: 6.16, at: [0.6] },
  take2: { dur: 9.49, at: [0.6, 5.08] },
  reserve: { dur: 16.68, at: [0.6, 5.37, 11.32] },
  buy: { dur: 18.07, at: [0.6, 5.98, 11.8] },
  patrons: { dur: 12.81, at: [0.6, 8.37] },
  ending: { dur: 13.32, at: [0.6, 7.81] },
};
const fr = (s) => Math.round(s * 60);
/** a clip's first frame: the mark of the schedule last built (out/tutorial/facet/<capture>-built.json), else the fallback */
function fromMark(capture, name, fallback, after = 0) {
  try {
    const m = JSON.parse(builtText(capture)).marks.find((x) => x.name === name);
    if (m) return m.frame + after;
  } catch { /* not built here yet */ }
  return fallback;
}
// Shots at the narrated moments, from the marks of the schedule just built (written by scenario.mjs build before the
// check runs): [mark name, seconds after it].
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
// where each scene of the main capture starts (cart frames after the how-to-play card opens, G): each starts where the
// one before it ends, so the clips run on without a jump
const G0 = 4; // the card opens a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'take3', 'cpu', 'take2', 'reserve'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
  AT.buy = f;
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

// the cursor's hop (cartwheel/cursor.h defaults, as tests/facet-newcomer.mjs models it): of the targets ahead the way
// held, the lowest along + 2.2 x side
function hop(pts, from, dx, dy) {
  let best = -1, bs = Infinity;
  for (let i = 0; i < pts.length; i++) {
    if (i === from) continue;
    const vx = pts[i][0] - pts[from][0], vy = pts[i][1] - pts[from][1];
    const along = vx * dx + vy * dy, side = Math.abs(-vx * dy + vy * dx);
    if (along <= 0 || side > 1.75 * along) continue;
    const sc = along + 2.2 * side;
    if (sc < bs) bs = sc, best = i;
  }
  return best;
}
const WAYS = [['right', [1, 0]], ['down', [0, 1]], ['left', [-1, 0]], ['up', [0, -1]]];
const ids = (s) => s[P + 'active'].slice(0, s[P + 'active_n']);
function wayToward(s, goal) {
  const list = ids(s), pts = list.map((_, i) => [s[P + 'active_xy'][2 * i], s[P + 'active_xy'][2 * i + 1]]);
  const from = list.indexOf(s[P + 'cursor']), to = list.indexOf(goal);
  if (to < 0) return null;
  if (from < 0) return 'right';
  let best = null, bd = Math.hypot(pts[from][0] - pts[to][0], pts[from][1] - pts[to][1]);
  for (const [name, [dx, dy]] of WAYS) {
    const h = hop(pts, from, dx, dy);
    if (h < 0) continue;
    const d = h === to ? -1 : Math.hypot(pts[h][0] - pts[to][0], pts[h][1] - pts[to][1]);
    if (d < bd) bd = d, best = name;
  }
  return best;
}
/** walk the cursor to a target with the d-pad, as a person would */
async function walkTo(play, goal) {
  for (let n = 0; n < 24; n++) {
    const s = await play.state();
    if (s[P + 'cursor'] === goal) return s;
    const way = wayToward(s, goal);
    if (!way) throw new Error(`target ${goal} is not on offer (cursor ${s[P + 'cursor']}, mode ${s[P + 'ui_mode']})`);
    await play.tap(way, { after: 2, len: 3, settle: 7 });
  }
  throw new Error(`the cursor never reached target ${goal}`);
}
/** walk to a target, then pick it at frame f (or a little later when the walk took longer) */
async function pickAt(play, goal, f) {
  await walkTo(play, goal);
  await play.tapAt(f, 'south', { settle: 8 });
}
/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
const myTurn = (play, what, limit = 4000) => play.waitFor(mine, { every: 2, limit, what });
// The person's moves (seat 0) for seed 8 against an Easy guild, worked out headless from the game's own rules and
// computer (the same deal, chance draws and per-decision computer seeds as the cart, so the computer answers the same
// way): the opening the narration walks through (three different stones, two of one colour, a cheap card set aside),
// then the choices of a deeper search than the Easy guild's. Each is [taps on the table's targets (game.h TG_*), the
// person's points after it, the computer's points then]. The match ends 15 to 12 to the person, a patron joining on
// the last turn.
const PLAN = [[[0, 1, 4, 40], 0, 0], [[2, 2, 40], 0, 0], [[6, 41], 0, 0], [[2, 3, 4, 40], 0, 0], [[0, 3, 4, 40, 24, 24, 40], 0, 1],
  [[15, 40], 3, 1], [[0, 2, 4, 40], 3, 1], [[0, 1, 2, 40], 3, 1], [[9, 41], 3, 1], [[19, 41], 3, 3], [[0, 2, 3, 40, 28, 40], 3, 3],
  [[9, 40], 3, 3], [[1, 3, 4, 40, 27, 40], 3, 3], [[1, 3, 4, 40, 24, 24, 24, 40], 3, 4], [[12, 40], 4, 4], [[12, 40], 5, 4],
  [[0, 1, 4, 40], 5, 4], [[6, 40], 5, 4], [[2, 2, 40], 5, 7], [[9, 40], 5, 7], [[12, 40], 7, 7], [[0, 1, 4, 40], 7, 7],
  [[12, 40], 8, 9], [[22, 40], 8, 9], [[6, 41], 8, 9], [[0, 1, 4, 40], 8, 9], [[16, 40], 11, 9], [[0, 1, 4, 40], 11, 12],
  [[23, 40], 15, 12]];
const ENV = { FACET_SEATS: 'p,c0', FACET_SEED: '8' };
const isBuy = (taps) => taps.length === 2 && taps[0] >= TG.CARD && taps[0] < TG.HAND && taps[1] === TG.OK;
/** the person's turn i of the plan: checks the score is the planned one (so the computer answered as worked out), then
 *  hops to each target and picks it; returns once the move lands */
async function planTurn(play, i, { pace = 6, before = 0 } = {}) {
  const s = await myTurn(play, `turn ${i + 1}`);
  const want = [i ? PLAN[i - 1][1] : 0, PLAN[i][2]];
  if (s[P + 'points'][0] !== want[0] || s[P + 'points'][1] !== want[1])
    throw new Error(`turn ${i + 1}: points ${s[P + 'points'].slice(0, 2).join(':')}, planned ${want.join(':')}`);
  if (before) await play.wait(before);
  for (const t of PLAN[i][0]) { await walkTo(play, t); await play.tap('south', { after: pace, settle: 10 }); }
  const e = await play.waitFor((x) => x[P + 'moves'] !== s[P + 'moves'], { every: 2, limit: 400, what: `turn ${i + 1} landing` });
  if (e[P + 'points'][0] !== PLAN[i][1]) throw new Error(`turn ${i + 1}: ${e[P + 'points'][0]} points after, planned ${PLAN[i][1]}`);
  return e;
}

export const captures = {
  // A person (Player 1) on one pad against an Easy guild, the first turns of a match. The how-to-play card is up as the
  // match begins and the person closes it after the goal. Then, each choice waited on while the narration explains
  // it: three stones of different colours (the cursor hopping to three stacks, then Take); two of one colour from a
  // stack still holding four; a card from the cheapest row set aside (Set aside), with a topaz; then the planned turns
  // until a card can be fulfilled (it glows), and it is.
  main: {
    app: 'facet',
    seed: 1,
    env: ENV,
    log: LOG,
    frames: 9000,
    pad: [[912, 'south'], [3598, 'south'], [3611, 'down'], [3676, 'south'], [3689, 'down'], [3701, 'down'], [3754, 'south'], [4065, 'south'], [4750, 'down'], [4762, 'down'], [4832, 'south'], [4892, 'south'], [5089, 'south'], [5295, 'right'], [5307, 'down'], [5319, 'down'], [5331, 'right'], [5377, 'south'], [5627, 'south'], [6224, 'down'], [6236, 'down'], [6252, 'south'], [6271, 'south'], [6290, 'south'], [6309, 'south'], [6412, 'right'], [6424, 'left'], [6436, 'up'], [6452, 'south'], [6467, 'down'], [6479, 'down'], [6495, 'south'], [6514, 'south'], [6533, 'south'], [6552, 'south'], [6571, 'south'], [6590, 'south'], [6843, 'right'], [6855, 'right'], [6867, 'right'], [6907, 'south'], [6950, 'south']],
    expect: [
      { frame: at('goal', 3), state: { [P + 'flow']: 0 }, why: 'the how-to-play card is up as the match begins' },
      { frame: at('take3', T.take3.at[2]), state: { [P + 'npick']: 3, [P + 'ok_on']: 1, [P + 'moves']: 0 }, why: 'three stones picked, Take lit' },
      { frame: at('cpu', 0.6), state: { [P + 'hand']: (h) => h[0] === 3 }, why: 'three stones taken' },
      { frame: at('take2', T.take2.at[1] + 1), state: { [P + 'npick']: 2, [P + 'ok_on']: 1, [P + 'seat']: 0 }, why: 'two stones of one colour picked, Take lit' },
      { frame: at('reserve'), state: { [P + 'hand']: (h) => h[0] === 5, [P + 'nres']: (r) => r[0] === 0 }, why: 'two of one colour taken' },
      { frame: at('buy'), state: { [P + 'nres']: (r) => r[0] === 1, [P + 'hand']: (h) => h[0] === 6 }, why: 'a card set aside, a topaz taken' },
      { frame: 9000, state: { [P + 'cards']: (c) => c[0] >= 1, [P + 'points']: (p) => p[0] >= 3 && p[0] >= p[1], [P + 'over']: 0 }, why: 'a three-point card fulfilled, the person ahead' },
    ],
    shots: shotsAt('main', 9000, [['scene goal', 3], ['scene table', 2], ['scene table', T.table.at[2] + 2], ['scene table', T.table.at[4] + 2],
      ['scene take3', T.take3.at[1] + 2.2], ['scene take3', T.take3.at[2] + 0.5], ['took three', 0.2], ['scene cpu', 3],
      ['scene take2', T.take2.at[0] + 3.0], ['scene take2', T.take2.at[1] + 1.2], ['took two', 0.3], ['scene reserve', T.reserve.at[0] + 2.5],
      ['set aside', 0.3], ['a card glows', 1.0], ['fulfilled', 0.5], ['fulfilled', 4]]),
    async build(play) {
      const s0 = await play.waitFor((s) => s[P + 'in_match'] === 1 && s[P + 'flow'] === 0, { every: 1, what: 'the how-to-play card' });
      const G = s0['cw.frame'];
      await play.mark(`card at ${G} (nominal ${G0})`);
      const F = (id, s = 0) => G + AT[id] + fr(s);
      await play.mark('scene goal');
      await step(play, 'goal', async () => {
        await play.tapAt(F('goal', T.goal.dur - 0.5), 'south');
        await play.waitFor((s) => s[P + 'flow'] === 1, { every: 2, limit: 120, what: 'the card closed' });
      });
      await play.until(F('table')); await play.mark('scene table');
      // three stones of different colours: three stacks, then Take
      await play.until(F('take3')); await play.mark('scene take3');
      await step(play, 'take3', async () => {
        const s = await myTurn(play, 'the first turn');
        const [taps] = PLAN[0];
        const stones = taps.slice(0, 3), order = stones.includes(s[P + 'cursor']) ? [s[P + 'cursor'], ...stones.filter((t) => t !== s[P + 'cursor'])] : stones;
        await play.until(F('take3', T.take3.at[1] + 0.2));
        for (const [k, t] of order.entries()) await pickAt(play, t, F('take3', T.take3.at[1] + 1.2 + 1.3 * k));
        await pickAt(play, TG.OK, F('take3', T.take3.at[2] + 2.4));
        await play.mark('took three');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // two of one colour from a stack still holding four
      await play.until(F('take2')); await play.mark('scene take2');
      await step(play, 'take2', async () => {
        const s = await myTurn(play, 'the second turn');
        const t = PLAN[1][0][0];
        if (s[P + 'bank_rules'][t] < 4) throw new Error(`stack ${t} holds ${s[P + 'bank_rules'][t]}`);
        await play.until(F('take2', T.take2.at[0] + 1.0));
        await pickAt(play, t, F('take2', T.take2.at[0] + 2.4));
        await pickAt(play, t, F('take2', T.take2.at[0] + 3.4));
        await pickAt(play, TG.OK, F('take2', T.take2.at[1] + 2.2));
        await play.mark('took two');
      });
      // a card from the cheapest row set aside, with a topaz
      await play.until(F('reserve')); await play.mark('scene reserve');
      await step(play, 'reserve', async () => {
        await myTurn(play, 'the third turn');
        const [card, alt] = PLAN[2][0];
        await play.until(F('reserve', T.reserve.at[0] + 0.6));
        await pickAt(play, card, F('reserve', T.reserve.at[0] + 2.0));
        await pickAt(play, alt, F('reserve', T.reserve.at[1] + 1.4));
        await play.mark('set aside');
      });
      // the planned turns until a card is fulfilled: the glowing card waited on, then picked and fulfilled
      await play.until(F('buy')); await play.mark('scene buy');
      await step(play, 'buy', async () => {
        for (let i = 3; i < PLAN.length; i++) {
          const buy = isBuy(PLAN[i][0]);
          if (buy) { await myTurn(play, `turn ${i + 1}`); await play.mark('a card glows'); }
          await planTurn(play, i, { before: buy ? 150 : 0, pace: buy ? 30 : 6 });
          await play.mark(buy ? 'fulfilled' : `turn ${i + 1}`);
          if (buy) return;
        }
        throw new Error('no card fulfilled');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
  // The same match from the start, played at the person's own pace to the results (the planned turns): a patron
  // joins on the last turn, the computer plays the round out, and the person wins.
  ending: {
    app: 'facet',
    seed: 1,
    env: { ...ENV, FACET_NO_HOWTO: '1' },
    log: LOG,
    frames: 9000,
    pad: [[4, 'right'], [16, 'left'], [28, 'up'], [44, 'south'], [59, 'down'], [75, 'south'], [90, 'down'], [102, 'down'], [118, 'south'], [137, 'south'], [240, 'right'], [252, 'left'], [264, 'down'], [280, 'south'], [299, 'south'], [318, 'south'], [411, 'right'], [423, 'down'], [435, 'down'], [447, 'right'], [463, 'south'], [482, 'south'], [563, 'right'], [575, 'left'], [587, 'down'], [603, 'south'], [622, 'south'], [641, 'south'], [660, 'south'], [763, 'right'], [775, 'left'], [787, 'up'], [803, 'south'], [818, 'down'], [830, 'down'], [846, 'south'], [865, 'south'], [884, 'south'], [903, 'south'], [922, 'south'], [941, 'south'], [1044, 'right'], [1056, 'right'], [1068, 'right'], [1084, 'south'], [1103, 'south'], [1206, 'right'], [1218, 'left'], [1230, 'up'], [1246, 'south'], [1261, 'down'], [1277, 'south'], [1292, 'down'], [1308, 'south'], [1327, 'south'], [1408, 'right'], [1420, 'left'], [1432, 'up'], [1448, 'south'], [1467, 'south'], [1486, 'south'], [1505, 'south'], [1598, 'right'], [1610, 'right'], [1622, 'right'], [1634, 'down'], [1646, 'right'], [1658, 'down'], [1670, 'right'], [1686, 'south'], [1705, 'south'], [1808, 'right'], [1820, 'down'], [1836, 'south'], [1855, 'south'], [1936, 'right'], [1948, 'left'], [1960, 'up'], [1976, 'south'], [1995, 'south'], [2014, 'south'], [2033, 'south'], [2048, 'right'], [2060, 'right'], [2072, 'right'], [2084, 'right'], [2100, 'south'], [2119, 'south'], [2200, 'right'], [2212, 'right'], [2224, 'right'], [2236, 'down'], [2248, 'right'], [2264, 'south'], [2283, 'south'], [2386, 'right'], [2398, 'left'], [2414, 'south'], [2433, 'south'], [2452, 'south'], [2471, 'south'], [2486, 'right'], [2498, 'right'], [2510, 'right'], [2526, 'south'], [2545, 'south'], [2642, 'south'], [2661, 'south'], [2680, 'south'], [2699, 'south'], [2718, 'south'], [2737, 'south'], [2756, 'south'], [2775, 'south'], [2856, 'right'], [2868, 'right'], [2880, 'down'], [2892, 'right'], [2908, 'south'], [2927, 'south'], [3020, 'right'], [3032, 'right'], [3044, 'down'], [3056, 'right'], [3072, 'south'], [3091, 'south'], [3172, 'right'], [3184, 'left'], [3196, 'up'], [3212, 'south'], [3231, 'south'], [3246, 'down'], [3258, 'down'], [3274, 'south'], [3293, 'south'], [3430, 'right'], [3442, 'down'], [3454, 'down'], [3470, 'south'], [3489, 'south'], [3570, 'right'], [3582, 'left'], [3598, 'south'], [3617, 'south'], [3636, 'south'], [3739, 'right'], [3751, 'right'], [3763, 'down'], [3775, 'right'], [3787, 'down'], [3799, 'right'], [3815, 'south'], [3834, 'south'], [3927, 'right'], [3939, 'right'], [3951, 'down'], [3963, 'right'], [3979, 'south'], [3998, 'south'], [4095, 'south'], [4114, 'south'], [4129, 'down'], [4141, 'down'], [4157, 'south'], [4176, 'south'], [4269, 'right'], [4281, 'right'], [4293, 'down'], [4305, 'right'], [4321, 'south'], [4340, 'south'], [4443, 'right'], [4455, 'right'], [4467, 'right'], [4479, 'right'], [4491, 'right'], [4503, 'right'], [4519, 'south'], [4538, 'south'], [4631, 'right'], [4643, 'down'], [4655, 'down'], [4667, 'right'], [4683, 'south'], [4698, 'right'], [4714, 'south'], [4817, 'right'], [4829, 'left'], [4841, 'up'], [4857, 'south'], [4876, 'south'], [4891, 'down'], [4903, 'down'], [4919, 'south'], [4938, 'south'], [5019, 'right'], [5031, 'right'], [5043, 'right'], [5059, 'south'], [5078, 'south'], [5203, 'right'], [5215, 'left'], [5227, 'up'], [5243, 'south'], [5262, 'south'], [5277, 'down'], [5289, 'down'], [5305, 'south'], [5324, 'south'], [5417, 'right'], [5429, 'right'], [5441, 'right'], [5453, 'right'], [5465, 'right'], [5477, 'right'], [5489, 'right'], [5505, 'south'], [5524, 'south']],
    expect: [
      { frame: 9000, state: { [P + 'finished']: 1, [P + 'flow']: 2, [P + 'winners']: 1, [P + 'points']: (p) => p[0] >= 15 && p[0] > p[1] && p[0] - p[1] <= 5 },
        why: 'the match ends, the results show, the person wins by a few points' },
    ],
    shots: shotsAt('ending', 9000, [['turn 9', 1], ['last turn', 0.5], ['patron joined', 0.3], ['patron joined', 2], ['over', 0.5], ['over', 4],
      ['over', 10]]),
    async build(play) {
      await step(play, 'to the end', async () => {
        for (let i = 0; i < PLAN.length; i++) {
          if (i === PLAN.length - 1) await play.mark('last turn');
          else await play.mark(`turn ${i + 1}`);
          await planTurn(play, i);
        }
        await play.mark('patron joined');
        await play.waitFor((x) => x[P + 'finished'] >= 1, { every: 4, limit: 1500, what: 'the end' });
        await play.mark('over');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the proof run's shots (two guilds). The camera never moves.
export const targets = {
  helpCard: { box: [490, 230, 940, 640] },
  tray: { box: [90, 205, 305, 700] },
  topaz: { box: [110, 765, 180, 100] },
  market: { box: [360, 285, 820, 600] },
  decks: { box: [365, 295, 220, 550] },
  cheapRow: { box: [560, 665, 640, 190] },
  patrons: { box: [670, 152, 440, 118] },
  myMat: { box: [1175, 160, 690, 220] },
  cpuMat: { box: [1195, 378, 710, 240] },
  plaque: { box: [665, 893, 248, 75] },
  prompt: { box: [705, 1025, 510, 50] },
  result: { box: [580, 370, 760, 330] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'You run a guild of gem cutters. Gather cut stones, fulfill commissions, and win the patrons over.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 2) }, lines: [
    { text: 'The first guild to reach fifteen points ends the game, once the round is played out. The most points wins.', ring: 'helpCard' },
    { text: 'Points come from the cards you fulfill and from the patrons who join you.', ring: 'helpCard' },
    { text: 'This card shows the rules, and opens again from the pause menu.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 942, -2) }, lines: [
    { text: 'Here is the table. The tray on the left holds stacks of cut stones in five colors.', ring: 'tray' },
    { text: 'The number beside each stack says how many stones are left in it.', ring: 'tray' },
    { text: 'The golden topaz at the bottom is wild: it stands in for any color.', ring: 'topaz' },
    { text: 'In the middle are commission cards in three rows, beside their decks. The lowest row is the cheapest.', ring: [{ target: 'market', for: 3.6 }, { target: 'cheapRow', at: 3.8 }] },
    { text: 'Each card shows its price in stones, its points in the corner, and the bonus stone it gives you.', ring: 'cheapRow' },
    { text: 'The patrons wait along the far edge. Your mat and the computer\'s mat are on the right.', ring: [{ target: 'patrons', for: 2.4 }, { target: 'myMat', at: 2.6 }] },
    { text: 'A mat shows the guild\'s stones, and under them the bonuses from its cards.', ring: 'myMat' },
  ] },
  { id: 'take3', clip: { capture: 'main', from: fromMark('main', 'scene take3', 3149, -2), to: fromMark('main', 'took three', 4080, 12) }, lines: [
    { text: 'On your turn, you do one thing. The bar along the bottom shows what each button does right now.', ring: [{ target: 'tray', for: 1.6 }, { target: 'prompt', at: 1.8 }] },
    { text: 'You can take three stones of different colors. Hop the cursor to a stack, and pick a stone from each of three.', ring: 'tray' },
    { text: 'Then the Take plaque lights, and picking it takes them. Back puts the last stone back, before that.', ring: [{ target: 'plaque', for: 3.0 }, { target: 'myMat', at: 3.2 }] },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: fromMark('main', 'took three', 4080, 12) }, lines: [
    { text: 'Then the computer\'s guild takes its turn. Its stones and cards show on its own mat.', ring: 'cpuMat' },
  ] },
  { id: 'take2', clip: { capture: 'main', from: fromMark('main', 'scene take2', 4652, -2) }, lines: [
    { text: 'Or take two stones of one color: pick the same stack twice, then Take.', ring: 'tray' },
    { text: 'That works only on a stack that still holds four or more, like this one.', ring: 'tray' },
  ] },
  { id: 'reserve', clip: { capture: 'main', from: fromMark('main', 'scene reserve', 5219, -2) }, lines: [
    { text: 'Or set a card aside to fulfill later. Pick the card, then Set aside.', ring: 'cheapRow' },
    { text: 'You also get a topaz. A card set aside stays face up on your mat, and you can hold three.', ring: ['topaz', 'myMat'] },
    { text: 'You can hold ten stones at most. Past that, you choose which ones to hand back.', ring: 'myMat' },
  ] },
  { id: 'buy', clip: { capture: 'main', from: fromMark('main', 'a card glows', 6332, -fr(T.buy.at[1])) }, lines: [
    { text: 'Or fulfill a commission: pay its price in stones, and take the card and its points.', ring: 'market' },
    { text: 'On your turn, the cards you can pay for right now glow from beneath. Pick one, then Fulfill.', ring: 'market' },
    { text: 'Every card you own is a bonus stone of its color for good. It pays part of every later card.', ring: 'myMat' },
  ] },
  { id: 'patrons', clip: { capture: 'ending', from: fromMark('ending', 'patron joined', 5087, -fr(7.5)) }, lines: [
    { text: 'Patrons ask for bonuses, not stones. Once your cards meet what a patron asks, the patron joins you for three points.', ring: 'patrons' },
    { text: 'You don\'t spend a turn on it. It happens on its own at the end of your turn.', ring: 'patrons' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: fromMark('ending', 'patron joined', 5856, -fr(7.5) + fr(T.patrons.dur)) }, lines: [
    { text: 'When a guild reaches fifteen points, the round is played out to the end, so every guild has had the same number of turns.', ring: 'myMat' },
    { text: 'After that, the most points wins. On a tie, the guild with fewer cards wins.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: fromMark('ending', 'turn 9', 1518) }, lines: [
    { text: 'A couple of tips. Cheap cards early build your bonuses, and bonuses make later cards cheap.', ring: 'cheapRow' },
    { text: 'Set aside a card the computer needs before it can take it.', ring: 'cpuMat' },
    { text: 'And watch the patrons. A few cards of the right colors bring three points without spending a turn.', ring: 'patrons' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to run your guild. Have fun!' },
  ] },
];
