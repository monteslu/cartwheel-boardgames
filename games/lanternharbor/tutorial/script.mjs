// Lantern Harbor's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'lanternharbor',
  title: 'Lantern Harbor',
  cover: 'art/cover.jpg',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f9b852',
  gameVolume: 1.1, gameDucked: 0.35, // the game's sounds are short, sparse clicks and chimes: lifted so each one is heard under the voice (still 10 dB ducked)
  tagline: 'Take a job each round, grow a guild town, and ship its goods to light the harbor.',
};

const LOG = ['game.round', 'game.phase', 'game.turn', 'game.mode', 'game.busy', 'game.help', 'game.ntargets', 'game.cursor', 'game.score',
  'game.moves', 'game.cpu_moves', 'game.over', 'game.state_hash'];
const mine = (s) => s['game.ntargets'] > 0 && s['game.turn'] === 0 && !s['game.busy'] && !s['game.over'] && !s['game.help'];

// Each clip scene's lines: when each line ends, in seconds from the scene's start, and the scene's length
// (timing.json from tools/tutorial/tts.mjs). The person's presses are timed to the narration with these, so a change
// to the narration means building the pad schedule again.
const NARR = {
  title: { dur: 10.56, ends: [2.21, 9.76] },
  table: { dur: 18.65, ends: [6.5, 8.82, 13.79, 17.85] },
  turn: { dur: 17.03, ends: [6.38, 11.76, 16.23] },
  surveyor: { dur: 11.67, ends: [8.58, 10.87] },
  ferryman: { dur: 13.03, ends: [5.8, 12.23] },
  mason: { dur: 16.89, ends: [6.46, 12.3, 16.09] },
  round2: { dur: 12.74, ends: [2.74, 7.12, 11.94] },
  diver: { dur: 5.54, ends: [4.74] },
  coins: { dur: 7.29, ends: [6.49] },
  artisan: { dur: 12.68, ends: [8.45, 11.88] },
  skipper: { dur: 19.54, ends: [7.2, 11.15, 18.74] },
  coin: { dur: 4.82, ends: [4.02] },
  merchant: { dur: 14.86, ends: [3.85, 8.25, 14.06] },
  ending: { dur: 9.01, ends: [8.21] },
  scoring: { dur: 10.24, ends: [7.35, 9.44] },
  tips: { dur: 13.06, ends: [4.96, 7.97, 12.26] },
  end: { dur: 3.96, ends: [3.16] },
};
const end = (id, line) => NARR[id].ends[line];

// The match: Ilse (the person) against a Normal computer, round one to the start of round five
const MAIN = {
  app: 'lanternharbor',
  seed: 1,
  env: { LANTERNHARBOR_SEATS: 'p,c1', LANTERNHARBOR_SEED: '3' },
  log: LOG,
  frames: 12182,
  expect: [
    { frame: 93, state: { 'game.round': 1, 'game.moves': 0, 'game.state_hash': 2472962355 }, why: 'scene table' },
    { frame: 1212, state: { 'game.round': 1, 'game.moves': 0, 'game.state_hash': 2472962355 }, why: 'scene turn' },
    { frame: 2234, state: { 'game.round': 1, 'game.moves': 1, 'game.state_hash': 2259337137 }, why: 'scene surveyor' },
    { frame: 2934, state: { 'game.round': 1, 'game.moves': 3, 'game.state_hash': 1965486247 }, why: 'scene ferryman' },
    { frame: 3716, state: { 'game.round': 1, 'game.moves': 5, 'game.state_hash': 925879951 }, why: 'scene mason' },
    { frame: 5179, state: { 'game.round': 2, 'game.moves': 14, 'game.state_hash': 3692748875 }, why: 'scene round2' },
    { frame: 6066, state: { 'game.round': 2, 'game.moves': 19, 'game.state_hash': 310312201 }, why: 'scene diver' },
    { frame: 6861, state: { 'game.round': 3, 'game.moves': 24, 'game.state_hash': 2927850901 }, why: 'scene coins' },
    { frame: 7298, state: { 'game.round': 3, 'game.moves': 24, 'game.state_hash': 2927850901 }, why: 'scene artisan' },
    { frame: 8059, state: { 'game.round': 3, 'game.moves': 28, 'game.state_hash': 2559894050 }, why: 'scene skipper' },
    { frame: 9231, state: { 'game.round': 3, 'game.moves': 29, 'game.state_hash': 3259341582 }, why: 'scene coin' },
    { frame: 10506, state: { 'game.round': 4, 'game.moves': 40, 'game.state_hash': 3508051291 }, why: 'scene merchant' },
    { frame: 11398, state: { 'game.round': 4, 'game.moves': 47, 'game.state_hash': 3105004530 }, why: 'scene tips' },
    { frame: 12182, state: { 'game.round': 5, 'game.moves': 54, 'game.state_hash': 2674168450 }, why: 'the end of the tips' },
  ],
  shots: [400, 1500, 2600, 3300, 4300, 5500, 6200, 7000, 7700, 8700, 9300, 10900, 11600],
  async build(play) {
    const fr = async () => (await play.state())['cw.frame'];
    const sec = (s) => Math.round(s * 60);
    let base = 0;
    const scene = async (id) => { const f = await fr(); base = Math.max(f, base); await play.until(base); await play.mark(`scene ${id}`); return base; };
    const at = (id, line, lead = 0.3) => base + sec(end(id, line) - lead);
    const sceneEnd = (id) => base + sec(NARR[id].dur);
    /** wait for the person's turn, move the cursor to the choice whose code is `code` (rules: move type * 100 +
     * a * 4 + b; 2000 + good to load), then press confirm at frame `when` (or `dwell` frames after the turn came) */
    const choose = async (code, { when, dwell = 45, what } = {}) => {
      let s = await play.waitFor((x) => mine(x), { every: 5, what: what || `a turn to choose ${code}` });
      const codes = s['game.target_code'].slice(0, s['game.ntargets']);
      const i = codes.indexOf(code);
      if (i < 0) throw new Error(`build: ${what || code}: the choices are ${codes.join(',')} (frame ${s['cw.frame']})`);
      await play.mark(`choose ${code} (${what || ''}) of ${codes.join(',')}`);
      await play.wait(20);
      for (let g = 0; g < 24; g++) {
        s = await play.state();
        const c = s['game.cursor'];
        if (c === i) break;
        const px = s['game.target_px'], dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
        let dir = Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up');
        if (g >= 12) dir = ['right', 'down', 'left', 'up'][g % 4];
        await play.tap(dir, { after: 14, settle: 4 });
      }
      if ((await play.state())['game.cursor'] !== i) throw new Error(`build: the cursor never reached ${code}`);
      const t = when ?? (await fr()) + dwell;
      const f = await fr();
      await play.until(Math.max(t - 4, f));
      await play.tap('south');
    };
    // round 1: the table, a turn, the surveyor
    await play.waitFor((s) => mine(s), { every: 1, what: "Ilse's first turn" });
    await scene('table');
    base = sceneEnd('table');
    await scene('turn');
    await choose(100, { when: at('turn', 2), what: 'the surveyor' });
    base = sceneEnd('turn');
    await scene('surveyor');
    await choose(204, { when: at('surveyor', 1), what: 'an indigo field' });
    base = sceneEnd('surveyor');
    await scene('ferryman');
    await choose(604, { when: at('ferryman', 1), what: 'a worker on the indigo field' });
    base = sceneEnd('ferryman');
    await scene('mason');
    await choose(108, { when: at('mason', 0), what: 'the mason' });
    await choose(808, { when: at('mason', 2), what: 'the dye works' });
    // the rest of round 1 (cut): the merchant, nothing to sell
    await choose(116, { what: 'the merchant (nothing to sell)' });
    // round 2
    await play.waitFor((s) => mine(s) && s['game.round'] === 2, { every: 5, what: "Ilse's first turn in round 2" });
    await scene('round2');
    await choose(104, { when: at('round2', 1), what: 'the ferryman' });
    await choose(708, { dwell: 40, what: 'a worker in the dye works' });
    await choose(604, { dwell: 40, what: 'a worker on the second indigo field' });
    base = sceneEnd('round2');
    await play.waitFor((s) => mine(s), { every: 5, what: "Ilse's next pick" });
    await scene('diver');
    await choose(124, { when: at('diver', 0), what: 'the diver' });
    await choose(0, { what: 'pass on building' });
    await choose(116, { what: 'the merchant (nothing to sell)' });
    // round 3: the coins, the artisan, the skipper, the coin on the surveyor
    await play.waitFor((s) => mine(s) && s['game.round'] === 3, { every: 5, what: "Ilse's first turn in round 3" });
    await scene('coins');
    base = sceneEnd('coins');
    await scene('artisan');
    await choose(112, { when: at('artisan', 0), what: 'the artisan' });
    base = sceneEnd('artisan');
    await play.waitFor((s) => mine(s) && s['game.phase'] === 6, { every: 5, what: "Ilse's load" });
    await scene('skipper');
    await choose(2001, { when: at('skipper', 1, 1.6), what: 'indigo to load' });
    await choose(1104, { when: at('skipper', 1, 0.2), what: 'the first boat' });
    base = sceneEnd('skipper');
    await play.waitFor((s) => mine(s) && s['game.phase'] === 0, { every: 5, what: "Ilse's next pick" });
    await scene('coin');
    await choose(100, { when: at('coin', 0), what: 'the surveyor with its coin' });
    await choose(204, { dwell: 40, what: 'another indigo field' });
    base = sceneEnd('coin');
    // the rest of round 3 and round 4's start (cut)
    await choose(708, { what: 'a worker in the dye works' });
    await choose(124, { what: 'the diver' });
    await choose(0, { what: 'pass on building' });
    // round 4: the artisan, then the merchant
    await play.waitFor((s) => mine(s) && s['game.round'] === 4 && s['game.phase'] === 0, { every: 5, what: "Ilse's first pick in round 4" });
    await scene('merchant');
    await choose(112, { when: at('merchant', 0, 0.8), what: 'the artisan' });
    await choose(708, { dwell: 30, what: 'a worker in the dye works' });
    await choose(116, { when: at('merchant', 1), what: 'the merchant' });
    await choose(1004, { when: at('merchant', 2), what: 'sell indigo' });
    base = sceneEnd('merchant');
    // on for the tips: whatever the cursor offers, a second after each turn comes
    await scene('tips');
    const END = sceneEnd('tips');
    while ((await fr()) < END - 60) {
      const s = await play.waitFor((x) => mine(x) || x['cw.frame'] >= END - 60, { every: 5, what: 'a turn or the end' });
      if (s['cw.frame'] >= END - 60) break;
      await play.wait(60);
      await play.tap('south');
    }
    await play.until(END);
    await play.mark('end');
  },
};

export const captures = {
  main: {
    ...MAIN,
    pad: [[2168, 'south'], [2868, 'south'], [3650, 'south'], [4086, 'south'], [4190, 'right'], [4211, 'right'], [4663, 'south'], [4897, 'left'], [4949, 'south'], [5588, 'south'], [5692, 'left'], [5713, 'down'], [5760, 'south'], [5814, 'up'], [5861, 'south'], [6100, 'right'], [6121, 'right'], [6142, 'right'], [6332, 'south'], [6541, 'right'], [6562, 'right'], [6583, 'right'], [6635, 'south'], [6709, 'right'], [6761, 'south'], [7332, 'left'], [7787, 'south'], [8632, 'south'], [8716, 'south'], [9454, 'south'], [9584, 'south'], [9808, 'left'], [9829, 'down'], [9881, 'south'], [9955, 'right'], [9976, 'right'], [10028, 'south'], [10372, 'right'], [10393, 'right'], [10414, 'right'], [10466, 'south'], [10540, 'right'], [10561, 'right'], [10689, 'south'], [10883, 'left'], [10904, 'down'], [10941, 'south'], [11015, 'right'], [11026, 'south'], [11332, 'south'], [11587, 'south'], [11666, 'south'], [11940, 'south'], [12074, 'south']],
    // the pieces the narration names, boxed by the cart's `screen watch` (capture.mjs) in two windows: round one (from the
    // first scene) and the rest (from the end of the Mason scene). A numbered node is a slot the view hands to whichever
    // piece is nearest its target, so each was picked by where it goes while its scene plays (tools/tutorial/nodes.mjs):
    // the plot we claim flies from the row to our board, the worker the ferry lands walks to our board, and so on.
    watch: [
      { at: 90, nodes: { w1Surveyor: 'Role0', w1Mason: 'Role2', w1RowA: 'Plot17', w1RowB: 'Plot25', w1Claimed: 'Plot9', w1FirstIndigo: 'Plot8',
        w1Ferry: 'Ferry', w1Worker: 'Folk2', w1Coins: 'Coins', w1DyeWorks: 'Building7' } },
      { at: 4760, nodes: { w2Surveyor: 'Role0', w2Artisan: 'Role3', w2Merchant: 'Role4', w2Skipper: 'Role5', w2Diver: 'Role6', w2Ferry: 'Ferry',
        w2Worker: 'Folk2', w2Worker2: 'Folk4', w2FieldWorker: 'Folk8', w2Coins: 'Coins', w2Coin: 'Coin', w2IndigoA: 'Barrel9', w2IndigoB: 'Barrel10',
        w2Sold: 'Barrel13', w2BoatA: 'Boat0', w2BoatB: 'Boat1' } },
    ],
  },
  // The end of a game: the person against a Normal computer with short waits, taking whatever the cursor offers every
  // 20 frames, to the results (the presses stop there: confirm on the results would deal again)
  ending: {
    app: 'lanternharbor',
    seed: 1,
    env: { LANTERNHARBOR_SEATS: 'p,c1', LANTERNHARBOR_SEED: '5', LANTERNHARBOR_FAST: '1' },
    log: ['game.round', 'game.over', 'game.score', 'game.moves', 'game.state_hash'],
    frames: 3200,
    pad: [[4, 'south'], [24, 'south'], [44, 'south'], [64, 'south'], [84, 'south'], [104, 'south'], [124, 'south'], [144, 'south'], [164, 'south'], [184, 'south'], [204, 'south'], [224, 'south'], [244, 'south'], [264, 'south'], [284, 'south'], [304, 'south'], [324, 'south'], [344, 'south'], [364, 'south'], [384, 'south'], [404, 'south'], [424, 'south'], [444, 'south'], [464, 'south'], [484, 'south'], [504, 'south'], [524, 'south'], [544, 'south'], [564, 'south'], [584, 'south'], [604, 'south'], [624, 'south'], [644, 'south'], [664, 'south'], [684, 'south'], [704, 'south'], [724, 'south'], [744, 'south'], [764, 'south'], [784, 'south'], [804, 'south'], [824, 'south'], [844, 'south'], [864, 'south'], [884, 'south'], [904, 'south'], [924, 'south'], [944, 'south'], [964, 'south'], [984, 'south'], [1004, 'south'], [1024, 'south'], [1044, 'south'], [1064, 'south'], [1084, 'south'], [1104, 'south'], [1124, 'south'], [1144, 'south'], [1164, 'south'], [1184, 'south'], [1204, 'south'], [1224, 'south'], [1244, 'south'], [1264, 'south'], [1284, 'south'], [1304, 'south'], [1324, 'south'], [1344, 'south'], [1364, 'south'], [1384, 'south'], [1404, 'south'], [1424, 'south'], [1444, 'south'], [1464, 'south'], [1484, 'south'], [1504, 'south'], [1524, 'south'], [1544, 'south'], [1564, 'south'], [1584, 'south'], [1604, 'south'], [1624, 'south'], [1644, 'south'], [1664, 'south'], [1684, 'south'], [1704, 'south'], [1724, 'south'], [1744, 'south'], [1764, 'south'], [1784, 'south'], [1804, 'south'], [1824, 'south'], [1844, 'south'], [1864, 'south'], [1884, 'south'], [1904, 'south'], [1924, 'south'], [1944, 'south'], [1964, 'south'], [1984, 'south'], [2004, 'south'], [2024, 'south'], [2044, 'south'], [2064, 'south'], [2084, 'south'], [2104, 'south'], [2124, 'south'], [2144, 'south'], [2164, 'south'], [2184, 'south'], [2204, 'south'], [2224, 'south'], [2244, 'south'], [2264, 'south'], [2284, 'south'], [2304, 'south'], [2324, 'south'], [2344, 'south'], [2364, 'south'], [2384, 'south'], [2404, 'south'], [2424, 'south'], [2444, 'south'], [2464, 'south'], [2484, 'south'], [2504, 'south'], [2524, 'south']],
    expect: [
      { frame: 2562, state: { 'game.over': 1, 'game.round': 9, 'game.moves': 132, 'game.state_hash': 3495421626 }, why: 'the game is over' },
      { frame: 3200, state: { 'game.over': 1, 'game.round': 9, 'game.moves': 132, 'game.state_hash': 3495421626 }, why: 'the results stay up (no new deal)' },
    ],
    shots: [2200, 2570, 2700, 2900],
    async build(play) {
      for (let s = await play.state(); !s['game.over']; s = await play.state()) await play.tap('south', { after: 2, settle: 15 });
      await play.mark('over');
      await play.wait(600);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts stay put
export const targets = {
  boardIlse: { box: [8, 342, 578, 630] },
  boardTomas: { box: [1356, 345, 560, 628] },
  plotsIlse: { box: [40, 596, 250, 186] },
  townIlse: { box: [296, 596, 256, 186] },
  goodsIlse: { box: [214, 524, 284, 68] },
  coinsIlse: { box: [430, 548, 50, 48] },
  buildings: { box: [588, 452, 736, 470] },
  dyeWorks: { box: [866, 514, 90, 78] },
  harbor: { box: [172, 128, 1530, 165] },
  ferry: { box: [196, 150, 220, 92] },
  boats: { box: [660, 128, 600, 150] },
  market: { box: [1500, 214, 204, 80] },
  jobs: { box: [602, 368, 716, 64] },
  jobSurveyor: { box: [602, 368, 100, 64] },
  jobArtisan: { box: [912, 368, 98, 64] },
  jobSkipper: { box: [1116, 368, 98, 64] },
  plotRow: { box: [644, 456, 504, 62] },
  prompt: { box: [180, 1012, 1560, 58] },
  // the look-closer card the game shows beside the cursor (it stands still while the cursor rests on one place)
  tipSurveyor: { box: [1338, 66, 512, 358] },   // the Surveyor's job card, top right
  tipDyeWorks: { box: [866, 30, 556, 450] },    // the dye works' card over the harbor
  status: { box: [672, 8, 576, 44] },
  results: { box: [426, 232, 1070, 620] },
  resLanterns: { box: [880, 344, 100, 180] },
  resBuildings: { box: [1040, 344, 110, 180] },
  resBonuses: { box: [1206, 344, 108, 180] },
  resTotal: { box: [1370, 344, 84, 180] },
  // pieces, followed on the picture through the capture's watch windows (first: the first of a list that has a box
  // there, here the same node in either window; union: the box around several)
  surveyorCard: { first: ['w1Surveyor', 'w2Surveyor'] },
  masonCard: { track: 'w1Mason' },
  artisanCard: { track: 'w2Artisan' },
  merchantCard: { track: 'w2Merchant' },
  skipperCard: { track: 'w2Skipper' },
  diverCard: { track: 'w2Diver' },
  openRow: { union: ['w1RowA', 'w1RowB', 'w1Claimed'] },
  claimedPlot: { track: 'w1Claimed' }, // the indigo field we claim: in the row, then on our board
  firstIndigo: { track: 'w1FirstIndigo' }, // our first indigo field
  ferryBoat: { first: ['w1Ferry', 'w2Ferry'] },
  newWorker: { first: ['w1Worker', 'w2Worker'] }, // round one: the worker the ferry lands for us; round two: the one we send to the dye works
  secondWorker: { track: 'w2Worker2' }, // round two: our other new worker, waiting on our board
  fieldWorker: { track: 'w2FieldWorker' }, // round two: the worker on our second indigo field
  ourCoins: { first: ['w1Coins', 'w2Coins'] },
  dyeWorksTile: { track: 'w1DyeWorks' }, // the dye works we buy, flying from the market to our town
  roleCoin: { track: 'w2Coin' }, // the coin left on the Surveyor at the end of round two
  ourIndigo: { union: ['w2IndigoA', 'w2IndigoB'] }, // the two indigo we make in round three and load onto a boat
  soldIndigo: { track: 'w2Sold' }, // the indigo we sell in round four
  cargoBoats: { union: ['w2BoatA', 'w2BoatB'] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Lantern Harbor.' },
    { text: 'You run a guild town on a harbor at dusk. Grow crops, turn them into goods, and ship them out to light the most lanterns.' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 93 }, lines: [
    { text: 'Here is the table. Your board is on the left, with plots on the hillside and lots for buildings in town.', ring: 'boardIlse', caption: 'top' },
    { text: 'The computer\'s board is on the right.', ring: 'boardTomas', caption: 'top' },
    { text: 'In the middle are the buildings you can buy. The gold number by each one is its price.', ring: 'buildings', caption: 'top' },
    { text: 'Across the water are the ferry, the cargo boats, and the market stall.', ring: 'harbor', caption: 'bottom' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 1212 }, lines: [
    { text: 'Each round, players take turns picking one job from this row. With two players, you each pick three.', ring: 'jobs', caption: 'top' },
    { text: 'Everyone then does that job, but whoever picked it goes first and gets a small bonus.', ring: 'tipSurveyor', caption: 'top' },
    { text: 'The card at the bottom always says what a choice does. We pick the Surveyor.', ring: 'surveyorCard', caption: 'top' },
  ] },
  { id: 'surveyor', clip: { capture: 'main', from: 2234 }, lines: [
    { text: 'The Surveyor lets everyone claim a new plot from the open row. Whoever picked it may open a stone pit instead, which makes buildings cheaper.', ring: 'openRow' },
    { text: 'We claim a second indigo field.', ring: { target: 'claimedPlot', until: 'scene' } },
  ] },
  { id: 'ferryman', clip: { capture: 'main', from: 2934 }, lines: [
    { text: 'Now the computer picks the Ferryman. The ferry lands its townsfolk, and everyone gets some.', ring: ['ferryBoat', { target: 'newWorker', at: 2.6 }] },
    { text: 'A plot or a building works only with a townsperson on it. We put our new worker on an indigo field.',
      ring: [{ target: 'newWorker', for: 5.4 }, { target: 'firstIndigo', at: 3.4, until: 'scene' }] },
  ] },
  { id: 'mason', clip: { capture: 'main', from: 3716 }, lines: [
    { text: 'Our turn again. We pick the Mason. Everyone may raise one building, and ours costs one coin less.', ring: 'masonCard', caption: 'top' },
    { text: 'Indigo needs a dye works before it becomes goods. This one costs us two of our three coins.', ring: ['dyeWorks', { target: 'ourCoins', at: 3.0 }] },
    { text: 'Every building is also worth lanterns at the end of the game.', ring: [{ target: 'tipDyeWorks', for: 2.7 }, { target: 'dyeWorksTile', at: 3.0, until: 'scene' }], caption: 'bottom' },
  ] },
  { id: 'round2', clip: { capture: 'main', from: 5179 }, lines: [
    { text: 'In round two, the computer picks first.', ring: 'artisanCard', caption: 'top' },
    { text: 'This time we pick the Ferryman, so we get one extra townsperson.', say: 'This time we pick the Ferry man, so we get one extra townsperson.', ring: 'ferryBoat', caption: 'top' },
    { text: 'We send one worker to the new workshop, and one to our second indigo field.',
      ring: [{ target: 'newWorker', for: 2.6 }, { target: 'secondWorker', at: 1.5, for: 1.9 }, { target: 'fieldWorker', at: 4.25, until: 'scene' }] },
  ] },
  { id: 'diver', clip: { capture: 'main', from: 6066 }, lines: [
    { text: 'The Diver is the one job only its picker does: one coin from the sea.', ring: [{ target: 'diverCard', for: 2.6 }, { target: 'ourCoins', at: 2.4, until: 'scene' }], caption: 'top' },
  ] },
  { id: 'coins', clip: { capture: 'main', from: 6861 }, lines: [
    { text: 'When a round ends, every job nobody picked gets a coin. Whoever picks it later takes the coins too.', ring: 'surveyorCard', arrow: { target: 'roleCoin', at: 1.5 }, caption: 'top' },
  ] },
  { id: 'artisan', clip: { capture: 'main', from: 7298 }, lines: [
    { text: 'We pick the Artisan. Every staffed plot grows a crop, and a staffed workshop turns it into goods. Rice needs no workshop at all.', ring: 'artisanCard', caption: 'top' },
    { text: 'We make indigo, plus one more for picking the Artisan.', ring: 'ourIndigo' },
  ] },
  { id: 'skipper', clip: { capture: 'main', from: 8059 }, lines: [
    { text: 'The computer picks the Skipper. Everyone who can must load goods onto a boat, and each good loaded is one lantern.', ring: 'skipperCard' },
    { text: 'A boat carries just one kind of good. We load our two indigo.', ring: { target: 'ourIndigo', for: 4.6 } },
    { text: 'When loading ends, a full boat sails off and comes back empty. Any goods you still hold will spoil, but you may keep one.', ring: 'cargoBoats', caption: 'bottom' },
  ] },
  { id: 'coin', clip: { capture: 'main', from: 9231 }, lines: [
    { text: 'Now we pick the Surveyor, and the coin waiting on it is ours.', ring: 'surveyorCard', arrow: { target: 'roleCoin', for: 3.2 }, caption: 'top' },
  ] },
  { id: 'merchant', clip: { capture: 'main', from: 10506 }, lines: [
    { text: 'In round four, we pick the Artisan again for more indigo.', ring: 'artisanCard', caption: 'top' },
    { text: 'Then we pick the Merchant. Everyone may sell one good at the market stall.', ring: [{ target: 'merchantCard', for: 2.2 }, { target: 'market', at: 2.0 }] },
    { text: 'Better goods pay more, and the picker earns one coin extra. Our indigo brings two coins.',
      ring: [{ target: 'soldIndigo', at: 4.9, until: 'scene' }], caption: 'bottom' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 2021 }, lines: [
    { text: 'The game ends after the round in which the ferry runs out of townsfolk, the lanterns run out, or a town fills all twelve of its lots.', ring: 'status' },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: 2562 }, lines: [
    { text: 'Your score is your lanterns, plus the value of your buildings, plus the bonus of each big building with someone working in it.',
      ring: [{ target: 'resLanterns', at: 0.9, for: 1.9 }, { target: 'resBuildings', at: 2.6, for: 2.0 }, { target: 'resBonuses', at: 4.4 }] },
    { text: 'The highest score lights the harbor.', ring: 'resTotal' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 11398 }, lines: [
    { text: 'A few tips. An empty workshop makes nothing, so keep new workers coming.' },
    { text: 'Pick the jobs that help you more than the other player.', caption: 'top' },
    { text: 'And watch the boats. When they fill up with other goods, yours may spoil.', ring: 'cargoBoats' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to light up the harbor. Have fun!' },
  ] },
];
