// Larchmere's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'larchmere',
  title: 'Larchmere',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#eebd5c',
  tagline: 'Roll two dice, take hex tiles from the stalls, and build the finest estate by the lake.',
  // said right, written by speech recognition as a word with the same sound (tools/tutorial/lib/words.mjs)
  heardAs: { quay: ['key'] },
};

// The narration's timing (out/tutorial/larchmere/timing.json from tools/tutorial/tts.mjs): each scene's start and its
// lines' starts in seconds. The person's presses below are timed to it, so a change to the narration means building
// the pad schedule again.
const NARR = {"title":[0,[0.6,2.4]],"goal":[7.27,[0.6,10.56,17.73]],"table":[31.06,[0.6,8.82,14.36,18.08,26.91]],"turn":[61.76,[0.6,8.7,12.71,20.09,27.3]],"cpu":[95.49,[0.6]],"keep":[103.99,[0.6,7.65,15.5,24.01,27.95,33.31]],"barge":[144.11,[0.6,6.61,11.31]],"tiles":[161.43,[0.6,7.68]],"scoring":[176.89,[0.6,7.68]],"tips":[193.11,[0.6,5.7]],"end":[206.81,[0.6]]};
// The main capture plays under every scene from goal to tips but scoring (which shows the end of another game), so its
// game time skips that scene: G0 is the game frame the goal scene starts on
const G0 = 20;
const SKIP = NARR.tips[0] - NARR.scoring[0];
/** the game frame of a moment in the narration: a scene, one of its lines (-1: the scene's start), seconds after it */
export function frameOf(scene, line = -1, sec = 0) {
  const [start, lines] = NARR[scene];
  let t = start + (line >= 0 ? lines[line] : 0) + sec - NARR.goal[0];
  if (start >= NARR.tips[0]) t -= SKIP;
  return G0 + Math.round(t * 60);
}

const LOG = ['game.season', 'game.round', 'game.turn', 'game.phase', 'game.mode', 'game.die', 'game.dice', 'game.store', 'game.score',
  'game.quays', 'game.help', 'game.busy', 'game.moves', 'game.over'];
// target_code (src/main.c): a move type * 10000 + a * 1000 + b * 100 + c; a die 90000 + die; a stored tile 91000 + slot;
// put back 92000. Move types (src/rules.h): take 0, build 1, sell 2, hire 3, buy 4, quay 5, leave 6, end turn 7.
const DIE = (d) => 90000 + d, STORE = (k) => 91000 + k;
const TAKE = (die, stall, slot) => die * 1000 + (stall - 1) * 100 + slot;
const BUILD = (die, slot, space) => 10000 + die * 1000 + slot * 100 + space;
const SELL = (die, number) => 20000 + die * 1000 + (number - 1) * 100;
const HIRE = (die) => 30000 + die * 1000;
const BUY = (slot) => 40000 + slot * 100;
const QUAY = (stall) => 50000 + (stall - 1) * 100;

export const captures = {
  // A person (Aldith) on one pad against a Normal computer (Bram), match seed 1: the person's first three turns, each
  // choice made while the narration explains it, then a fourth turn spent pointing at tiles while their panels show
  // what they do.
  main: {
    app: 'larchmere',
    seed: 1,
    env: { LARCHMERE_SEATS: 'p,c1', LARCHMERE_SEED: '1' },
    log: LOG,
    frames: 11019,
    // the person's presses (scenario.mjs build larchmere, from build() below)
    pad: [[3118, 'north'], [3238, 'north'], [3543, 'right'], [3627, 'left'], [3859, 'south'], [3909, 'down'], [3928, 'right'], [4148, 'south'], [4543, 'south'], [4617, 'left'], [4636, 'left'], [4723, 'south'], [5001, 'down'], [5109, 'up'], [5239, 'south'], [6318, 'south'], [6329, 'down'], [6438, 'south'], [6522, 'south'], [6533, 'left'], [6552, 'left'], [6594, 'south'], [6759, 'south'], [7524, 'south'], [7535, 'down'], [7554, 'down'], [7573, 'left'], [7592, 'left'], [7656, 'south'], [8056, 'south'], [8107, 'right'], [8290, 'south'], [8301, 'left'], [8320, 'left'], [8339, 'left'], [8362, 'south'], [8434, 'south'], [8473, 'down'], [8542, 'south'], [8699, 'south'], [8710, 'left'], [8807, 'south'], [9324, 'south'], [9380, 'right'], [9744, 'left'], [9900, 'down'], [10068, 'up'], [10245, 'south'], [10323, 'south'], [10334, 'down'], [10353, 'left'], [10372, 'down'], [10569, 'south']],
    expect: [
      { frame: 4167, state: { 'game.store': [8, -1, -1], 'game.moves': 1 }, why: 'the 4 took the Moot Hall from stall 4' },
      { frame: 5665, state: { 'game.round': 1, 'game.dice': [3, 6, 0], 'game.moves': 7 }, why: 'the Moot Hall built, the computer played, turn 2 rolled 3 and 6' },
      { frame: 6778, state: { 'game.score': [14, 1, 0, 0], 'game.dice': [0, 0, 7] }, why: 'the keep filled its region (+13) and gave the free die' },
      { frame: 7675, state: { 'game.score': [18, 1, 0, 0] }, why: 'the free die sold the crate of 5s' },
      { frame: 8105, state: { 'game.round': 2, 'game.store': [21, -1, -1] }, why: 'two silver bought the barge' },
      { frame: 8560, state: { 'game.quays': 1, 'game.score': [17, 1, 0, 0] }, why: 'the barge brought the crates of quay 4' },
      { frame: 9286, state: { 'game.round': 3, 'game.score': [18, 30, 0, 0], 'game.moves': 19 }, why: 'the 1 hired two farmhands; turn 4' },
      { frame: 10260, state: { 'game.store': [15, -1, -1] }, why: 'the 1 took the flock' },
      { frame: 11019, state: { 'game.score': [24, 30, 0, 0], 'game.moves': 21 }, why: 'the 4 sold the two crates of 4s' },
    ],
    // just after a change on the table (the card, a move): the frames capture.mjs --check compares with the video
    shots: [3135, 4163, 6774, 7671, 8558, 10260, 10584],
    // the pieces the narration names, boxed by the cart's `screen watch` (capture.mjs): the node that holds each piece,
    // found by tools/tutorial/nodes.mjs on this schedule (a numbered node is a slot: Stall14 is stall 4's second place,
    // Flyer the tile in flight, Stored the first place of the person's store, Tile<n> one estate space)
    watch: [
      { at: 8, nodes: {
        w1KeepStart: 'Tile153', w1Die: 'Die', w1Die2: 'Die2', w1MootStall: 'Stall14', w1Flyer: 'Flyer', w1Stored: 'Stored',
        w1MootTile: 'Tile152', w1KeepStall: 'Stall9', w1KeepTile: 'Tile146', w1FreeDie: 'FreeDie', w1Crate5: 'Crate171',
        w1BargeMarket: 'Market', w1Quay4: 'Crate16' } },
      { at: 8200, nodes: {
        w2Die: 'Die', w2Die2: 'Die2', w2Flyer: 'Flyer', w2Stored: 'Stored', w2BargeTile: 'Tile145', w2Quay4: 'Crate16',
        w2Quay4b: 'Crate17', w2Cellar4: 'Crate166', w2Cellar4b: 'Crate167', w2Quarry: 'Stall', w2Flock: 'Stall2',
        w2Workshop: 'Stall10', w2KeepTile: 'Tile146' } },
    ],
    async build(play) {
      const st = async () => {
        const s = await play.state(), o = { frame: s['cw.frame'] };
        for (const [k, v] of Object.entries(s)) if (k.startsWith('game.')) o[k.slice(5)] = v;
        o.codes = o.target_code.slice(0, o.ntargets);
        return o;
      };
      const ready = (s) => s.turn === 0 && !s.busy && !s.help && !s.over && s.ntargets > 0;
      const late = [];
      // run to frame f (a moment of the narration); a moment already past is logged as late
      const at = async (f, what) => {
        const now = await play.now();
        if (now > f) { late.push({ what, want: f, got: now }); console.log(`  late: ${what} wanted at ${f}, now ${now}`); }
        else await play.until(f);
      };
      const press = (b, settle = 4) => play.tap(b, { after: 2, settle });
      const waitReady = (what) => play.waitFor((x) => { const s = { turn: x['game.turn'], busy: x['game.busy'], help: x['game.help'], over: x['game.over'], ntargets: x['game.ntargets'] }; return ready(s); }, { every: 2, what });
      // glide the cursor to the choice with this code, a hop every `gap` frames, the way a person reads the table
      const glide = async (code, gap = 16) => {
        let s = await st();
        const want = s.codes.indexOf(code);
        if (want < 0) throw new Error(`build: no choice ${code} on the table (frame ${s.frame}: ${s.codes.join(',')})`);
        for (let n = 0; s.cursor !== want; n++) {
          if (n >= 20) throw new Error(`build: the cursor never reached choice ${code}`);
          const cx = s.target_px[2 * s.cursor], cy = s.target_px[2 * s.cursor + 1], tx = s.target_px[2 * want], ty = s.target_px[2 * want + 1];
          const dx = tx - cx, dy = ty - cy;
          let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
          if (n >= 12) dir = ['right', 'down', 'left', 'up'][n % 4];
          await press(dir, gap - 2);
          s = await st();
        }
      };
      // choose the choice with this code at frame f (the cursor glides there first), then wait for the table
      const choose = async (code, f, what) => {
        await glide(code);
        await at(f - 2, what);
        await press('south', 6);
        await play.mark(what);
      };
      const shot = async (name) => { if (play.h.shot) await play.h.shot(`${process.cwd()}/out/tutorial/larchmere/main-shots/build-${name}.png`); };

      await waitReady('the first turn');
      // table: the how-to-play card, opened and closed on its line
      await at(frameOf('table', 4, 0.9), 'open the card'); await press('north');
      await shot('card');
      await at(frameOf('table', 4, 2.9), 'close the card'); await press('north');
      // turn 1 (dice 4 and 2): the dice, the 4 takes the Moot Hall from stall 4, the 2 builds it beside the keep
      await at(frameOf('turn', 0, 3.6), 'hop to the 2'); await press('right');
      await at(frameOf('turn', 0, 5.0), 'hop to the 4'); await press('left');
      await choose(DIE(0), frameOf('turn', 1, 0.8), 'the 4');
      await waitReady('the choices of the 4');
      // the cursor glides to stall 4 while the line says what a four takes, and is on the workshop before the next line
      await at(frameOf('turn', 1, 1.6), 'glide to stall 4');
      await glide(TAKE(0, 4, 1));
      await play.mark('on stall 4');
      await shot('take');
      await choose(TAKE(0, 4, 1), frameOf('turn', 2, 1.6), 'take the Moot Hall');
      await waitReady('the 2');
      await choose(DIE(1), frameOf('turn', 3, 0.8), 'the 2');
      await waitReady('the choices of the 2');
      await at(frameOf('turn', 3, 2.0), 'glide to the store');
      await choose(STORE(0), frameOf('turn', 3, 3.8), 'the Moot Hall in the store');
      await waitReady('the spaces');
      await shot('spaces');
      await at(frameOf('turn', 4, 1.2), 'hop over the spaces');
      await glide(BUILD(1, 0, 24));
      await at(frameOf('turn', 4, 3.0), 'back to the space beside the keep');
      await choose(BUILD(1, 0, 16), frameOf('turn', 4, 5.2), 'build the Moot Hall');
      // the computer's turns, then turn 2 (dice 3 and 6): a keep from stall 3, a farmhand turns the 6 to a 5, the keep
      // fills its region; the free die sells the crate of 5s, two silver buy a barge
      await waitReady('turn 2');
      await play.mark('turn 2');
      await choose(DIE(0), frameOf('keep', 1, 0.6), 'the 3');
      await waitReady('the choices of the 3');
      await choose(TAKE(0, 3, 0), frameOf('keep', 1, 2.6), 'take the keep');
      await waitReady('the 6');
      await choose(DIE(1), frameOf('keep', 1, 4.0), 'the 6');
      await waitReady('the choices of the 6');
      await choose(STORE(0), frameOf('keep', 1, 5.2), 'the keep in the store');
      await waitReady('the space');
      await shot('keep-space');
      await choose(BUILD(1, 0, 10), frameOf('keep', 2, 0.1), 'build the keep');
      await waitReady('the free die');
      await shot('free-die');
      await choose(DIE(2), frameOf('keep', 4, 0.4), 'the free die');
      await waitReady('the choices of the free die');
      await choose(SELL(2, 5), frameOf('keep', 4, 2.6), 'sell the 5s');
      await waitReady('the market');
      await shot('market');
      await choose(BUY(0), frameOf('keep', 5, 3.9), 'buy the barge');
      // turn 3 (dice 1 and 3): the barge on the lake space showing 3, the crates at quay 4; the 1 hires two farmhands
      await waitReady('turn 3');
      await play.mark('turn 3');
      await choose(DIE(1), frameOf('barge', 0, 0.4), 'the 3');
      await waitReady('the choices of the 3');
      await choose(STORE(0), frameOf('barge', 0, 1.6), 'the barge in the store');
      await waitReady('the lake spaces');
      await choose(BUILD(1, 0, 9), frameOf('barge', 0, 2.8), 'build the barge');
      await waitReady('the quays');
      await shot('quays');
      await choose(QUAY(4), frameOf('barge', 0, 4.6), 'the crates at quay 4');
      await waitReady('the 1');
      await choose(DIE(0), frameOf('barge', 1, 1.2), 'the 1');
      await waitReady('the choices of the 1');
      await choose(HIRE(0), frameOf('barge', 1, 3.0), 'hire');
      // turn 4: the computer first, then the person reads tiles' panels
      await waitReady('turn 4');
      await play.mark('turn 4');
      await shot('turn4');
      // tiles: the 1, then the panels of a flock, a quarry and a workshop; the flock goes into the store
      await choose(DIE(0), frameOf('tiles', 0, 0.3), 'the 1');
      await waitReady('the choices of the 1');
      await at(frameOf('tiles', 0, 1.2), 'glide to the flock'); await glide(TAKE(0, 1, 1));
      await shot('flock');
      await at(frameOf('tiles', 1, 0.2), 'glide to the quarry'); await glide(TAKE(0, 1, 0));
      await shot('quarry');
      await at(frameOf('tiles', 1, 2.8), 'glide to the workshop'); await glide(TAKE(0, 3, 1));
      await shot('workshop');
      await at(frameOf('tiles', 1, 5.6), 'glide back to the flock');
      await choose(TAKE(0, 1, 1), frameOf('tips', 0, 0.2), 'take the flock');
      await waitReady('the 4');
      // tips: the 4 sells the two crates the barge brought
      await choose(DIE(1), frameOf('tips', 0, 1.5), 'the 4');
      await waitReady('the choices of the 4');
      await choose(SELL(1, 4), frameOf('tips', 1, 0.5), 'sell the 4s');
      await waitReady('turn 5');
      await shot('tips');
      await at(frameOf('tips', 1, 8), 'the end');
      await play.mark('end');
      console.log(`late presses: ${late.length}`);
    },
  },
  // The end of a game (the newcomer gate's run, tests/larchmere-gates.json): a test player on pad 1 who follows only
  // what the screen shows, against a Normal computer, with short waits, to the results. CONTROL: the same player lost
  // (it hops but never chooses), whose game never ends.
  ending: {
    app: 'larchmere',
    seed: 1,
    env: { LARCHMERE_SEATS: 'p,c1', LARCHMERE_NEWCOMER: '1', LARCHMERE_FAST: '1', LARCHMERE_SEED: '5' },
    controlEnv: { LARCHMERE_NEWCOMER: 'lost' },
    log: ['game.season', 'game.round', 'game.over', 'game.score', 'game.matches_done'],
    frames: 3400,
    pad: [],
    expect: [{ frame: 3400, state: { 'game.over': 1, 'game.matches_done': 1 }, why: 'the game ends, with the results up' }],
    shots: [2900, 3000, 3100, 3200, 3300, 3400],
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts and the HUD stay put. The
// pieces are tracked (the capture's watch): union is the box around several, first the first of a list that is on
// the picture (one tile as it moves from a stall, through the air, into the store and onto the estate)
export const targets = {
  keepStart: { track: 'w1KeepStart' },
  dicePair: { union: ['w1Die', 'w1Die2', 'w2Die', 'w2Die2'] },
  quayCrate: { union: ['w1Quay4'], box: [961, 434, 64, 64] },
  mootHall: { first: ['w1MootStall', 'w1Flyer', 'w1Stored'] },
  keepPiece: { first: ['w1KeepStall', 'w1Flyer', 'w1Stored', 'w1KeepTile'] },
  keepBuilt: { union: ['w1KeepTile', 'w2KeepTile'] },
  freeDiePiece: { track: 'w1FreeDie' },
  crate5: { track: 'w1Crate5' },
  bargePiece: { first: ['w1BargeMarket', 'w1Flyer', 'w1Stored'] },
  bargeBuild: { first: ['w2Stored', 'w2Flyer', 'w2BargeTile'] },
  quayCrates: { union: ['w2Quay4', 'w2Quay4b', 'w2Cellar4', 'w2Cellar4b'] },
  flock: { track: 'w2Flock' },
  quarry: { track: 'w2Quarry' },
  workshop: { track: 'w2Workshop' },
  estate: { box: [80, 318, 626, 356] },          // Aldith's estate
  stalls: { box: [740, 195, 442, 492] },        // the six numbered stalls
  market: { box: [745, 700, 432, 128] },
  panel: { box: [398, 264, 300, 54] },            // Aldith's points, farmhands and silver
  store: { box: [68, 678, 174, 94] },
  cellar: { box: [328, 682, 364, 88] },
  helpCard: { box: [290, 72, 1342, 940] },
  spaces: { box: [362, 448, 210, 140] },        // the spaces the Moot Hall can go
  // the game's panel about the choice under the cursor: in the corner across from the cursor (src/view.c draw_info)
  // the look-closer card the game shows beside the cursor, where each line's tile is explained (it stands still while
  // the cursor rests on one place)
  tipMootRight: { box: [456, 522, 544, 462] },  // the Moot Hall's card while the cursor is on the space to the right
  tipMootLeft: { box: [218, 562, 534, 430] },   // and on the space to the left
  tipCattle: { box: [970, 12, 534, 428] },      // the cattle in stall 1
  tipQuarry: { box: [900, 12, 558, 398] },      // the quarry in stall 1
  farmhands: { box: [528, 268, 72, 50] },
  seasonLine: { box: [676, 28, 568, 44] },      // the season, the round, and what filling a region adds now
  results: { box: [362, 220, 1198, 642] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Larchmere.', say: 'Welcome to Larch-meer.' },
    { text: 'Each player builds their own estate by the lake, one hex tile at a time.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: frameOf('goal') }, lines: [
    { text: 'The game lasts five seasons, and each season has five rounds. Each round, every player takes one turn, and the player with the most points at the end wins.' },
    { text: 'Here is your estate. Every space has a color, which says what kind of tile goes there, and a number from one to six.', ring: 'estate' },
    { text: 'You start with a keep in the middle. Every tile you add must touch a tile already on your estate.', ring: 'keepStart' },
  ] },
  { id: 'table', clip: { capture: 'main', from: frameOf('table') }, lines: [
    { text: 'In the center are six numbered stalls, with tiles to take. At the start of each season, the stalls and the market fill with new tiles.', ring: 'stalls' },
    { text: 'The brown square at each stall is a quay. Every round, a crate of goods lands on one of them.', ring: 'quayCrate' },
    { caption: 'bottom-right', text: 'Below the stalls is the market, and below that are the dice.', ring: [{ target: 'market', for: 1.8 }, { target: 'dicePair', at: 1.6 }] },
    { caption: 'bottom-right', text: 'Your panel shows your points, your farmhands, and your silver. Under your estate are your store, for tiles you take, and your cellar, for your crates.',
      ring: [{ target: 'panel', for: 3.6 }, { target: 'store', at: 4.2, for: 2.0 }, { target: 'cellar', at: 6.2 }] },
    { text: 'And the how to play card is always one press away.', ring: { target: 'helpCard', at: 1.0 } },
  ] },
  { id: 'turn', clip: { capture: 'main', from: frameOf('turn') }, lines: [
    { caption: 'bottom-right', text: 'On your turn, you roll two dice. Use each die for one action: take a tile, build a tile, sell crates, or hire farmhands.', ring: 'dicePair' },
    { caption: 'bottom-right', text: 'We pick the four. A four takes a tile from stall four.', hold: 0.4 },
    { caption: 'bottom-right', text: 'So we take this workshop. It goes into our store, which holds three tiles. Take a fourth, and the oldest one goes back.',
      ring: [{ target: 'mootHall', at: 0.1, for: 3.8 }, { target: 'store', at: 3.6 }] },
    { caption: 'top-left', text: 'Next, the two. A tile is built on an empty space of its color that shows the die\'s number, touching your estate.', ring: { target: 'spaces', at: 4.0 } },
    { caption: 'top-left', text: 'The highlighted spaces show where it can go, and the panel tells you what a tile does before you choose.', ring: [{ target: 'spaces', for: 2.6 }, { target: 'tipMootRight', at: 1.6, for: 1.5 }, { target: 'tipMootLeft', at: 3.7 }] },
  ] },
  { id: 'cpu', minDur: 8.5, clip: { capture: 'main', from: frameOf('cpu') }, lines: [
    { text: 'Now the computer takes its turns. In the second round, it goes first.' },
  ] },
  { id: 'keep', clip: { capture: 'main', from: frameOf('keep') }, lines: [
    { caption: 'bottom-right', text: 'Farmhands bend the dice. Each farmhand turns a die up or down by one, and a six can turn into a one.', ring: 'farmhands' },
    { caption: 'top-left', text: 'We take a keep from stall three with our three. Then one farmhand turns our six into a five, so we can build the keep right here.', ring: { target: 'keepPiece', at: 0.2 } },
    { caption: 'bottom-left', text: 'That fills a whole region. A region scores for its size, plus a season bonus that shrinks every season. That is thirteen points.', ring: [{ target: 'keepPiece', for: 2.6 }, { target: 'seasonLine', at: 3.0, for: 2.6 }, { target: 'panel', at: 5.8 }] },
    { caption: 'top-right', text: 'A new keep also gives a free die, set to any number we like.', ring: 'freeDiePiece' },
    { caption: 'bottom-left', text: 'We use it to sell our crate numbered five. Selling scores points and pays one silver.', ring: 'crate5' },
    { caption: 'top-left', text: 'Once a turn, you can spend two silver on a tile from the market, without using a die. We buy a barge.', ring: [{ target: 'market', for: 3.4 }, { target: 'bargePiece', at: 3.4 }] },
  ] },
  { id: 'barge', clip: { capture: 'main', from: frameOf('barge') }, lines: [
    { caption: 'top-left', text: 'A barge goes on a lake space. When you build it, it brings home every crate waiting at one quay.', ring: [{ target: 'bargeBuild', at: 0.2, for: 3.6 }, { target: 'quayCrates', at: 3.6 }] },
    { caption: 'top-left', text: 'With our last die, we hire two farmhands. Hiring works with any number.', ring: { target: 'farmhands', at: 2.6 } },
    { text: 'Each round, a new crate of goods lands on a quay, so keep an eye on them for your next barge.', ring: 'stalls' },
  ] },
  { id: 'tiles', clip: { capture: 'main', from: frameOf('tiles') }, lines: [
    { caption: 'bottom-left', text: 'Every tile does something when you build it. A flock scores its animals, plus the same animals already in that pasture.', ring: [{ target: 'flock', at: 1.4 }, { target: 'tipCattle', at: 1.4 }] },
    { caption: 'bottom-left', text: 'A quarry pays a silver each season. Each workshop has its own power, and scrolls score extra at the end of the game.', ring: [{ target: 'quarry', at: 0.3, for: 2.6 }, { target: 'workshop', at: 3.0 }, { target: 'tipQuarry', at: 0.3 }] },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: 2700 }, lines: [
    { text: 'Besides regions, the first player to fill every space of one color scores six more, and the second scores three.' },
    { text: 'At the end, each silver is worth a point, and so is every two farmhands and every two unsold crates. The most points wins.', ring: { target: 'results', at: 2.6 } },
  ] },
  { id: 'tips', clip: { capture: 'main', from: frameOf('tips') }, lines: [
    { caption: 'top-left', text: 'A few tips. Keeps are strong, because a free die is a whole extra action.', ring: { target: 'keepBuilt', at: 1.0 } },
    { caption: 'bottom-left', text: 'Fill small regions early, while the season bonus is big. And keep a farmhand or two, so the dice never leave you stuck.', ring: { target: 'farmhands', at: 3.6 } },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to build your estate. Have fun!' },
  ] },
];
