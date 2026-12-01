// First Hearth's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a newer
// out/tutorial/firsthearth/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"main":[{"name":"card at 2 (nominal 6)","frame":2},{"name":"scene goal","frame":2},{"name":"scene table","frame":765},{"name":"scene send","frame":2359},{"name":"forest","frame":3487},{"name":"scene cpu","frame":3532},{"name":"scene village","frame":3812},{"name":"village","frame":4209},{"name":"scene card","frame":5221},{"name":"card","frame":5644},{"name":"scene rest","frame":5725},{"name":"home","frame":5725},{"name":"buy","frame":5761},{"name":"bought","frame":5824},{"name":"round 2","frame":5870},{"name":"round 2 choice","frame":6186},{"name":"end","frame":9000}],"ending":[{"name":"round 1","frame":2},{"name":"round 2","frame":341},{"name":"round 3","frame":657},{"name":"round 4","frame":1112},{"name":"round 5","frame":1573},{"name":"round 6","frame":2113},{"name":"round 7","frame":2792},{"name":"round 8","frame":3200},{"name":"round 9","frame":3701},{"name":"round 10","frame":4319},{"name":"round 11","frame":4872},{"name":"last choice","frame":5274},{"name":"over","frame":5443},{"name":"end","frame":8000}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/firsthearth/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'firsthearth',
  title: 'First Hearth',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e0a45a',
  tagline: 'Hunt, gather, grow and build: lead a village at the dawn of time.',
};

const P = 'firsthearth.';
const LOG = ['round', 'phase', 'turn', 'decisions', 'cpu_moves', 'mode', 'targets', 'cursor', 'help', 'score', 'over', 'winner'].map((k) => P + k);
// the places on the board (rules.h TR_S_*): the gathering places, the village places, the four card spots, the building piles
const SITE = { hunt: 0, forest: 1, clay: 2, quarry: 3, river: 4, hearth: 5, garden: 6, tools: 7, card0: 8, card1: 9, card2: 10, card3: 11, build0: 12, build1: 13 };
// the phases (rules.h TR_PH_*)
const PH = { place: 1, resolve: 2, feed: 3, over: 4 };
const mineNow = (s) => s[P + 'turn'] === 0 && !s[P + 'help'] && !s[P + 'over'] && s[P + 'targets'] > 0;
const personMoves = (s) => s[P + 'decisions'] - s[P + 'cpu_moves'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.71, at: [0.6, 6.85] },
  table: { dur: 26.57, at: [0.6, 9.11, 14.18, 19.83] },
  send: { dur: 19.55, at: [0.6, 7.59, 11.21, 16.72] },
  cpu: { dur: 4.66, at: [0.6] },
  village: { dur: 23.48, at: [0.6, 4.83, 11.77, 18.5] },
  card: { dur: 8.4, at: [0.6, 5.16] },
};
const fr = (s) => Math.round(s * 60);
/** a clip's first frame: the mark of the schedule last built (out/tutorial/firsthearth/<capture>-built.json), else the fallback */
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
    if (m) out.push(Math.max(0, Math.min(frames, m.frame + fr(sec))));
  }
  return [...new Set(out)].sort((a, b) => a - b);
}
// where each scene of the main capture starts (cart frames after the how-to-play card opens, G): each starts where the
// one before it ends, so the clips run on without a jump
const G0 = 6; // the card opens a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'send', 'cpu', 'village', 'card'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
  AT.rest = f;
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

const points = (s) => Array.from({ length: s[P + 'targets'] }, (_, i) => [s[P + 'target_px'][2 * i], s[P + 'target_px'][2 * i + 1]]);
/** walk the cursor with the d-pad to a target, one press at a time, toward it on the picture */
async function walkTo(play, target) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 30; n++) {
    const cur = s[P + 'cursor'];
    if (cur === target) return;
    const t = points(s), dx = t[target][0] - t[cur][0], dy = t[target][1] - t[cur][1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[0];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 7 });
    s = await play.state();
  }
  throw new Error(`the cursor never reached target ${target} (at ${s[P + 'cursor']})`);
}
/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/** the person's turn: the seat to move is the person's, and the table has finished showing what came before (it shows
 *  no busy flag, so: the last decision at least `quiet` frames back) */
async function myTurn(play, what, since) {
  const s = await play.waitFor((x) => mineNow(x) && x[P + 'decisions'] > since.decisions, { every: 2, limit: 4000, what });
  if (s['cw.frame'] < since.frame + 60) await play.until(since.frame + 60);
  return play.state();
}
/** confirm at frame `f`; a press the table did not take yet (still showing a step) is pressed again a little later */
async function confirm(play, f, changed) {
  await play.tapAt(f, 'south');
  for (let n = 0; n < 12; n++) {
    await play.wait(4);
    if (changed(await play.state())) return;
    await play.tap('south', { after: 16, settle: 2 });
  }
  throw new Error(`a confirm at ${f} was never taken`);
}

// The person's decisions (seat 0) for seed 4 against a Normal computer, worked out headless from the game's own rules
// and computer (the same deal, dice and per-decision computer seeds as the cart, so the computer and the dice answer the
// same way): the opening the narration walks through (two kin to the forest, two to the hearth, the last to the
// cheapest lore card, which is then bought), then the choices of a deeper search than the Normal computer's. Each is
// [the table's decision count before it, its kind (0 a place, else a menu), the target to pick, how many targets the
// table offers, the count chip for a gathering place (-1 none), the chips offered, the place, the round]. The game
// ends after round 11 (the cards cannot be refilled), 112 to 110 to the person.
const PLAN = [
  [0, 0, 1, 14, 1, 5, 1, 1], [2, 0, 4, 12, -1, 2, 5, 1], [4, 0, 3, 9, -1, 1, 8, 1], [5, 3, 0, 2, -1, 0, -1, 1],
  [7, 0, 0, 13, 5, 6, 0, 2], [11, 0, 6, 14, -1, 1, 6, 3], [13, 0, 1, 12, 4, 5, 1, 3], [22, 0, 6, 13, -1, 1, 7, 4],
  [24, 0, 4, 10, -1, 1, 8, 4], [26, 0, 0, 8, 3, 4, 0, 4], [29, 3, 0, 2, -1, 0, -1, 4], [30, 0, 8, 14, -1, 1, 8, 5],
  [32, 0, 1, 12, 2, 5, 1, 5], [34, 0, 0, 9, 0, 2, 0, 5], [36, 0, 3, 9, -1, 1, 4, 5], [37, 2, 1, 2, -1, 0, -1, 5],
  [38, 3, 0, 2, -1, 0, -1, 5], [41, 0, 6, 13, -1, 1, 7, 6], [43, 0, 6, 10, -1, 1, 10, 6], [44, 0, 4, 9, -1, 1, 8, 6],
  [45, 0, 5, 8, -1, 1, 11, 6], [46, 0, 1, 7, 0, 2, 2, 6], [47, 0, 0, 6, -1, 1, 0, 6], [48, 2, 1, 2, -1, 0, -1, 6],
  [49, 3, 0, 2, -1, 0, -1, 6], [50, 3, 0, 2, -1, 0, -1, 6], [51, 3, 0, 2, -1, 0, -1, 6], [52, 0, 6, 14, -1, 1, 6, 7],
  [54, 0, 1, 12, 4, 5, 1, 7], [58, 2, 1, 2, -1, 0, -1, 7], [62, 0, 8, 13, -1, 1, 9, 8], [64, 0, 1, 11, 3, 5, 1, 8],
  [66, 0, 5, 8, -1, 1, 11, 8], [70, 2, 1, 2, -1, 0, -1, 8], [71, 3, 0, 2, -1, 0, -1, 8], [72, 3, 0, 2, -1, 0, -1, 8],
  [73, 0, 9, 14, -1, 1, 9, 9], [75, 0, 5, 12, -1, 1, 6, 9], [76, 0, 3, 11, 1, 4, 4, 9], [77, 0, 6, 10, -1, 1, 10, 9],
  [78, 0, 5, 8, -1, 1, 11, 9], [79, 2, 1, 2, -1, 0, -1, 9], [80, 3, 0, 2, -1, 0, -1, 9], [81, 3, 0, 2, -1, 0, -1, 9],
  [82, 3, 0, 2, -1, 0, -1, 9], [85, 0, 1, 13, 4, 6, 1, 10], [87, 0, 9, 10, -1, 1, 13, 10],
  [97, 2, 1, 2, -1, 0, -1, 10], [98, 3, 0, 2, -1, 0, -1, 10], [99, 0, 8, 14, -1, 1, 8, 11],
  [101, 0, 9, 12, -1, 1, 11, 11], [103, 0, 1, 10, 2, 4, 1, 11], [105, 0, 5, 7, -1, 1, 9, 11],
  [106, 2, 1, 2, -1, 0, -1, 11], [107, 3, 0, 2, -1, 0, -1, 11], [108, 3, 0, 2, -1, 0, -1, 11],
  [109, 3, 0, 2, -1, 0, -1, 11]];
const ENV = { FIRSTHEARTH_SEATS: 'p,c1', FIRSTHEARTH_SEED: '4' };
/** wait for the person's planned decision i: the table has counted the decisions before it and offers the planned
 *  targets (a place, or a menu) */
async function planWait(play, i, what = `decision ${i + 1}`) {
  const [d, kind, , nt] = PLAN[i];
  const ready = (x) => mineNow(x) && x[P + 'decisions'] === d && x[P + 'targets'] === nt && x[P + 'mode'] === (kind ? 2 : 0);
  await play.waitFor(ready, { every: 2, limit: 4000, what });
  await play.wait(8);
  const s = await play.state();
  if (!ready(s)) throw new Error(`${what}: the table changed (${s[P + 'decisions']} decisions, ${s[P + 'targets']} targets, mode ${s[P + 'mode']})`);
  if (s[P + 'decisions'] > d) throw new Error(`${what}: past it`);
  return s;
}
/** confirm target k at frame f; a press the table did not take yet (still showing a step, its targets about to be
 *  laid out again) is pressed again a little later, the cursor walked back to k first */
async function confirmOn(play, k, f, changed) {
  await walkTo(play, k);
  await play.tapAt(f, 'south');
  for (let n = 0; n < 12; n++) {
    await play.wait(6);
    if (changed(await play.state())) return;
    await play.wait(10);
    if (changed(await play.state())) return;
    await walkTo(play, k);
    await play.tap('south', { after: 4, settle: 2 });
  }
  throw new Error(`a confirm on target ${k} at ${f} was never taken`);
}
/** the person's planned decision i: the target, and for a gathering place the count chip; at frames fPick / fChip
 *  when given (else at once) */
async function planDo(play, i, { fPick, fChip, walkChipAt } = {}) {
  const [d, , idx, , chip, mx] = PLAN[i];
  await walkTo(play, idx);
  const f = fPick ?? (await play.now()) + 6;
  if (chip < 0) { await confirmOn(play, idx, f, (x) => x[P + 'decisions'] > d); return; }
  await confirmOn(play, idx, f, (x) => x[P + 'mode'] === 1 && x[P + 'targets'] === mx);
  if (walkChipAt) await play.until(walkChipAt);
  await walkTo(play, chip);
  await confirmOn(play, chip, fChip ?? (await play.now()) + 6, (x) => x[P + 'decisions'] > d);
}

export const captures = {
  // A person (Ochre) on one pad against a Normal computer (River), round 1 and the start of round 2. The how-to-play card
  // is open as the match begins and the person closes it after the goal. Then, each choice waited on while the
  // narration explains it: two kin to the forest (the count chips stepped from three to two), two kin to the hearth,
  // the last kin to the cheapest lore card. Home again, the person takes the card; the rest of the round plays out (the
  // computer's kin, the feeding) and round 2 begins with the person's first planned choice.
  main: {
    app: 'firsthearth',
    seed: 1,
    env: ENV,
    log: LOG,
    frames: 9000,
    pad: [[735, 'south'], [2846, 'left'], [2858, 'left'], [2870, 'left'], [3056, 'south'], [3190, 'left'], [3470, 'south'], [3874, 'left'], [3886, 'left'], [3898, 'down'], [4192, 'south'], [5627, 'south'], [5807, 'south'], [6070, 'up'], [6086, 'south'], [6105, 'right'], [6117, 'right'], [6129, 'right'], [6141, 'right'], [6153, 'right'], [6169, 'south']],
    expect: [
      { frame: at('goal', 3), state: { [P + 'help']: 1, [P + 'decisions']: 0 }, why: 'the how-to-play card is open as the match begins' },
      { frame: at('send', T.send.at[3]), state: { [P + 'mode']: 1, [P + 'decisions']: 0, [P + 'cursor']: 1 }, why: 'the forest chosen, the chip for two kin' },
      { frame: at('cpu', 0.5), state: { [P + 'decisions']: (d) => d >= 1, [P + 'mode']: 0 }, why: 'two kin sent to the forest' },
      { frame: at('card'), state: { [P + 'decisions']: 4, [P + 'cpu_moves']: 2 }, why: 'two kin at the hearth, the computer answered' },
      { frame: at('rest'), state: { [P + 'decisions']: (d) => d >= 5 }, why: 'the last kin on the cheapest card' },
      { frame: 9000, state: { [P + 'round']: (r) => r >= 2, [P + 'over']: 0, [P + 'decisions']: (d) => d >= 8, [P + 'score']: (p) => p[0] >= 2 }, why: 'round 1 played out (the card bought), round 2 begun' },
    ],
    shots: shotsAt('main', 9000, [['scene goal', 3], ['scene table', 2], ['scene table', T.table.at[1] + 2], ['scene table', T.table.at[2] + 2],
      ['scene table', T.table.at[3] + 2], ['scene send', T.send.at[1] + 1], ['scene send', T.send.at[2] + 2], ['scene send', T.send.at[3] + 1],
      ['forest', 0.5], ['scene cpu', 3], ['scene village', 2], ['village', 0.5], ['scene card', 2], ['card', 0.5], ['buy', -1], ['buy', 0.5],
      ['bought', 1], ['bought', 3], ['round 2', 0.5], ['round 2', 4], ['round 2 choice', 0.5], ['end', -0.1]]),
    async build(play) {
      const s0 = await play.waitFor((s) => s[P + 'help'] === 1, { every: 1, what: 'the how-to-play card' });
      const G = s0['cw.frame'];
      await play.mark(`card at ${G} (nominal ${G0})`);
      const F = (id, s = 0) => G + AT[id] + fr(s);
      // the goal over the how-to-play card; the card closes at the scene's end
      await play.mark('scene goal');
      await step(play, 'goal', async () => {
        await confirm(play, F('goal', T.goal.dur - 0.5), (s) => s[P + 'help'] === 0);
      });
      await play.until(F('table')); await play.mark('scene table');
      // the first choice: every place is open; the cursor walks to the forest, the chips step from three kin to two
      await play.until(F('send')); await play.mark('scene send');
      await step(play, 'send', async () => {
        await planWait(play, 0, 'the first choice');
        await play.until(F('send', T.send.at[1] + 0.5));
        await planDo(play, 0, { fPick: F('send', T.send.at[2] + 0.4), walkChipAt: F('send', T.send.at[2] + 2.6), fChip: F('send', T.send.at[3] + 1.8) });
        await play.mark('forest');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // the second choice: two kin to the hearth
      await play.until(F('village')); await play.mark('scene village');
      await step(play, 'village', async () => {
        await planWait(play, 1, 'the second choice');
        await play.until(F('village', 1.0));
        await planDo(play, 1, { fPick: F('village', T.village.at[1] + 1.5) });
        await play.mark('village');
      });
      // the third choice: the last kin to the cheapest card
      await play.until(F('card')); await play.mark('scene card');
      await step(play, 'card', async () => {
        await planWait(play, 2, 'the third choice');
        await play.until(F('card', 0.8));
        await planDo(play, 2, { fPick: F('card', T.card.at[1] + 1.6) });
        await play.mark('card');
      });
      // the rest of the round: the computer's kin, the person's planned choices (the card bought), the feeding; then
      // round 2 begins with the person's first choice there
      await play.until(F('rest')); await play.mark('scene rest');
      await step(play, 'rest', async () => {
        const phase = (p, what) => play.waitFor((x) => x[P + 'phase'] === p, { every: 2, limit: 3000, what });
        await phase(PH.resolve, 'the kin coming home'); await play.mark('home');
        for (let i = 3; i < PLAN.length && PLAN[i][7] === 1; i++) {
          await planWait(play, i);
          if (PLAN[i][1] === 3) { await play.mark('buy'); await play.wait(40); }
          await planDo(play, i);
        }
        await play.mark('bought');
        // the feeding and the new cards: no choice for anyone this round, the table shows them on its own
        await play.waitFor((x) => x[P + 'round'] >= 2, { every: 2, limit: 3000, what: 'round 2' });
        await play.mark('round 2');
        const i = PLAN.findIndex((x) => x[7] === 2);
        await planWait(play, i);
        await planDo(play, i);
        await play.mark('round 2 choice');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
  // The same match played to its end at the game's short self-playing beats: the planned decisions at the person's own
  // pace, until the game ends and the final scores show.
  ending: {
    app: 'firsthearth',
    seed: 1,
    env: { ...ENV, FIRSTHEARTH_FAST: '1', FIRSTHEARTH_NO_HELP: '1' },
    log: LOG,
    frames: 8000,
    pad: [[56, 'left'], [68, 'left'], [80, 'left'], [96, 'south'], [115, 'left'], [131, 'south'], [172, 'left'], [184, 'left'], [196, 'down'], [212, 'south'], [259, 'south'], [318, 'south'], [421, 'up'], [437, 'south'], [456, 'right'], [468, 'right'], [480, 'right'], [492, 'right'], [504, 'right'], [520, 'south'], [709, 'right'], [721, 'right'], [733, 'right'], [745, 'right'], [757, 'up'], [773, 'south'], [810, 'up'], [822, 'up'], [838, 'south'], [857, 'right'], [869, 'right'], [885, 'south'], [1194, 'right'], [1206, 'right'], [1218, 'right'], [1230, 'right'], [1242, 'right'], [1254, 'up'], [1270, 'south'], [1315, 'south'], [1352, 'up'], [1368, 'south'], [1387, 'right'], [1399, 'right'], [1411, 'right'], [1427, 'south'], [1556, 'south'], [1625, 'south'], [1666, 'up'], [1678, 'up'], [1694, 'south'], [1717, 'south'], [1754, 'up'], [1770, 'south'], [1793, 'south'], [1834, 'right'], [1846, 'right'], [1858, 'right'], [1870, 'up'], [1882, 'right'], [1898, 'south'], [1991, 'south'], [2054, 'south'], [2187, 'right'], [2199, 'right'], [2211, 'right'], [2223, 'right'], [2235, 'right'], [2247, 'up'], [2263, 'south'], [2310, 'right'], [2322, 'right'], [2338, 'south'], [2369, 'south'], [2396, 'right'], [2412, 'south'], [2439, 'up'], [2451, 'right'], [2467, 'south'], [2486, 'left'], [2502, 'south'], [2529, 'up'], [2545, 'south'], [2638, 'south'], [2701, 'south'], [2738, 'south'], [2775, 'south'], [2846, 'right'], [2858, 'right'], [2870, 'right'], [2882, 'right'], [2894, 'up'], [2910, 'south'], [2947, 'up'], [2959, 'up'], [2975, 'south'], [2994, 'right'], [3006, 'right'], [3022, 'south'], [3137, 'south'], [3288, 'south'], [3329, 'up'], [3341, 'left'], [3353, 'up'], [3369, 'south'], [3388, 'right'], [3404, 'south'], [3451, 'right'], [3467, 'south'], [3616, 'south'], [3647, 'south'], [3684, 'south'], [3755, 'right'], [3771, 'south'], [3820, 'right'], [3832, 'right'], [3844, 'right'], [3856, 'up'], [3872, 'south'], [3899, 'right'], [3911, 'right'], [3923, 'right'], [3935, 'up'], [3947, 'right'], [3963, 'south'], [3982, 'left'], [3998, 'south'], [4025, 'right'], [4041, 'south'], [4068, 'right'], [4084, 'south'], [4143, 'south'], [4174, 'south'], [4211, 'south'], [4244, 'left'], [4260, 'south'], [4407, 'left'], [4419, 'left'], [4431, 'up'], [4443, 'left'], [4455, 'up'], [4471, 'south'], [4490, 'right'], [4502, 'right'], [4518, 'south'], [4565, 'south'], [4824, 'south'], [4855, 'south'], [4934, 'south'], [4971, 'right'], [4987, 'south'], [5034, 'up'], [5046, 'up'], [5062, 'south'], [5085, 'south'], [5130, 'south'], [5189, 'south'], [5220, 'south'], [5257, 'south'], [5294, 'south']],
    expect: [
      { frame: 2000, state: { [P + 'round']: (r) => r >= 3 }, why: 'the rounds go on' },
      { frame: 8000, state: { [P + 'over']: 1, [P + 'winner']: 0, [P + 'round']: 11, [P + 'score']: (p) => p[0] > p[1] && p[0] - p[1] <= 10 }, why: 'the game is over after round 11, the person ahead by a few points' },
    ],
    shots: shotsAt('ending', 8000, [['round 2', 1], ['round 4', 1], ['round 6', 1], ['round 8', 1], ['round 10', 1], ['round 11', 1], ['last choice', 1],
      ['over', -1], ['over', 0.5], ['over', 4], ['over', 10]]),
    async build(play) {
      let round = 0;
      const rounds = async () => { const s = await play.state(); if (s[P + 'round'] !== round) { round = s[P + 'round']; await play.mark(`round ${round}`); } };
      await step(play, 'to the end', async () => {
        await play.waitFor((s) => s[P + 'help'] === 0, { every: 2, limit: 600, what: 'the table' });
        for (let i = 0; i < PLAN.length; i++) {
          await play.waitFor((x) => x[P + 'round'] >= PLAN[i][7], { every: 2, limit: 4000, what: `round ${PLAN[i][7]}` });
          await rounds();
          if (i === PLAN.length - 1) await play.mark('last choice');
          await planWait(play, i);
          await planDo(play, i);
        }
        await play.waitFor((x) => x[P + 'over'], { every: 4, limit: 3000, what: 'the end' });
        await rounds();
        await play.mark('over');
      });
      await play.until(8000);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the proof run's shots (two seats). The camera never moves.
// options and rollLine were only seen small (the buy menu and the roll line): check them before the final recording.
export const targets = {
  helpCard: { box: [150, 225, 1650, 630] },
  board: { box: [270, 115, 1380, 510] },
  gather: { box: [400, 120, 1130, 200] },
  village: { box: [380, 310, 1120, 180] },
  hunt: { box: [400, 310, 350, 170] },
  forest: { box: [400, 130, 320, 180] },
  hearth: { box: [765, 330, 180, 150] },
  garden: { box: [985, 330, 175, 150] },
  toolBench: { box: [1200, 330, 290, 150] },
  cards: { box: [340, 475, 580, 145] },
  buildings: { box: [995, 490, 630, 125] },
  infoLine: { box: [255, 635, 1410, 56] },
  options: { box: [480, 520, 960, 210] },
  rollLine: { box: [520, 115, 880, 64] },
  panels: { box: [495, 12, 925, 100] },
  myPanel: { box: [495, 12, 455, 100] },
  cpuPanel: { box: [970, 15, 450, 96] },
  myMat: { box: [80, 705, 510, 345] },
  prompt: { box: [570, 995, 800, 56] },
  result: { box: [390, 345, 1140, 350] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Lead a village at the dawn of time. Hunt, gather, grow and build, round after round.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 2) }, lines: [
    { text: 'Your goal is the most points when the game ends. Buildings, lore cards and goods left over all score.', ring: 'helpCard' },
    { text: 'This card opens as the game begins, and again from the pause menu whenever you need it.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 765) }, lines: [
    { text: 'Here is the board. Across the top are places to gather: the forest for wood, the clay bank, the quarry for stone, and the river for gold.', ring: 'gather' },
    { text: 'Below them are the hunting grounds for food, the hearth, the garden and the tool bench.', ring: 'village' },
    { text: 'Along the front are four cards of lore, each priced in goods, and the buildings beside them.', ring: [{ target: 'cards', for: 3.4 }, { target: 'buildings', at: 3.6 }] },
    { text: 'The panels at the top count each village\'s kin, food, field and tools. Your goods sit on your mat.', ring: [{ target: 'myPanel', for: 3.6 }, { target: 'myMat', at: 3.8 }] },
  ] },
  { id: 'send', clip: { capture: 'main', from: fromMark('main', 'scene send', 2359) }, lines: [
    { text: 'Each round has three parts. First, send your kin out. Take turns sending one or more kin to one place.', ring: 'board' },
    { text: 'The line in the middle says what the place under the cursor gives.', ring: 'infoLine' },
    { text: 'At a gathering place, you also choose how many kin to send. More kin roll more dice.', ring: 'forest' },
    { text: 'Here, two of your kin go to the forest.', ring: 'forest' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: fromMark('main', 'scene cpu', 3532) }, lines: [
    { text: 'Then the computer sends some of its kin, and it\'s your turn again.', ring: 'cpuPanel' },
  ] },
  { id: 'village', clip: { capture: 'main', from: fromMark('main', 'scene village', 3812) }, lines: [
    { text: 'The hearth takes exactly two kin, and a new kin joins your village.', ring: 'hearth' },
    { text: 'The garden gives one more food every round. The tool bench gives a tool, which adds to a roll once a round.', ring: [{ target: 'garden', for: 2.6 }, { target: 'toolBench', at: 2.8 }] },
    { text: 'With two villages, each place takes only one of them, except the hunting grounds, which have room for everyone.', ring: 'board' },
    { text: 'And only two of the hearth, the garden and the tool bench can be used in a round.', ring: ['hearth', 'garden', 'toolBench'] },
  ] },
  { id: 'card', clip: { capture: 'main', from: fromMark('main', 'scene card', 5221) }, lines: [
    { text: 'A card or a building takes one kin. You pay for it when your kin come home.', ring: ['cards', 'buildings'] },
    { text: 'The last kin goes to the cheapest lore card.', ring: 'cards' },
  ] },
  { id: 'home', clip: { capture: 'main', from: fromMark('main', 'card', 5650, 6), to: fromMark('main', 'bought', 5860), speed: 0.5 }, lines: [
    { text: 'Second, bring your kin home. At each gathering place, roll a die for every kin there.', ring: 'rollLine' },
    { text: 'Every three pips at the forest make one wood. Clay needs four, stone five, gold six, and food needs only two, at the hunting grounds.', ring: 'gather' },
    { text: 'Then pay for each card or building your kin visited, or let it go.', ring: 'options' },
  ] },
  { id: 'feed', clip: { capture: 'main', from: fromMark('main', 'bought', 5866), to: fromMark('main', 'round 2', 6300, 388), speed: 0.5 }, lines: [
    { text: 'Third, feed your village. Your field gives its food first, then each kin eats one.', ring: 'myPanel' },
    { text: 'If you are short, pay with goods, or go hungry and lose ten points.' },
    { text: 'Then the cheapest card goes to the fire, new cards come in, and the next village starts the round.', ring: 'cards' },
  ] },
  { id: 'lore', clip: { capture: 'ending', from: fromMark('ending', 'round 8', 4540) }, lines: [
    { text: 'Lore cards often give something right away. At the end, each set of different marks on them scores its size times itself.', ring: 'cards' },
    { text: 'Other cards show workers, who score for your field, your tools, your buildings or your kin.', ring: 'panels' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: fromMark('ending', 'over', 5940, -fr(4)) }, lines: [
    { text: 'The game ends after a round in which a building pile runs out or the cards can\'t be refilled, as here. At the latest, it ends after round fourteen.' },
    { text: 'Then each good left scores a point, the cards add their scores, and the most points wins.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: fromMark('ending', 'round 3', 1200) }, lines: [
    { text: 'A couple of tips. Grow your village early: more kin means more choices every round.', ring: 'hearth' },
    { text: 'And keep food coming in, from the hunt or the garden, so you never go hungry.', ring: ['hunt', 'garden'] },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to lead your village. Have fun!' },
  ] },
];
