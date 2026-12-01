// Smalti's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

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
  table: { dur: 29.99, at: [0.6, 7.63, 14.83, 22.45, 26.59] },
  turn: { dur: 24.42, at: [0.6, 5.35, 9.2, 14.38, 19.48] },
  cpu: { dur: 5.47, at: [0.6] },
  centre: { dur: 13.03, at: [0.6, 3.29] },
  strip: { dur: 16.46, at: [0.6, 6.03, 11.85] },
};
const fr = (s) => Math.round(s * 60);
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

export const captures = {
  // A person (Rubino) on one pad against a Normal computer (Lapis), round 1 and the start of round 2. The person opens
  // the how-to-play card while the goal is told, then waits on each choice while the narration explains it: the first
  // take is the cursor's suggestion (a tray group onto the row it suggests); the second walks the cursor to a group in
  // the centre; the third sends a group straight onto the breakage strip. The rest of round 1 the person takes what the
  // cursor suggests at once, and the round end sets the full rows into the mosaics.
  main: {
    app: 'smalti',
    seed: 1,
    env: { SMALTI_SEATS: 'p,c1', SMALTI_SEED: '5' },
    log: LOG,
    frames: 8400,
    pad: [[21, 'north'], [665, 'south'], [2791, 'south'], [3687, 'south'], [4349, 'right'], [4361, 'right'], [4496, 'south'], [4616, 'south'], [5443, 'south'], [5460, 'down'], [5472, 'down'], [5484, 'down'], [5936, 'south'], [6077, 'south'], [6104, 'south'], [6159, 'south'], [6186, 'south'], [6221, 'south'], [6248, 'south'], [6303, 'south'], [6330, 'south']],
    expect: [
      { frame: at('goal', 3), state: { 'game.help': 1 }, why: 'the how-to-play card is open' },
      { frame: at('turn', T.turn.at[3]), state: { 'game.mode': 1, 'game.moves': 0 }, why: 'a group in hand, the row to choose' },
      { frame: at('cpu', 0.4), state: { 'game.moves': (m) => m >= 1, 'game.person_kinds': (k) => k[K.trayRow] === 1 }, why: 'the first take: a tray onto a row' },
      { frame: at('strip'), state: { 'game.person_kinds': (k) => k[K.centreRow] === 1 }, why: 'the second take: the centre onto a row' },
      { frame: at('rest'), state: { 'game.person_kinds': (k) => k[K.trayFloor] + k[K.centreFloor] === 1 }, why: 'the third: straight onto the strip' },
      { frame: 8400, state: { 'game.round': 2, 'game.over': 0, 'game.score': (p) => p[0] + p[1] > 0 }, why: 'round 1 scored, round 2 dealt' },
    ],
    shots: [at('goal', 3), at('table', 2), at('table', 8), at('table', 15), at('table', 21), at('turn', T.turn.at[1] + 1), at('turn', T.turn.at[2] + 1.5), at('turn', T.turn.at[3] + 2),
      at('turn', T.turn.at[4] + 2.5), at('cpu', 4), at('centre', 2.5), at('centre', T.centre.at[1] + 1), at('centre', T.centre.at[1] + 3.5), at('strip', 4),
      at('strip', T.strip.at[2] + 1.5), at('strip', T.strip.at[2] + 3.5),
      at('rest', 6), at('rest', 12), at('rest', 18), at('rest', 24), at('rest', 30), at('rest', 36), 8100, 8399],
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
      // the first turn: the cursor's group, then the row it suggests
      await play.until(F('turn')); await play.mark('scene turn');
      await step(play, 'turn', async () => {
        await myTurn(play, 'the first turn');
        await pressAt(play, F('turn', T.turn.at[1] - 0.4));
        await pressAt(play, F('turn', T.turn.at[4] + 0.4));
        await play.mark('placed 1');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // the second turn: a group from the centre, onto the row the cursor suggests
      await play.until(F('centre')); await play.mark('scene centre');
      await step(play, 'centre', async () => {
        const s = await myTurn(play, 'the second turn');
        const codes = s['game.target_code'];
        const t = points(s).map((_, i) => i).filter((i) => Math.floor(codes[i] / 16) === CENTRE);
        if (!t.length) throw new Error('no group in the centre');
        await play.until(F('centre', 1.0));
        await walkTo(play, t[0]);
        await pressAt(play, F('centre', T.centre.at[1] + 0.2));
        await pressAt(play, F('centre', T.centre.at[1] + 2.2));
        await play.mark('placed 2');
      });
      // the third turn: the cursor's group, sent straight to the breakage strip
      await play.until(F('strip')); await play.mark('scene strip');
      await step(play, 'strip', async () => {
        await myTurn(play, 'the third turn');
        await pressAt(play, F('strip', T.strip.at[1] + 0.2));
        await play.wait(4);
        const s = await play.state();
        const k = s['game.target_code'].indexOf(STRIP);
        if (k < 0 || k >= s['game.ntargets']) throw new Error('no breakage strip target');
        await walkTo(play, k);
        await pressAt(play, F('strip', T.strip.at[2] + 2.6));
        await play.mark('placed 3');
      });
      // the rest of the round: the person takes what the cursor suggests at once, until the round end sets the tiles
      await play.until(F('rest')); await play.mark('scene rest');
      await step(play, 'rest', async () => {
        for (let n = 0; n < 12; n++) {
          const s = await play.waitFor((x) => mine(x) || x['game.round'] >= 2, { every: 2, limit: 3000, what: 'a turn or the next round' });
          if (s['game.round'] >= 2) break;
          await play.tap('south', { after: 20, settle: 4 });
          await play.tap('south', { after: 20, settle: 4 });
        }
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
  // The same table played to its end at the game's short self-playing waits: the person takes what the cursor suggests,
  // a press every 20 frames, until someone finishes a mosaic row and the final scores show.
  ending: {
    app: 'smalti',
    seed: 1,
    env: { SMALTI_SEATS: 'p,c1', SMALTI_SEED: '5', SMALTI_FAST: '1' },
    log: LOG,
    frames: 5400,
    pad: [[40, 'south'], [63, 'south'], [106, 'south'], [129, 'south'], [172, 'south'], [195, 'south'], [248, 'south'], [271, 'south'], [314, 'south'], [337, 'south'], [480, 'south'], [503, 'south'], [556, 'south'], [579, 'south'], [632, 'south'], [655, 'south'], [708, 'south'], [731, 'south'], [774, 'south'], [797, 'south'], [980, 'south'], [1003, 'south'], [1046, 'south'], [1069, 'south'], [1122, 'south'], [1145, 'south'], [1188, 'south'], [1211, 'south'], [1374, 'south'], [1397, 'south'], [1440, 'south'], [1463, 'south'], [1506, 'south'], [1529, 'south'], [1582, 'south'], [1605, 'south'], [1648, 'south'], [1671, 'south'], [1864, 'south'], [1887, 'south'], [1930, 'south'], [1953, 'south'], [1996, 'south'], [2019, 'south'], [2062, 'south'], [2085, 'south']],
    expect: [
      { frame: 1500, state: { 'game.round': (r) => r >= 2 }, why: 'the rounds go on' },
      { frame: 5400, state: { 'game.over': 1, 'game.round': (r) => r >= 4 }, why: 'someone finished a mosaic row: the game is over' },
    ],
    shots: Array.from({ length: 24 }, (_, i) => 600 + i * 200),
    async build(play) {
      let round = 0;
      await step(play, 'to the end', async () => {
        for (;;) {
          const f = await play.now();
          const s = await play.state();
          if (s['game.round'] !== round) { round = s['game.round']; await play.mark(`round ${round}`); }
          if (s['game.over']) break;
          if (f > 5000) throw new Error('the game did not end');
          if (mine(s)) await play.tapAt(f + 8, 'south', { settle: 12 });
          else await play.wait(10);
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
  { id: 'goal', clip: { capture: 'main', from: 3 }, lines: [
    { text: 'Your goal is the highest score when the game ends. Points come from setting tiles into your mosaic.', ring: 'helpCard' },
    { text: 'This how-to card opens from the pause menu, or with the button the prompts show.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 695 }, lines: [
    { text: 'Here is the table. Up top are round trays of four tiles each, and to their right the center, empty for now.',
      ring: [{ target: 'trays', for: 3.6 }, { target: 'centre', at: 3.8 }] },
    { text: 'Your board is on the left. Its staging rows hold one tile at the top, then two, and so on down to five.', ring: [{ target: 'myBoard', for: 2.2 }, { target: 'myRows', at: 2.4 }] },
    { text: 'Beside them is your mosaic, five by five. Each mosaic row takes each color once, in the spot drawn faintly.', ring: 'myMosaic' },
    { text: 'Along the bottom is the breakage strip, for tiles you cannot use.', ring: 'myStrip' },
    { text: 'The computer\'s board is on the right, with its score.', ring: ['cpuBoard', 'cpuScore'] },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 2494 }, lines: [
    { text: 'On your turn, pick a color in one tray. You take every tile of that color.', ring: 'trays' },
    { text: 'The bar along the bottom always shows what you can do right now.', ring: 'prompt', caption: 'top' },
    { text: 'Then choose one of your staging rows. The cursor starts on a row where all of them fit.', ring: 'myRows' },
    { text: 'A row holds only one color, and never a color its mosaic row already has.', ring: ['myRows', 'myMosaic'] },
    { text: 'Your tiles go on the row, and the rest of that tray slides into the center.', ring: [{ target: 'myRows', for: 2.0 }, { target: 'centre', at: 2.2 }] },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 3959 }, lines: [
    { text: 'Then the computer takes its turn, from the same trays and the same center.', ring: 'cpuBoard' },
  ] },
  { id: 'centre', clip: { capture: 'main', from: 4287 }, lines: [
    { text: 'You can also take one color from the center.', ring: 'centre' },
    { text: 'The first player each round to do that also takes the gilded roundel. It sits on your breakage strip and costs a point, but its holder starts the next round.', ring: [{ target: 'centre', for: 3.0 }, { target: 'myStrip', at: 3.2 }] },
  ] },
  { id: 'strip', clip: { capture: 'main', from: 5069 }, lines: [
    { text: 'If you take more tiles than your row has room for, the extra ones fall to the breakage strip.', ring: 'myStrip' },
    { text: 'Every tile on the strip costs points at the end of the round, more for each one after the first two.', ring: 'myStrip' },
    { text: 'You can also send a group straight there, when no row wants it, like this.', ring: 'myStrip' },
  ] },
  { id: 'rest', clip: { capture: 'main', from: 6057, to: 6337, fit: true }, lines: [
    { text: 'Turns go back and forth until every tray and the center are empty.', ring: ['trays', 'centre'] },
    { text: 'There is no passing, so every tile gets taken by someone.' },
  ] },
  { id: 'roundend', clip: { capture: 'main', from: 6337, speed: 0.5 }, lines: [
    { text: 'Then the round ends. Each full staging row sets one tile into its mosaic row, and that tile scores.', ring: ['myRows', 'myMosaic'] },
    { text: 'The rest of a full row is cleared away. A row that is not full keeps its tiles for next round.', ring: 'myRows' },
    { text: 'The breakage strip costs its points and empties, and the trays fill up again from the bag.', ring: [{ target: 'myStrip', for: 3.0 }, { target: 'trays', at: 3.2 }] },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: 1680, speed: 0.6 }, lines: [
    { text: 'Each tile you set scores one point, plus one for every tile it touches in a straight line, across and down.', zoom: { target: 'cpuMosaic', scale: 1.4 } },
    { text: 'So build your mosaic in connected lines, and the points grow round after round.', ring: 'cpuScore' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 2180 }, lines: [
    { text: 'The game ends after a round in which someone finishes a whole row across their mosaic.', ring: 'cpuMosaic' },
    { text: 'Then come bonuses: two points for each full row, seven for each full column, and ten for all five tiles of one color.', ring: 'result' },
    { text: 'The highest score wins.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: 1080 }, lines: [
    { text: 'A couple of tips. Count before you take: a big group can spill onto your breakage strip.', ring: 'myStrip' },
    { text: 'And watch what the computer needs. Taking a color it wants can be a good move too.', ring: 'cpuBoard' },
    { text: 'And a full column is worth seven points at the end, far more than a row.', ring: 'myMosaic' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to set some glass. Have fun!' },
  ] },
];
