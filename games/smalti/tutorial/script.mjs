// Smalti's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the last pool job, so the script stands alone without out/; a newer
// out/tutorial/smalti/<capture>-built.json (a rebuild) takes their place.
const BUILT = {};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/smalti/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'smalti',
  title: 'Smalti',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f2c05a',
  tagline: 'Draft colored glass from round trays and set it into your own mosaic.',
};

const LOG = ['game.round', 'game.turn', 'game.mode', 'game.busy', 'game.help', 'game.moves', 'game.cpu_moves', 'game.score',
  'game.person_kinds', 'game.over', 'game.ntargets', 'game.cursor'];
// the person's moves by kind (game.person_kinds): from a tray onto a row, a tray onto the strip, the centre onto a row,
// the centre onto the strip
const K = { trayRow: 0, trayFloor: 1, centreRow: 2, centreFloor: 3 };
// a target's code (game.target_code): a group is source * 16 + colour (the centre is source 9), a row 1000 + row, the
// breakage strip 1005
const CENTRE = 9, STRIP = 1005;
const mine = (s) => s['game.turn'] === 0 && !s['game.busy'] && !s['game.help'] && !s['game.over'] && s['game.ntargets'] > 0;

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 11.53, at: [0.6, 6.44] },
  table: { dur: 29.94, at: [0.6, 7.57, 14.78, 22.4, 26.54] },
  turn: { dur: 24.42, at: [0.6, 5.35, 9.2, 14.38, 19.48] },
  cpu: { dur: 5.47, at: [0.6] },
  centre: { dur: 13.03, at: [0.6, 3.29] },
  strip: { dur: 16.46, at: [0.6, 6.03, 11.85] },
};
const fr = (s) => Math.round(s * 60);
/** a clip's first frame: the mark of the schedule last built (out/tutorial/smalti/<capture>-built.json), else the fallback */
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
// where each scene of the main capture starts (cart frames after the match begins, G): each starts where the one
// before it ends, so the clips run on without a jump
const G0 = 6; // the match begins a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'turn', 'cpu', 'centre', 'strip'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
  AT.rest = f;
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

/** confirm (or another button) at a frame: run up to it, then press (now + 4 when it has passed: logged as late) */
const pressAt = (play, f, b = 'south') => play.tapAt(f, b);
const points = (s) => Array.from({ length: s['game.ntargets'] }, (_, i) => [s['game.target_px'][2 * i], s['game.target_px'][2 * i + 1]]);
/** walk the cursor with the d-pad to a target, one press at a time, toward it on the picture */
async function walkTo(play, target) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 30; n++) {
    const cur = s['game.cursor'];
    if (cur === target) return;
    const t = points(s), dx = t[target][0] - t[cur][0], dy = t[target][1] - t[cur][1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[0];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 7 });
    s = await play.state();
  }
  throw new Error(`the cursor never reached target ${target} (at ${s['game.cursor']})`);
}
const myTurn = (play, what, limit = 3000) => play.waitFor(mine, { every: 2, limit, what });
/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}

// The person's moves (seat 0) for seed 5 against a Normal computer, worked out headless from the game's own rules and
// computer (the same bag draws and per-decision computer seeds as the cart, so the computer answers the same way): the
// opening the narration walks through (a tray group onto a row, a centre group onto a row with the roundel, one tile
// straight onto the strip), then the choices of a deeper search than the Normal computer's. Each is [the group's code
// (source * 16 + colour), the row's code (1000 + row, 1005 the strip), the round, the moves played before it]. The game ends after round 5, 34 to
// 30 to the person, who finishes two mosaic rows.
const PLAN = [
  [2, 1000, 1, 0], [148, 1003, 1, 2], [48, 1005, 1, 4], [145, 1002, 1, 6], [146, 1001, 1, 8], [3, 1001, 2, 10],
  [48, 1000, 2, 12], [68, 1002, 2, 14], [146, 1004, 2, 16], [145, 1005, 2, 18], [144, 1003, 2, 20],
  [51, 1000, 3, 22], [146, 1004, 3, 24], [4, 1001, 3, 26], [145, 1005, 3, 28], [146, 1005, 3, 30], [0, 1001, 4, 31],
  [17, 1000, 4, 33], [144, 1003, 4, 35], [32, 1003, 4, 37], [145, 1004, 4, 39], [144, 1005, 4, 41],
  [17, 1001, 5, 44], [68, 1000, 5, 46], [33, 1004, 5, 48], [146, 1003, 5, 50], [144, 1005, 5, 52]];
const ENV = { SMALTI_SEATS: 'p,c1', SMALTI_SEED: '5' };
/** the cursor's target holding a code (a group or a row), or throws: the table is not the planned one */
function targetOf(s, code, what) {
  const k = s['game.target_code'].slice(0, s['game.ntargets']).indexOf(code);
  if (k < 0) throw new Error(`${what}: no target ${code} (${s['game.target_code'].slice(0, s['game.ntargets']).join(',')})`);
  return k;
}
/** the person's planned turn i: the table shows the moves before it and offers the planned group (the targets of the
 *  last placing stay listed for a few frames after it lands, so the count of moves played and the group's code say
 *  the table is ready) */
async function planReady(play, i) {
  const [group, , round, before] = PLAN[i];
  const ready = (x) => mine(x) && x['game.mode'] === 0 && x['game.moves'] === before &&
    x['game.target_code'].slice(0, x['game.ntargets']).includes(group);
  await play.waitFor((x) => ready(x) || x['game.moves'] > before, { every: 2, limit: 3000, what: `turn ${i + 1}` });
  await play.wait(4);
  const s = await play.state();
  if (!ready(s)) throw new Error(`turn ${i + 1}: ${s['game.moves']} moves, planned ${before}; round ${s['game.round']} (${round})`);
  return s;
}
/** the person's planned turn i, at their own pace: the group, then the row */
async function planTurn(play, i) {
  const s = await planReady(play, i);
  const [group, row] = PLAN[i];
  await walkTo(play, targetOf(s, group, `turn ${i + 1}`));
  await play.tap('south', { after: 12, settle: 8 });
  await walkTo(play, targetOf(await play.state(), row, `turn ${i + 1} row`));
  await play.tap('south', { after: 12, settle: 8 });
  await play.waitFor((x) => x['game.moves'] !== s['game.moves'], { every: 2, limit: 300, what: `turn ${i + 1} landing` });
}

export const captures = {
  // A person (Rubino) on one pad against a Normal computer (Lapis), round 1 and the start of round 2. The person opens
  // the how-to-play card while the goal is told, then waits on each choice while the narration explains it: a tray
  // group onto a row; a group from the centre (taking the roundel); one tile straight onto the breakage strip. The
  // rest of round 1 is the planned turns, and the round end sets the full rows into the mosaics.
  main: {
    app: 'smalti',
    seed: 1,
    env: ENV,
    log: LOG,
    frames: 8400,
    pad: [[21, 'north'], [665, 'south'], [2788, 'south'], [3684, 'south'], [4346, 'right'], [4358, 'right'], [4370, 'down'], [4493, 'south'], [4613, 'south'], [5440, 'south'], [5815, 'down'], [5827, 'down'], [5933, 'south'], [6070, 'south'], [6093, 'south'], [6198, 'south'], [6221, 'south']],
    expect: [
      { frame: at('goal', 3), state: { 'game.help': 1 }, why: 'the how-to-play card is open' },
      { frame: at('turn', T.turn.at[3]), state: { 'game.mode': 1, 'game.moves': 0 }, why: 'a group in hand, the row to choose' },
      { frame: at('cpu', 0.4), state: { 'game.moves': (m) => m >= 1, 'game.person_kinds': (k) => k[K.trayRow] === 1 }, why: 'the first take: a tray onto a row' },
      { frame: at('strip'), state: { 'game.person_kinds': (k) => k[K.centreRow] === 1 }, why: 'the second take: the centre onto a row' },
      { frame: at('rest'), state: { 'game.person_kinds': (k) => k[K.trayFloor] === 1 }, why: 'the third: straight onto the strip' },
      { frame: 8400, state: { 'game.round': 2, 'game.over': 0, 'game.score': (p) => p[0] >= 3 && p[0] >= p[1] }, why: 'round 1 scored, the person level or ahead, round 2 dealt' },
    ],
    shots: shotsAt('main', 8400, [['scene goal', 3], ['scene table', 2], ['scene table', 8], ['scene table', 15], ['scene table', 21],
      ['scene turn', T.turn.at[1] + 1], ['scene turn', T.turn.at[2] + 1.5], ['scene turn', T.turn.at[3] + 2], ['placed 1', 0.5], ['scene cpu', 4],
      ['scene centre', 2.5], ['scene centre', T.centre.at[1] + 1], ['placed 2', 0.5], ['scene strip', 4], ['scene strip', T.strip.at[2] + 1.5],
      ['placed 3', 0.5], ['scene rest', 3], ['round end (the last take)', 1], ['round end (the last take)', 5], ['round end (the last take)', 10],
      ['round 2', 1], ['end', -0.1]]),
    async build(play) {
      const s0 = await play.waitFor((s) => s['game.players'] === 2, { every: 1, what: 'the match' });
      const G = s0['cw.frame'];
      await play.mark(`match at ${G} (nominal ${G0})`);
      const F = (id, s = 0) => G + AT[id] + fr(s);
      // the goal: the how-to-play card opens, and closes at the scene's end
      await play.until(F('goal')); await play.mark('scene goal');
      await step(play, 'goal', async () => {
        await pressAt(play, F('goal', 0.3), 'north');
        await pressAt(play, F('goal', T.goal.dur - 0.5));
      });
      await play.until(F('table')); await play.mark('scene table');
      // the first turn: a tray group, then a row it fits on
      await play.until(F('turn')); await play.mark('scene turn');
      await step(play, 'turn', async () => {
        const s = await planReady(play, 0);
        await play.until(F('turn', T.turn.at[1] - 1.6));
        await walkTo(play, targetOf(s, PLAN[0][0], 'the first turn'));
        await pressAt(play, F('turn', T.turn.at[1] - 0.4));
        await play.until(F('turn', T.turn.at[4] - 1.0));
        await walkTo(play, targetOf(await play.state(), PLAN[0][1], 'the first row'));
        await pressAt(play, F('turn', T.turn.at[4] + 0.4));
        await play.mark('placed 1');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // the second turn: a group from the centre (the roundel comes with it), onto a row
      await play.until(F('centre')); await play.mark('scene centre');
      await step(play, 'centre', async () => {
        const s = await planReady(play, 1);
        await play.until(F('centre', 1.0));
        await walkTo(play, targetOf(s, PLAN[1][0], 'the centre group'));
        await pressAt(play, F('centre', T.centre.at[1] + 0.2));
        await walkTo(play, targetOf(await play.state(), PLAN[1][1], 'the second row'));
        await pressAt(play, F('centre', T.centre.at[1] + 2.2));
        await play.mark('placed 2');
      });
      // the third turn: one tile, sent straight to the breakage strip
      await play.until(F('strip')); await play.mark('scene strip');
      await step(play, 'strip', async () => {
        const s = await planReady(play, 2);
        await play.until(F('strip', T.strip.at[1] - 1.0));
        await walkTo(play, targetOf(s, PLAN[2][0], 'the third group'));
        await pressAt(play, F('strip', T.strip.at[1] + 0.2));
        await play.until(F('strip', T.strip.at[2] + 0.6));
        await walkTo(play, targetOf(await play.state(), PLAN[2][1], 'the strip'));
        await pressAt(play, F('strip', T.strip.at[2] + 2.6));
        await play.mark('placed 3');
      });
      // the rest of the round: the planned turns at the person's own pace, until the round end sets the tiles
      await play.until(F('rest')); await play.mark('scene rest');
      await step(play, 'rest', async () => {
        for (let i = 3; i < PLAN.length && PLAN[i][2] === 1; i++) await planTurn(play, i);
      });
      await play.mark('round end (the last take)');
      await step(play, 'round 2', async () => {
        await play.waitFor((s) => s['game.round'] === 2 && !s['game.busy'], { every: 2, limit: 3000, what: 'round 2 dealt' });
        await play.mark('round 2');
      });
      await play.until(8400);
      await play.mark('end');
    },
  },
  // The same match played to its end at the game's short self-playing waits: the planned turns, until the person
  // finishes a mosaic row and the final scores show.
  ending: {
    app: 'smalti',
    seed: 1,
    env: { ...ENV, SMALTI_FAST: '1' },
    log: LOG,
    frames: 5400,
    pad: [[46, 'south'], [69, 'south'], [106, 'right'], [118, 'right'], [130, 'down'], [152, 'south'], [175, 'south'], [226, 'south'], [239, 'down'], [251, 'down'], [273, 'south'], [320, 'south'], [343, 'south'], [394, 'south'], [417, 'south'], [566, 'south'], [589, 'south'], [626, 'left'], [638, 'left'], [650, 'left'], [662, 'left'], [684, 'south'], [707, 'south'], [754, 'down'], [766, 'down'], [778, 'down'], [800, 'south'], [823, 'south'], [864, 'right'], [886, 'south'], [899, 'down'], [921, 'south'], [962, 'down'], [984, 'south'], [997, 'down'], [1019, 'south'], [1070, 'south'], [1093, 'south'], [1264, 'down'], [1276, 'down'], [1288, 'right'], [1300, 'down'], [1322, 'south'], [1345, 'south'], [1394, 'right'], [1406, 'right'], [1418, 'right'], [1430, 'down'], [1452, 'south'], [1475, 'south'], [1522, 'down'], [1544, 'south'], [1567, 'south'], [1618, 'south'], [1641, 'south'], [1692, 'south'], [1715, 'south'], [1848, 'south'], [1871, 'south'], [1918, 'right'], [1940, 'south'], [1963, 'south'], [2006, 'right'], [2018, 'right'], [2040, 'south'], [2063, 'south'], [2120, 'south'], [2143, 'south'], [2184, 'right'], [2206, 'south'], [2229, 'south'], [2280, 'south'], [2303, 'south'], [2474, 'right'], [2496, 'south'], [2519, 'south'], [2566, 'down'], [2578, 'down'], [2590, 'down'], [2612, 'south'], [2635, 'south'], [2684, 'right'], [2706, 'south'], [2719, 'down'], [2741, 'south'], [2782, 'left'], [2804, 'south'], [2827, 'south'], [2878, 'south'], [2901, 'south']],
    expect: [
      { frame: 1500, state: { 'game.round': (r) => r >= 2 }, why: 'the rounds go on' },
      { frame: 5400, state: { 'game.over': 1, 'game.round': 5, 'game.score': (p) => p[0] > p[1] && p[0] - p[1] <= 8 }, why: 'the game is over after round 5, the person ahead by a few points' },
    ],
    shots: shotsAt('ending', 5400, [['round 2', 1], ['round 3', 4], ['round 4', 1], ['round 5', -0.3], ['round 5', 1], ['over', -0.2], ['over', 1], ['over', 4], ['over', 10]]),
    async build(play) {
      let round = 0;
      const marks = async () => { const s = await play.state(); if (s['game.round'] !== round) { round = s['game.round']; await play.mark(`round ${round}`); } };
      await step(play, 'to the end', async () => {
        for (let i = 0; i < PLAN.length; i++) {
          await play.waitFor((x) => mine(x) || x['game.round'] !== round, { every: 2, limit: 3000, what: 'a turn or a round' });
          await marks();
          await planTurn(play, i);
        }
        for (;;) {
          const s = await play.waitFor((x) => x['game.over'] || x['game.round'] !== round, { every: 4, limit: 3000, what: 'the end' });
          await marks();
          if (s['game.over']) break;
        }
        await play.mark('over');
      });
      await play.until(5400);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the proof run's shots (out/tutorial/smalti/*-shots, two seats).
// The camera never moves.
export const targets = {
  helpCard: { box: [380, 135, 1200, 810] },
  trays: { box: [350, 130, 445, 275] },
  centre: { box: [1105, 95, 510, 350] },
  myBoard: { box: [45, 458, 905, 558] },
  myRows: { box: [100, 490, 400, 365] },
  myMosaic: { box: [535, 492, 378, 360] },
  myStrip: { box: [92, 878, 548, 112] },
  myScore: { box: [152, 502, 208, 126] },
  cpuBoard: { box: [968, 458, 908, 558] },
  cpuMosaic: { box: [1418, 492, 382, 360] },
  cpuScore: { box: [1016, 500, 212, 130] },
  round: { box: [880, 8, 160, 50] },
  prompt: { box: [590, 1002, 740, 64] },
  result: { box: [460, 240, 1000, 600] },
};


export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'You draft colored glass tiles and set them into a mosaic of your own.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 3) }, lines: [
    { text: 'Your goal is the highest score when the game ends. Points come from setting tiles into your mosaic.', ring: 'helpCard' },
    { text: 'This how-to card opens from the pause menu, or with the button the prompts show.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 695) }, lines: [
    { text: 'Here is the table. Up top are round trays of four tiles each, and to their right the center, empty for now.',
      ring: [{ target: 'trays', for: 3.6 }, { target: 'centre', at: 3.8 }] },
    { text: 'Your board is on the left. Its staging rows hold one tile at the top, then two, and so on down to five.', ring: [{ target: 'myBoard', for: 2.2 }, { target: 'myRows', at: 2.4 }] },
    { text: 'Beside them is your mosaic, five by five. Each mosaic row takes each color once, in the spot drawn faintly.', ring: 'myMosaic' },
    { text: 'Along the bottom is the breakage strip, for tiles you cannot use.', ring: 'myStrip' },
    { text: 'The computer\'s board is on the right, with its score.', ring: ['cpuBoard', 'cpuScore'] },
  ] },
  { id: 'turn', clip: { capture: 'main', from: fromMark('main', 'scene turn', 2494) }, lines: [
    { text: 'On your turn, pick a color in one tray. You take every tile of that color.', ring: 'trays' },
    { text: 'The bar along the bottom always shows what you can do right now.', ring: 'prompt', caption: 'top' },
    { text: 'Then choose one of your staging rows. The cursor starts on a row where all of them fit.', ring: 'myRows' },
    { text: 'A row holds only one color, and never a color its mosaic row already has.', ring: ['myRows', 'myMosaic'] },
    { text: 'Your tiles go on the row, and the rest of that tray slides into the center.', ring: [{ target: 'myRows', for: 2.0 }, { target: 'centre', at: 2.2 }] },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: fromMark('main', 'scene cpu', 3959) }, lines: [
    { text: 'Then the computer takes its turn, from the same trays and the same center.', ring: 'cpuBoard' },
  ] },
  { id: 'centre', clip: { capture: 'main', from: fromMark('main', 'scene centre', 4287) }, lines: [
    { text: 'You can also take one color from the center.', ring: 'centre' },
    { text: 'The first player each round to do that also takes the gilded roundel. It sits on your breakage strip and costs a point, but its holder starts the next round.', ring: [{ target: 'centre', for: 3.0 }, { target: 'myStrip', at: 3.2 }] },
  ] },
  { id: 'strip', clip: { capture: 'main', from: fromMark('main', 'scene strip', 5069) }, lines: [
    { text: 'If you take more tiles than your row has room for, the extra ones fall to the breakage strip.', ring: 'myStrip' },
    { text: 'Every tile on the strip costs points at the end of the round, more for each one after the first two.', ring: 'myStrip' },
    { text: 'You can also send a group straight there, when no row wants it, like this.', ring: 'myStrip' },
  ] },
  { id: 'rest', clip: { capture: 'main', from: fromMark('main', 'scene rest', 6057), to: fromMark('main', 'round end (the last take)', 6337), fit: true }, lines: [
    { text: 'Turns go back and forth until every tray and the center are empty.', ring: ['trays', 'centre'] },
    { text: 'There is no passing, so every tile gets taken by someone.' },
  ] },
  { id: 'roundend', clip: { capture: 'main', from: fromMark('main', 'round end (the last take)', 6337), speed: 0.5 }, lines: [
    { text: 'Then the round ends. Each full staging row sets one tile into its mosaic row, and that tile scores.', ring: ['myRows', 'myMosaic'] },
    { text: 'The rest of a full row is cleared away. A row that is not full keeps its tiles for next round.', ring: 'myRows' },
    { text: 'The breakage strip costs its points and empties, and the trays fill up again from the bag.', ring: [{ target: 'myStrip', for: 3.0 }, { target: 'trays', at: 3.2 }] },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: fromMark('ending', 'round 5', 1680, -16), speed: 0.6 }, lines: [
    { text: 'Each tile you set scores one point, plus one for every tile it touches in a straight line, across and down.', zoom: { target: 'myMosaic', scale: 1.4 } },
    { text: 'So build your mosaic in connected lines, and the points grow round after round.', ring: 'myScore' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: fromMark('ending', 'over', 2180, -10) }, lines: [
    { text: 'The game ends after a round in which someone finishes a whole row across their mosaic.', ring: 'myMosaic' },
    { text: 'Then come bonuses: two points for each full row, seven for each full column, and ten for all five tiles of one color.', ring: 'result' },
    { text: 'The highest score wins.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: fromMark('ending', 'round 3', 1080, 258) }, lines: [
    { text: 'A couple of tips. Count before you take: a big group can spill onto your breakage strip.', ring: 'myStrip' },
    { text: 'And watch what the computer needs. Taking a color it wants can be a good move too.', ring: 'cpuBoard' },
    { text: 'And a full column is worth seven points at the end, far more than a row.', ring: 'myMosaic' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to set some glass. Have fun!' },
  ] },
];
