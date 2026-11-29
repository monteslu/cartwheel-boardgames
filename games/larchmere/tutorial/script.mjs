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
const NARR = {"title":[0,[0.6,2.4]],"goal":[7.27,[0.6,10.56,17.73]],"table":[31.06,[0.6,8.82,14.36,18.08,26.91]],"turn":[61.76,[0.6,8.7,19.61,26.82]],"cpu":[95.01,[0.6]],"keep":[103.51,[0.6,7.65,15.5,24.01,27.95,33.31]],"barge":[143.63,[0.6,6.61,11.31]],"tiles":[160.95,[0.6,7.68]],"scoring":[176.41,[0.6,7.68]],"tips":[192.63,[0.6,5.7]],"end":[206.33,[0.6]]};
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
    frames: 10990,
    // the person's presses (scenario.mjs build larchmere, from build() below)
    pad: [[3118,"north"], [3238,"north"], [3543,"right"], [3627,"left"], [3859,"south"], [3933,"down"], [3952,"right"], [4135,"south"], [4514,"south"], [4588,"left"], [4607,"left"], [4694,"south"], [4973,"down"], [5081,"up"], [5211,"south"], [6289,"south"], [6300,"down"], [6409,"south"], [6493,"south"], [6504,"left"], [6523,"left"], [6565,"south"], [6730,"south"], [7495,"south"], [7506,"down"], [7525,"down"], [7544,"left"], [7563,"left"], [7627,"south"], [8027,"south"], [8078,"right"], [8262,"south"], [8273,"left"], [8292,"left"], [8311,"left"], [8334,"south"], [8406,"south"], [8445,"down"], [8514,"south"], [8670,"south"], [8681,"left"], [8778,"south"], [9295,"south"], [9351,"right"], [9716,"left"], [9872,"down"], [10040,"up"], [10216,"south"], [10294,"south"], [10305,"down"], [10324,"left"], [10343,"down"], [10540,"south"]],
    expect: [
      { frame: 4154, state: { 'game.store': [8, -1, -1], 'game.moves': 1 }, why: 'the 4 took the Moot Hall from stall 4' },
      { frame: 5636, state: { 'game.round': 1, 'game.dice': [3, 6, 0], 'game.moves': 7 }, why: 'the Moot Hall built, the computer played, turn 2 rolled 3 and 6' },
      { frame: 6749, state: { 'game.score': [14, 1, 0, 0], 'game.dice': [0, 0, 7] }, why: 'the keep filled its region (+13) and gave the free die' },
      { frame: 7646, state: { 'game.score': [18, 1, 0, 0] }, why: 'the free die sold the crate of 5s' },
      { frame: 8076, state: { 'game.round': 2, 'game.store': [21, -1, -1] }, why: 'two silver bought the barge' },
      { frame: 8531, state: { 'game.quays': 1, 'game.score': [17, 1, 0, 0] }, why: 'the barge brought the crates of quay 4' },
      { frame: 9257, state: { 'game.round': 3, 'game.score': [18, 30, 0, 0], 'game.moves': 19 }, why: 'the 1 hired two farmhands; turn 4' },
      { frame: 10231, state: { 'game.store': [15, -1, -1] }, why: 'the 1 took the flock' },
      { frame: 10990, state: { 'game.score': [24, 30, 0, 0], 'game.moves': 21 }, why: 'the 4 sold the two crates of 4s' },
    ],
    // just after a change on the table (the card, a move): the frames capture.mjs --check compares with the video
    shots: [3135, 4150, 6745, 7642, 8529, 10231, 10555],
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
      await at(frameOf('turn', 1, 2.0), 'glide to stall 4');
      await glide(TAKE(0, 4, 1));
      await shot('take');
      await choose(TAKE(0, 4, 1), frameOf('turn', 1, 5.4), 'take the Moot Hall');
      await waitReady('the 2');
      await choose(DIE(1), frameOf('turn', 2, 0.8), 'the 2');
      await waitReady('the choices of the 2');
      await at(frameOf('turn', 2, 2.0), 'glide to the store');
      await choose(STORE(0), frameOf('turn', 2, 3.8), 'the Moot Hall in the store');
      await waitReady('the spaces');
      await shot('spaces');
      await at(frameOf('turn', 3, 1.2), 'hop over the spaces');
      await glide(BUILD(1, 0, 24));
      await at(frameOf('turn', 3, 3.0), 'back to the space beside the keep');
      await choose(BUILD(1, 0, 16), frameOf('turn', 3, 5.2), 'build the Moot Hall');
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

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts stay put
export const targets = {
  estate: { box: [165, 345, 548, 300] },        // Aldith's estate
  startKeep: { box: [426, 451, 84, 84] },       // the keep every estate starts with
  stalls: { box: [740, 195, 442, 492] },        // the six numbered stalls
  quay4: { box: [961, 434, 64, 64] },           // stall 4's quay, a crate waiting
  market: { box: [745, 700, 432, 128] },
  dice: { box: [757, 850, 410, 122] },
  panel: { box: [415, 296, 300, 56] },          // Aldith's points, farmhands and silver
  store: { box: [160, 652, 222, 80] },
  cellar: { box: [388, 652, 306, 80] },
  helpCard: { box: [290, 72, 1342, 940] },
  stall4: { box: [964, 360, 212, 152] },
  spaces: { box: [362, 448, 210, 140] },        // the spaces the Moot Hall can go
  infoLowRight: { box: [930, 778, 962, 210] },  // the panel about the choice, low right
  farmhands: { box: [550, 290, 74, 66] },
  keepSpace: { box: [461, 396, 86, 86] },       // the space showing 5 above the keep
  seasonLine: { box: [676, 28, 568, 44] },      // the season, the round, and what filling a region adds now
  freeDie: { box: [938, 862, 84, 84] },
  cellar5: { box: [574, 654, 74, 74] },
  lakeSpace: { box: [397, 396, 86, 86] },       // the lake space showing 3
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
    { text: 'You start with a keep in the middle. Every tile you add must touch a tile already on your estate.', ring: 'startKeep' },
  ] },
  { id: 'table', clip: { capture: 'main', from: frameOf('table') }, lines: [
    { text: 'In the center are six numbered stalls, with tiles to take. At the start of each season, the stalls and the market fill with new tiles.', ring: 'stalls' },
    { text: 'The brown square at each stall is a quay. Every round, a crate of goods lands on one of them.', ring: 'quay4' },
    { text: 'Below the stalls is the market, and below that are the dice.', ring: ['market', { target: 'dice', at: 1.6 }] },
    { text: 'Your panel shows your points, your farmhands, and your silver. Under your estate are your store, for tiles you take, and your cellar, for your crates.',
      ring: [{ target: 'panel', for: 3.6 }, { target: 'store', at: 4.2, for: 2.0 }, { target: 'cellar', at: 6.2 }] },
    { text: 'And the how to play card is always one press away.', ring: { target: 'helpCard', at: 1.0 } },
  ] },
  { id: 'turn', clip: { capture: 'main', from: frameOf('turn') }, lines: [
    { text: 'On your turn, you roll two dice. Use each die for one action: take a tile, build a tile, sell crates, or hire farmhands.', ring: 'dice', caption: 'top' },
    { text: 'We pick the four. A four takes a tile from stall four, so we take this workshop. It goes into our store, which holds three tiles. Take a fourth, and the oldest one goes back.',
      caption: 'top', ring: [{ target: 'stall4', at: 1.0, for: 4.6 }, { target: 'store', at: 6.0 }] },
    { text: 'Next, the two. A tile is built on an empty space of its color that shows the die\'s number, touching your estate.', caption: 'top', ring: { target: 'spaces', at: 4.0 } },
    { text: 'The highlighted spaces show where it can go, and the panel tells you what a tile does before you choose.', caption: 'top', ring: [{ target: 'spaces', for: 2.6 }, { target: 'infoLowRight', at: 2.8 }] },
  ] },
  { id: 'cpu', minDur: 8.5, clip: { capture: 'main', from: frameOf('cpu') }, lines: [
    { text: 'Now the computer takes its turns. In the second round, it goes first.', caption: 'top' },
  ] },
  { id: 'keep', clip: { capture: 'main', from: frameOf('keep') }, lines: [
    { text: 'Farmhands bend the dice. Each farmhand turns a die up or down by one, and a six can turn into a one.', ring: 'farmhands' },
    { text: 'We take a keep from stall three with our three. Then one farmhand turns our six into a five, so we can build the keep right here.', caption: 'top', ring: { target: 'keepSpace', at: 5.6 } },
    { text: 'That fills a whole region. A region scores for its size, plus a season bonus that shrinks every season. That is thirteen points.', ring: [{ target: 'keepSpace', for: 2.6 }, { target: 'seasonLine', at: 3.0, for: 2.6 }, { target: 'panel', at: 5.8 }] },
    { text: 'A new keep also gives a free die, set to any number we like.', ring: 'freeDie' },
    { text: 'We use it to sell our crate numbered five. Selling scores points and pays one silver.', ring: 'cellar5' },
    { text: 'Once a turn, you can spend two silver on a tile from the market, without using a die. We buy a barge.', ring: 'market' },
  ] },
  { id: 'barge', clip: { capture: 'main', from: frameOf('barge') }, lines: [
    { text: 'A barge goes on a lake space. When you build it, it brings home every crate waiting at one quay.', caption: 'top', ring: [{ target: 'lakeSpace', at: 1.0, for: 2.4 }, { target: 'quay4', at: 3.6 }] },
    { text: 'With our last die, we hire two farmhands. Hiring works with any number.', caption: 'top', ring: { target: 'farmhands', at: 2.6 } },
    { text: 'Each round, a new crate of goods lands on a quay, so keep an eye on them for your next barge.', ring: 'stalls' },
  ] },
  { id: 'tiles', clip: { capture: 'main', from: frameOf('tiles') }, lines: [
    { text: 'Every tile does something when you build it. A flock scores its animals, plus the same animals already in that pasture.', caption: 'top', ring: { target: 'infoLowRight', at: 1.4 } },
    { text: 'A quarry pays a silver each season. Each workshop has its own power, and scrolls score extra at the end of the game.', caption: 'top', ring: { target: 'infoLowRight', at: 0.3 } },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: 2560 }, lines: [
    { text: 'Besides regions, the first player to fill every space of one color scores six more, and the second scores three.' },
    { text: 'At the end, each silver is worth a point, and so is every two farmhands and every two unsold crates. The most points wins.', ring: { target: 'results', at: 0.6 } },
  ] },
  { id: 'tips', clip: { capture: 'main', from: frameOf('tips') }, lines: [
    { text: 'A few tips. Keeps are strong, because a free die is a whole extra action.' },
    { text: 'Fill small regions early, while the season bonus is big. And keep a farmhand or two, so the dice never leave you stuck.' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to build your estate. Have fun!' },
  ] },
];
