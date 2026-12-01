// Wealdmark's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'wealdmark',
  title: 'Wealdmark',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#8fbf5a',
  tagline: 'Lay the land tile by tile, and stand your wardens on its lanes, towns, chapels and meadows.',
};

const LOG = ['game.turn', 'game.phase', 'game.busy', 'game.plen', 'game.cursor', 'game.ntargets', 'game.moves', 'game.cpu_moves',
  'game.score', 'game.hand', 'game.nplaced', 'game.standing', 'game.person_kinds', 'game.person_wardens', 'game.over', 'game.winners'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 11.21, at: [0.6, 6.48] },
  table: { dur: 24.6, at: [0.6, 5.55, 7.94, 12.33, 16.65] },
  turn: { dur: 22.31, at: [0.6, 3.92, 9.99, 15.94, 19.85] },
  warden: { dur: 25.22, at: [0.6, 4.72, 11.35, 16.22, 20.51] },
  cpu: { dur: 7.02, at: [0.6, 3.37] },
  look: { dur: 12.3, at: [0.6, 5.01] },
};
const fr = (s) => Math.round(s * 60);

// The plan: the person's first turn is held until frame START (the match is ready well before), then every scene runs
// on fixed frames from there, so the shots and expect entries below fall on the moments the lines describe.
const START = 300;
const P = {};
P.goal = START;
P.table = P.goal + fr(T.goal.dur);
P.turn = P.table + fr(T.table.dur);
P.warden = P.turn + fr(T.turn.dur);
P.cpu = P.warden + fr(T.warden.dur);  // the 'scene cpu' mark; the clip itself starts on 'cpu turn'
P.walk = P.turn + fr(T.turn.at[2] + 0.4); // the cursor walks to a square where the tile fits more than one way
P.turn1 = P.turn + fr(T.turn.at[3] + 1.0); // the turn button: the see-through tile turns
P.turn2 = P.turn + fr(T.turn.at[3] + 2.4);
P.offer = P.turn + fr(T.turn.at[4] + 0.3); // confirm on the square: the ways round are offered
P.lay = P.turn + fr(T.turn.at[4] + 1.8); // confirm: the tile is laid
P.hop = P.warden + fr(T.warden.at[1] + 0.8); // the cursor walks onto a place on the tile: the card below says what it is
P.stand = P.warden + fr(T.warden.at[4] + 0.6); // the warden stands
const FRAMES = 9000;

const mine = (s) => s['game.turn'] === 0 && !s['game.busy'] && !s['game.over'] && s['game.ntargets'] > 0 && s['game.plen'] === 0 && !s['game.help'];
const CELL = 1, TURN = 2, SEG = 3, HOME = 4;
const kindOf = (code) => code >> 12;
const idx = (s, code) => s['game.target_code'].indexOf(code);
const px = (s, i) => [s['game.target_px'][2 * i], s['game.target_px'][2 * i + 1]];
const ofKind = (s, k) => { const o = []; for (let i = 0; i < s['game.ntargets']; i++) if (kindOf(s['game.target_code'][i]) === k) o.push(i); return o; };

/** step until a state holds, and say at which frame */
async function when(play, pred, what, every = 2, limit = 6000) {
  const s = await play.waitFor(pred, { every, what, limit });
  return s['cw.frame'];
}
/** run to a planned frame; a plan already passed is a missed moment (the frames after it shift) */
async function at(play, f, what) {
  const now = await play.now();
  if (f < now) throw new Error(`build: ${what} planned at frame ${f}, already at ${now}`);
  await play.until(f);
}
/** a button at an exact frame */
async function pressAt(play, f, button = 'south', what = button) {
  await at(play, f - 4, what);
  await play.tap(button);
}
/** walk the cursor with the d-pad to target index i, one press at a time, toward it on the picture */
async function walkTo(play, i) {
  let s = await play.state();
  const want = s['game.target_code'][i];
  const tried = new Set();
  for (let n = 0; n < 30; n++) {
    if (s['game.cursor'] === want) return s;
    const c = idx(s, s['game.cursor']), w = idx(s, want);
    const [cx, cy] = px(s, c), [wx, wy] = px(s, w), dx = wx - cx, dy = wy - cy;
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${s['game.cursor']}:${x}`)) || order[0];
    tried.add(`${s['game.cursor']}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 9 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached ${want} (at ${s['game.cursor']})`);
}
/** one scene's steps: a failure marks the scene missed and the build carries on */
async function scene(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/** the person's turn the plain way: confirm the square the cursor offers (and its way round), then keep the wardens home
 *  or stand one on the first place offered */
async function plainTurn(play, stand) {
  await play.tap('south', { after: 6, settle: 20 });
  let s = await play.state();
  if (s['game.plen'] > 0) { await play.tap('south', { after: 6, settle: 20 }); s = await play.state(); }
  s = await play.waitFor((x) => x['game.phase'] === 2 && x['game.turn'] === 0 && !x['game.busy'], { every: 4, what: 'the warden step', limit: 600 });
  const segs = ofKind(s, SEG);
  if (stand && segs.length && s['game.hand'][0] > 2) { await walkTo(play, segs[0]); await play.tap('south', { after: 8, settle: 20 }); }
  else await play.tap('south', { after: 8, settle: 20 });
}

export const captures = {
  // One person (Alder) on one pad against a Normal computer (Briar), game seed 5, short of the setup menus. The person's
  // first turn waits on the narration: the cursor walks to a square where the drawn tile fits more than one way, the
  // turn button turns the see-through tile, confirm offers the ways round and lays it, then the cursor walks onto a place
  // on the new tile and a warden stands there. Then the computer plays, and the two play on (the person confirming what
  // the cursor offers, standing a warden every other turn) until the first lane, town or chapel is finished and scores.
  main: {
    app: 'wealdmark',
    seed: 1,
    env: { WEALDMARK_SEATS: 'p,c1', WEALDMARK_SEED: '5' },
    log: LOG,
    frames: FRAMES,
    pad: [[3074, 'down'], [3465, 'r'], [3549, 'r'], [3658, 'south'], [3748, 'south'], [4121, 'left'], [5055, 'south'], [5985, 'south'], [6014, 'south'], [6049, 'south'], [6102, 'south']],
    expect: [
      { frame: P.turn, state: { 'game.turn': 0, 'game.moves': 0, 'game.nplaced': 1, 'game.score': [0, 0, 0, 0] }, why: "Alder's first turn, one tile on the table" },
      { frame: P.offer + 30, state: { 'game.plen': 1, 'game.moves': 0, 'game.person_kinds': (v) => v[5] >= 1 }, why: 'turned by the turn button, the ways round offered, nothing laid yet' },
      { frame: P.warden + 30, state: { 'game.phase': 2, 'game.moves': 1, 'game.nplaced': 2, 'game.person_kinds': (v) => v[1] === 1 }, why: 'the turned tile is laid; the warden step' },
      { frame: P.cpu, state: { 'game.moves': (v) => v >= 2, 'game.person_kinds': (v) => v[2] === 1 }, why: 'Alder stood a warden' },
      { frame: FRAMES, state: { 'game.score': (v) => v[0] + v[1] > 0, 'game.moves': (v) => v >= 8 }, why: 'something was finished and scored' },
    ],
    shots: [P.table + 60, P.turn + 60, P.walk + 60, P.turn2 + 30, P.offer + 30, P.lay + 40, P.hop + 60, P.stand + 40, P.cpu + 150, P.cpu + 300,
      ...Array.from({ length: 9 }, (_, k) => P.cpu + 500 + 380 * k)],
    async build(play) {
      // the match is ready for Alder's first turn; it waits on the narration until the plan's start
      await scene(play, 'goal', async () => {
        await when(play, mine, "Alder's first turn", 4);
        await at(play, P.goal, 'the goal scene');
      });
      await play.mark('scene goal');
      await at(play, P.table, 'the table scene'); await play.mark('scene table');
      await at(play, P.turn, 'the turn scene'); await play.mark('scene turn');
      // the cursor walks to a square where the tile fits more than one way, the tile is turned, offered and laid
      await scene(play, 'turn', async () => {
        await at(play, P.walk, 'the walk');
        let s = await play.state();
        const cells = ofKind(s, CELL);
        const many = cells.filter((i) => s['game.target_turns'][i] > 1);
        const pick = many.find((i) => s['game.target_code'][i] !== s['game.cursor']) ?? many[0];
        if (pick === undefined) throw new Error(`no square where the tile fits more than one way (${cells.length} squares)`);
        await walkTo(play, pick);
        await play.mark('walked');
        await pressAt(play, P.turn1, 'r', 'the first turn');
        await pressAt(play, P.turn2, 'r', 'the second turn');
        await pressAt(play, P.offer, 'south', 'the ways round');
        s = await play.state();
        if (s['game.plen'] !== 1) throw new Error(`confirm did not offer the ways round (plen ${s['game.plen']})`);
        await play.mark('ways round');
        await pressAt(play, P.lay, 'south', 'the lay');
        await play.mark('laid');
      });
      // the warden step: the cursor walks onto a place on the tile, then the warden stands
      await scene(play, 'warden', async () => {
        await at(play, P.warden, 'the warden scene');
      });
      await play.mark('scene warden');
      await scene(play, 'warden steps', async () => {
        const s0 = await play.waitFor((x) => x['game.phase'] === 2 && x['game.turn'] === 0 && !x['game.busy'], { every: 4, what: 'the warden step', limit: 600 });
        await at(play, P.hop, 'the hop');
        const segs = ofKind(s0, SEG);
        if (!segs.length) throw new Error('no place on the tile to stand on');
        // a town if the tile has one is not known here: the first place offered
        await walkTo(play, segs[0]);
        await play.mark('on a place');
        await pressAt(play, P.stand, 'south', 'the warden');
        await play.mark('stood');
      });
      // the computer's turn begins as the warden scene ends (its clip starts on the 'cpu turn' mark)
      await scene(play, 'cpu', async () => {
        await play.waitFor((x) => x['game.turn'] === 1, { every: 2, what: "the computer's turn", limit: 900 });
        await play.mark('cpu turn');
        await at(play, P.cpu, 'the computer scene');
      });
      await play.mark('scene cpu');
      // play on until something is finished and scores: the person confirms what the cursor offers, a warden every other turn
      await scene(play, 'score', async () => {
        let turns = 0, first = true;
        const total = (s) => s['game.score'][0] + s['game.score'][1];
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || total(x) > 0 || x['game.over'], { every: 2, what: 'a turn or a score', limit: 3000 });
          if (total(s) > 0) { await play.mark('scored'); break; }
          await play.wait(6);
          const s2 = await play.state();
          if (!mine(s2)) continue; // the turn was passing to the computer
          if (s['cw.frame'] > FRAMES - 900) throw new Error('nothing scored in time');
          if (first) {
            // the second turn waits on the look scene: the card below says what the cursor's square is
            first = false;
            await play.mark('scene look');
            await play.wait(fr(T.look.dur - 1.0));
          }
          await plainTurn(play, turns++ % 2 === 1);
        }
        const f = await play.now();
        await play.until(f + 600);
      });
      await play.mark('end');
    },
  },
  // The same table played to the end with short waits: the person confirms what the cursor offers every few frames (the
  // square nearest the middle, its first way round) and, in the warden step, stands a warden on the first place offered
  // while three or more are at home (else keeps them home); the computer plays its own way; the last tile is laid, the
  // unfinished lanes, towns, chapels and the meadows score, and the results card shows.
  ending: {
    app: 'wealdmark',
    seed: 1,
    env: { WEALDMARK_SEATS: 'p,c1', WEALDMARK_SEED: '5', WEALDMARK_FAST: '1' },
    log: LOG,
    frames: 7200,
    pad: [[8, 'south'], [23, 'south'], [38, 'south'], [53, 'south'], [68, 'south'], [83, 'south'], [98, 'south'], [113, 'south'], [128, 'south'], [143, 'south'], [158, 'south'], [173, 'south'], [188, 'south'], [203, 'south'], [218, 'south'], [233, 'south'], [248, 'south'], [263, 'south'], [278, 'south'], [293, 'south'], [308, 'south'], [323, 'south'], [338, 'south'], [353, 'south'], [368, 'south'], [383, 'south'], [398, 'south'], [413, 'south'], [428, 'south'], [443, 'south'], [458, 'south'], [473, 'south'], [488, 'south'], [503, 'south'], [518, 'south'], [533, 'south'], [548, 'south'], [563, 'south'], [578, 'south'], [593, 'south'], [608, 'south'], [623, 'south'], [638, 'south'], [653, 'south'], [668, 'south'], [683, 'south'], [698, 'south'], [713, 'south'], [728, 'south'], [743, 'south'], [758, 'south'], [773, 'south'], [788, 'south'], [803, 'south'], [818, 'south'], [833, 'south'], [848, 'south'], [863, 'south'], [878, 'south'], [893, 'south'], [908, 'south'], [923, 'south'], [938, 'south'], [953, 'south'], [968, 'south'], [983, 'south'], [998, 'south'], [1013, 'south'], [1028, 'south'], [1043, 'south'], [1058, 'south'], [1073, 'south'], [1088, 'south'], [1103, 'south'], [1118, 'south'], [1133, 'south'], [1148, 'south'], [1163, 'south'], [1178, 'south'], [1193, 'south'], [1208, 'south'], [1223, 'south'], [1238, 'south'], [1253, 'south'], [1268, 'south'], [1283, 'south'], [1298, 'south'], [1313, 'south'], [1328, 'south'], [1343, 'south'], [1358, 'south'], [1373, 'south'], [1388, 'south'], [1403, 'south'], [1418, 'south'], [1433, 'south'], [1448, 'south'], [1463, 'south'], [1478, 'south'], [1493, 'south'], [1508, 'south'], [1523, 'south'], [1538, 'south'], [1553, 'south'], [1568, 'south'], [1583, 'south'], [1598, 'south'], [1613, 'south'], [1628, 'south'], [1643, 'south'], [1658, 'south'], [1673, 'south'], [1688, 'south'], [1703, 'south'], [1718, 'south'], [1733, 'south'], [1748, 'south'], [1763, 'south'], [1778, 'south'], [1793, 'south'], [1808, 'south'], [1823, 'south'], [1838, 'south'], [1853, 'south'], [1868, 'south'], [1883, 'south'], [1898, 'south'], [1913, 'south'], [1928, 'south'], [1943, 'south'], [1958, 'south'], [1973, 'south'], [1988, 'south'], [2003, 'south'], [2018, 'south'], [2033, 'south'], [2048, 'south'], [2063, 'south'], [2078, 'south'], [2093, 'south'], [2108, 'south'], [2123, 'south'], [2138, 'south'], [2153, 'south'], [2168, 'south'], [2183, 'south'], [2198, 'south'], [2213, 'south'], [2228, 'south'], [2243, 'south'], [2258, 'south'], [2273, 'south'], [2288, 'south'], [2303, 'south'], [2318, 'south'], [2333, 'south'], [2348, 'south'], [2363, 'south'], [2378, 'south'], [2393, 'south'], [2408, 'south'], [2423, 'south'], [2438, 'south'], [2453, 'south'], [2468, 'south'], [2483, 'south'], [2498, 'south'], [2513, 'south'], [2528, 'south'], [2543, 'south'], [2558, 'south'], [2573, 'south'], [2588, 'south'], [2603, 'south'], [2618, 'south'], [2633, 'south'], [2648, 'south'], [2663, 'south'], [2678, 'south'], [2693, 'south'], [2708, 'south'], [2723, 'south'], [2738, 'south'], [2753, 'south'], [2768, 'south'], [2783, 'south'], [2798, 'south'], [2813, 'south'], [2828, 'south'], [2843, 'south'], [2858, 'south'], [2873, 'south'], [2888, 'south'], [2903, 'south'], [2918, 'south'], [2933, 'south'], [2948, 'south'], [2963, 'south'], [2978, 'south'], [2993, 'south'], [3008, 'south'], [3023, 'south'], [3038, 'south'], [3053, 'south']],
    expect: [
      { frame: 7200, state: { 'game.over': 1, 'game.nplaced': (v) => v >= 60, 'game.winners': (v) => v > 0 }, why: 'every tile laid, the game scored and over' },
    ],
    shots: [2600, 2900, 3100, 3300, 3600, 4400],
    async build(play) {
      for (;;) {
        const f = await play.now();
        const w = await play.state();
        if (w['game.turn'] === 0 && w['game.phase'] === 2 && !w['game.busy'] && w['game.plen'] === 0 && w['game.hand'][0] >= 3) {
          const segs = ofKind(w, SEG);
          if (segs.length && w['game.cursor'] !== w['game.target_code'][segs[0]]) { try { await walkTo(play, segs[0]); } catch {} }
        }
        await play.tapAt((await play.now()) + 6, 'south', { settle: 6 });
        const s = await play.state();
        if (s['game.over']) break;
        if (f > 6600) throw new Error('build: the game did not end');
      }
      await play.mark('over');
      await play.wait(420);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame (the HUD is drawn at fixed places; the land is a 3D table whose camera eases
// out as the land grows, so the board box is the middle of the table).
export const targets = {
  plates: { box: [20, 14, 1030, 160] },        // both seats' plates across the top
  plateAlder: { box: [20, 14, 512, 160] },
  plateBriar: { box: [536, 14, 514, 160] },
  wardensAlder: { box: [244, 96, 88, 66] },    // the warden figure and the count at home on Alder's plate
  scoreAlder: { box: [434, 44, 84, 104] },
  nextTile: { box: [1622, 14, 278, 330] },     // the drawn tile and the tiles left
  tilesLeft: { box: [1650, 284, 222, 52] },
  caption: { box: [656, 180, 608, 66] },       // what just happened, in words, under the plates
  board: { box: [620, 220, 920, 700] },
  prompt: { box: [56, 998, 1808, 74] },
  tooltipTurn: { box: [218, 226, 556, 686] },  // the card on the square the cursor is on (first turn, main 3132)
  tooltipWarden: { box: [966, 404, 556, 302] }, // the card on the warden's place (main 4179)
  tooltipLook: { box: [62, 222, 560, 666] },   // the card on the chapel tile's square (main 5601)
  results: { box: [358, 644, 1204, 402] },
};

// Clips: game frames of the captures (out/tutorial/wealdmark/<capture>-built.json marks).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Together, you build one countryside, one square land tile at a time.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: P.goal }, lines: [
    { text: 'Lay tiles so their edges match, stand your wardens on what you build, and score the most points.', ring: { target: 'board', at: 0.8 } },
    { text: 'Two to four can play. Here, one person plays against the computer.', ring: 'plates' },
  ] },
  { id: 'table', clip: { capture: 'main', from: P.table }, lines: [
    { text: 'Each player has a plate across the top, with the points and the wardens still at home.', ring: [{ target: 'plateAlder', for: 3.0 }, { target: 'scoreAlder', at: 3.4, for: 1.6 }, { target: 'wardensAlder', at: 5.0 }] },
    { text: 'Everyone starts with seven wardens.', ring: 'wardensAlder' },
    { text: 'Top right is the tile you drew this turn, and how many tiles are left.', ring: [{ target: 'nextTile', for: 3.0 }, { target: 'tilesLeft', at: 3.2 }] },
    { text: 'The land starts with one tile: a small town with a lane below it.', ring: 'board' },
    { text: 'Lanes are the dirt roads, towns sit inside stone walls, chapels stand on their own, and meadows are the grass between them.', ring: 'board' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: P.turn }, lines: [
    { text: 'On your turn, you draw a tile and add it to the land.', ring: 'nextTile', caption: 'top' },
    { text: 'Every edge it touches has to match: grass to grass, lane to lane, and town wall to town wall.', ring: 'board', caption: 'top' },
    { text: 'The lit squares show where it fits. Move between them, and a see through tile shows how it would lie.', ring: [{ target: 'board', for: 3.0 }, { target: 'tooltipTurn', at: 3.2 }], caption: 'top' },
    { text: 'Where it fits more than one way, turn it to try the other ways round.', ring: 'prompt', caption: 'top' },
    { text: 'Pick the way you like, and lay it.', ring: 'prompt', caption: 'top' },
  ] },
  { id: 'warden', clip: { capture: 'main', from: P.warden, to: 5100 }, lines: [
    { text: 'Next, you may stand one of your wardens on the tile you just laid.', ring: 'wardensAlder', caption: 'top' },
    { text: 'Move onto a lane, a town, a chapel or a meadow, and a card says what it is and what it is worth.', ring: { target: 'tooltipWarden', at: 2.6 }, caption: 'top' },
    { text: 'You can only stand where nobody stands yet, counting everything it already joins.', caption: 'top' },
    { text: 'Not happy with it? Until you choose, you can still take the tile back.', ring: 'prompt', caption: 'top' },
    { text: 'Alder stands a warden there. Or pick no warden, and keep them all at home.', ring: [{ target: 'caption', at: 1.4, for: 2.6 }, { target: 'wardensAlder', at: 4.0 }], caption: 'top' },
  ] },
  // from the 'cpu turn' mark: Briar lays a tile and stands a warden on its lane; the clip holds as Alder's turn comes
  { id: 'cpu', clip: { capture: 'main', from: 5104, to: 5300 }, lines: [
    { text: 'Then the computer takes its turn the same way.', ring: 'plateBriar' },
    { text: 'The line under the plates always says what just happened.', ring: 'caption' },
  ] },
  // from the 'scene look' mark: Alder's second turn waits with the cursor on a square, its card open (a chapel tile)
  { id: 'look', clip: { capture: 'main', from: 5301 }, lines: [
    { text: 'If a tile fits nowhere at all, it is set aside, and you draw another.', ring: 'nextTile' },
    { text: 'Not sure what something is? Rest the cursor on it, and a card tells you what it is, how big it is, and who holds it.', ring: { target: 'tooltipLook', at: 2.4 } },
  ] },
  // Briar's turn after Alder's second: it lays a tile that closes a small town, stands a warden on it, and the town
  // scores 4 at once (main frame 6155) and the warden comes home
  { id: 'score', clip: { capture: 'main', from: 6075 }, lines: [
    { text: 'When a lane, a town or a chapel is finished, the points come right away, and its wardens come home to be used again.', ring: { target: 'plates', at: 1.0 } },
    { text: 'A lane is finished when both its ends stop. It gives one point a tile.' },
    { text: 'A town is finished when its wall closes all the way round. It gives two a tile, and two for each banner.' },
    { text: 'A chapel is finished when all eight tiles around it are down. It gives nine.' },
    { text: 'Whoever has the most wardens on it takes the points, and a tie shares them.', ring: 'plates' },
  ] },
  // the last tiles, then the results card: from about 300 frames before the ending capture's 'over' mark
  { id: 'ending', clip: { capture: 'ending', from: 2760 }, lines: [
    { text: 'When the last tile is laid, the game ends, and what is unfinished scores too, for less.', ring: { target: 'tilesLeft', at: 0.6, for: 2.4 } },
    { text: 'An open lane still gives one a tile, an open town one a tile and one a banner, and a chapel one, plus one for each tile around it.' },
    { text: 'Meadows score only now: three points for every closed town they touch, to whoever leads the meadow.' },
    { text: 'The most points wins.', ring: 'results' },
  ] },
  // Alder's next turn, waiting with the lit squares (the capture's last part)
  { id: 'tips', clip: { capture: 'main', from: 7400 }, lines: [
    { text: 'A few tips. Don\'t send out all your wardens at once: a warden on a big open town can sit there all game.', ring: 'wardensAlder' },
    { text: 'Small towns and short lanes finish fast, so they bring your wardens home quickly.' },
    { text: 'Join your town to a town where another player stands, and you can share the points, or with more wardens, take them.' },
    { text: 'And a meadow beside many towns can pay off big at the end.' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to build your countryside. Have fun!' },
  ] },
];
