// Tideholm's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'tideholm',
  title: 'Tideholm',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#3fb8c4',
  tagline: 'Settle a windswept island: hamlets, paths, towns and ships, first to ten points.',
  heardAs: { corsair: ['coarser', 'corser'], levies: ['levees'] },
};

const LOG = ['th.phase', 'th.turn', 'th.owner', 'th.turns', 'th.decisions', 'th.cpu_moves', 'th.vp', 'th.cards', 'th.ntargets',
  'th.help', 'th.trade_open', 'th.map', 'th.over', 'th.winner'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 21.34, at: [0.60, 8.32, 15.54] },
  setup: { dur: 20.88, at: [0.60, 7.55, 14.49] },
  roll: { dur: 14.59, at: [0.60, 3.08, 9.65] },
  build: { dur: 20.00, at: [0.60, 5.46, 12.16, 16.90] },
};
const fr = (s) => Math.round(s * 60);

// The frames the builds marked (out/tutorial/<capture>-built.json, the pool job of 2026-12-01): the clips start on them
// and the expect entries and shots follow them. Red's suggestions never led to a bank trade, a town or a chart, so
// those have no marks: the trade scene plays from the trade a computer offered her (reply), the charts scene from late
// in the game (5030, every hand and chart in the panels), and the points scene over the final scores' table.
const M = { 'scene goal': 4, 'scene setup': 304, 'setup done': 1583, 'scene roll': 1583, 'scene build': 2458, reply: 3725, seven: 3770, over: 5714, end: 6014 };
const S = { 'scene sea': 4, ship: 17, sail: 427, end: 2390 };

// the table's targets: th.target_code is kind * 1000 + a (rules.h TH_MV_*, the trade table's plaques 100 and up), -1
// off, -2 a dimmed plaque; th.target is the cursor's target (the table's suggestion when a choice opens)
const MV = { HAMLET: 1, PATH: 2, TOWN: 3, ROLL: 4, END: 5, BUY: 6, PLAY: 7, BANK: 8, OFFER: 9, ACCEPT: 10, DECLINE: 11, SHIP: 16, SAIL: 17, PIRATE: 18, TRADE: 100 };
const PH = { SETUP_HAMLET: 0, SETUP_PATH: 1, ROLL: 2, DISCARD: 4, CORSAIR: 5, MAIN: 8, REPLY: 9 };
const mine = (s) => s['th.turn'] === 0 && s['th.ntargets'] > 0 && s['th.help'] === 0 && !s['th.over'];
const kindAt = (s) => { const t = s['th.target']; const c = t >= 0 ? s['th.target_code'][t] : -1; return c >= 0 ? Math.floor(c / 1000) : -1; };
const confirm = (play, at) => (at ? play.tapAt(at, 'south') : play.tap('south', { after: 2, len: 3, settle: 8 }));
/** one scene's steps: a step that cannot be reached marks MISSED and the build carries on */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String((e && e.message) || e).slice(0, 160)}`); }
}
/** the person takes the table's suggestion as each choice opens, marking the first of each kind of moment the
 * narration names (before the press that makes it), until pred holds or the frame limit */
async function playOn(play, { limit, marks }) {
  const seen = new Set();
  for (;;) {
    const s = await play.waitFor((x) => mine(x) || x['th.over'] === 1 || x['cw.frame'] >= limit || marks.some(([n, p]) => !seen.has(n) && p(x)),
      { every: 3, limit: 4000, what: 'a choice' });
    for (const [n, p] of marks) if (!seen.has(n) && p(s)) { seen.add(n); await play.mark(n); }
    if (s['th.over'] === 1 || s['cw.frame'] >= limit) return s;
    if (mine(s)) await confirm(play);
  }
}

export const captures = {
  // One person (Red) on one pad against two Normal computers (Blue, Green) on the Classic island; the computers play
  // without pauses (TIDEHOLM_FAST, so no how-to-play card). The person waits while the island is explained, places her
  // first hamlet and path on their lines, rolls on its line, then takes the table's suggestion (where the cursor
  // starts) at each choice as soon as it opens, to the end of the game. Marks: the first trade, the first seven (the
  // corsair), her first town and chart, the end.
  main: {
    app: 'tideholm',
    seed: 1,
    env: { TIDEHOLM_SEATS: 'p,c1,c1', TIDEHOLM_SEED: '8', TIDEHOLM_FAST: '1', TIDEHOLM_MAP: 'classic' },
    log: LOG,
    frames: 9000,
    pad: [[520, 'south'], [640, 'south'], [1559, 'south'], [1572, 'south'], [1751, 'south'], [3660, 'south'], [3676, 'south'], [3689, 'south'], [3702, 'south'], [3727, 'south'], [3746, 'south'], [3759, 'south'], [3772, 'south'], [3785, 'south'], [3798, 'south'], [3823, 'south'], [3845, 'south'], [3858, 'south'], [3871, 'south'], [3884, 'south'], [3897, 'south'], [3910, 'south'], [3938, 'south'], [3951, 'south'], [3964, 'south'], [3983, 'south'], [3996, 'south'], [4009, 'south'], [4037, 'south'], [4050, 'south'], [4069, 'south'], [4082, 'south'], [4095, 'south'], [4108, 'south'], [4124, 'south'], [4137, 'south'], [4150, 'south'], [4175, 'south'], [4188, 'south'], [4201, 'south'], [4214, 'south'], [4227, 'south'], [4240, 'south'], [4253, 'south'], [4272, 'south'], [4285, 'south'], [4298, 'south'], [4320, 'south'], [4363, 'south'], [4376, 'south'], [4398, 'south'], [4414, 'south'], [4427, 'south'], [4470, 'south'], [4483, 'south'], [4496, 'south'], [4536, 'south'], [4549, 'south'], [4577, 'south'], [4590, 'south'], [4603, 'south'], [4616, 'south'], [4632, 'south'], [4645, 'south'], [4658, 'south'], [4671, 'south'], [4684, 'south'], [4697, 'south'], [4710, 'south'], [4723, 'south'], [4748, 'south'], [4761, 'south'], [4855, 'south'], [4868, 'south'], [4881, 'south'], [4894, 'south'], [4907, 'south'], [4920, 'south'], [4942, 'south'], [4958, 'south'], [4971, 'south'], [4984, 'south'], [5003, 'south'], [5016, 'south'], [5029, 'south'], [5042, 'south'], [5055, 'south'], [5083, 'south'], [5099, 'south'], [5112, 'south'], [5146, 'south'], [5159, 'south'], [5199, 'south'], [5212, 'south'], [5225, 'south'], [5238, 'south'], [5251, 'south'], [5288, 'south'], [5301, 'south'], [5314, 'south'], [5327, 'south'], [5340, 'south'], [5353, 'south'], [5366, 'south'], [5379, 'south'], [5392, 'south'], [5405, 'south'], [5421, 'south'], [5434, 'south'], [5447, 'south'], [5538, 'south'], [5551, 'south'], [5570, 'south'], [5583, 'south'], [5605, 'south'], [5618, 'south'], [5697, 'south']],
    expect: [
      { frame: M['scene goal'] + 20, state: { 'th.phase': PH.SETUP_HAMLET, 'th.turn': 0 }, why: 'Red places her first hamlet' },
      { frame: M['setup done'], state: { 'th.vp': (v) => v[0] === 2 }, why: 'her two hamlets are down' },
      { frame: M['scene build'] + 10, state: { 'th.phase': PH.MAIN, 'th.turn': 0 }, why: 'she rolled; building and trading' },
      { frame: M.over + 30, state: { 'th.over': 1, 'th.winner': (w) => w >= 0 }, why: 'someone reached ten points' },
    ],
    shots: [...new Set([M['scene goal'] + 60, M['scene setup'] + fr(T.setup.at[0] + 4), M['scene setup'] + fr(T.setup.at[1] + 2), M['setup done'],
      M['scene roll'] + fr(T.roll.at[0] + 3), M['scene roll'] + fr(T.roll.at[1] + 2), M['scene build'] + 60, M['scene build'] + fr(T.build.at[2]),
      M.reply + 30, M.seven + 20, M.seven + 120, 5030, 5230, M.over + 30, M.over + 240].filter((f) => f > 0 && f <= 9000))].sort((a, b) => a - b),
    async build(play) {
      let G = 0;
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => mine(x) && x['th.phase'] === PH.SETUP_HAMLET, { every: 2, limit: 2000, what: 'Red\'s first hamlet' });
        G = s['cw.frame'];
        await play.mark('scene goal');
        await play.until(G + 300); // the goal's clip holds on its frame
      });
      await step(play, 'setup', async () => {
        const P = await play.now();
        await play.mark('scene setup');
        await confirm(play, P + fr(T.setup.at[0] + 3.0));
        await play.waitFor((x) => mine(x) && x['th.phase'] === PH.SETUP_PATH, { every: 2, limit: 300, what: 'her first path' });
        await confirm(play, P + fr(T.setup.at[0] + 5.0));
        await play.until(P + fr(T.setup.dur));
        for (let n = 0; n < 20; n++) {
          const s = await play.waitFor((x) => mine(x) || (x['th.phase'] >= PH.ROLL && x['th.turn'] !== 0), { every: 3, limit: 2000, what: 'the setup going on' });
          if (s['th.phase'] >= PH.ROLL) break;
          await confirm(play);
        }
        await play.waitFor((x) => x['th.phase'] >= PH.ROLL, { every: 3, limit: 600, what: 'the setup done' });
        await play.mark('setup done');
      });
      await step(play, 'roll', async () => {
        const s = await play.waitFor((x) => mine(x) && x['th.phase'] === PH.ROLL, { every: 3, limit: 3000, what: 'Red\'s first roll' });
        const R = s['cw.frame'];
        await play.mark('scene roll');
        await confirm(play, R + fr(T.roll.at[0] + 2.2));
        const x = await play.waitFor((y) => mine(y) || y['th.turn'] !== 0, { every: 3, limit: 900, what: 'after the roll' });
        // a seven: the person follows the suggestions through the corsair first
        for (let n = 0; n < 6 && mine(await play.state()) && (await play.state())['th.phase'] !== PH.MAIN; n++) await confirm(play);
        void x;
        await play.until(R + fr(T.roll.dur));
      });
      await step(play, 'build', async () => {
        const s = await play.waitFor((x) => mine(x) && x['th.phase'] === PH.MAIN, { every: 3, limit: 600, what: 'building and trading' });
        const B = s['cw.frame'];
        await play.mark('scene build');
        await play.until(B + fr(T.build.dur));
      });
      // the rest of the game on the table's suggestions
      await step(play, 'game', async () => {
        await playOn(play, { limit: 8500, marks: [
          ['trade', (x) => mine(x) && (kindAt(x) === MV.TRADE || kindAt(x) === MV.BANK)],
          ['seven', (x) => x['th.phase'] === PH.CORSAIR || x['th.phase'] === PH.DISCARD],
          ['town', (x) => mine(x) && kindAt(x) === MV.TOWN],
          ['chart', (x) => mine(x) && (kindAt(x) === MV.BUY || kindAt(x) === MV.PLAY)],
          ['reply', (x) => mine(x) && x['th.phase'] === PH.REPLY],
        ] });
      });
      const s = await play.state();
      if (s['th.over'] === 1) await play.mark('over'); else await play.mark('MISSED over: the game did not end by frame 8500');
      await play.until(Math.min(8990, (await play.now()) + 300));
      await play.mark('end');
    },
  },
  // A sea map, briefly: Crosswater (four islands round a cross of water) with the same seats; the person takes the
  // table's suggestion at each choice through the setup and the first rounds. Marks the first ship she builds.
  sea: {
    app: 'tideholm',
    seed: 1,
    env: { TIDEHOLM_SEATS: 'p,c1,c1', TIDEHOLM_SEED: '8', TIDEHOLM_FAST: '1', TIDEHOLM_MAP: 'cross' },
    log: LOG,
    frames: 2400,
    pad: [[6, 'south'], [19, 'south'], [41, 'south'], [54, 'south'], [67, 'south'], [80, 'south'], [93, 'south'], [106, 'south'], [122, 'south'], [135, 'south'], [148, 'south'], [161, 'south'], [174, 'south'], [196, 'south'], [209, 'south'], [222, 'south'], [241, 'south'], [254, 'south'], [267, 'south'], [298, 'south'], [311, 'south'], [324, 'south'], [346, 'south'], [377, 'south'], [390, 'south'], [403, 'south'], [416, 'south'], [429, 'south'], [442, 'south'], [485, 'south'], [507, 'south'], [520, 'south'], [533, 'south'], [546, 'south'], [559, 'south'], [572, 'south'], [606, 'south'], [619, 'south'], [632, 'south'], [651, 'south'], [664, 'south'], [713, 'south'], [726, 'south'], [739, 'south'], [752, 'south'], [771, 'south'], [784, 'south'], [797, 'south'], [822, 'south'], [859, 'south'], [872, 'south'], [885, 'south'], [913, 'south'], [926, 'south'], [939, 'south'], [985, 'south'], [998, 'south'], [1011, 'south'], [1024, 'south'], [1049, 'south'], [1062, 'south'], [1102, 'south'], [1127, 'south'], [1140, 'south'], [1153, 'south'], [1166, 'south'], [1248, 'south'], [1261, 'south'], [1274, 'south'], [1308, 'south'], [1321, 'south'], [1346, 'south'], [1362, 'south'], [1375, 'south'], [1388, 'south'], [1401, 'south'], [1435, 'south'], [1493, 'south'], [1506, 'south'], [1519, 'south'], [1535, 'south'], [1548, 'south'], [1561, 'south'], [1574, 'south'], [1587, 'south'], [1600, 'south'], [1622, 'south'], [1635, 'south'], [1657, 'south'], [1670, 'south'], [1686, 'south'], [1699, 'south'], [1769, 'south'], [1782, 'south'], [1795, 'south'], [1859, 'south'], [1872, 'south'], [1915, 'south'], [1928, 'south'], [1941, 'south'], [1960, 'south'], [1973, 'south'], [2043, 'south'], [2056, 'south'], [2099, 'south']],
    expect: [
      { frame: S['scene sea'] + 10, state: { 'th.map': (m) => m >= 2 }, why: 'a sea map' },
      { frame: 2400, state: { 'th.phase': (p) => p >= PH.ROLL }, why: 'the setup is done and play goes on' },
    ],
    shots: [...new Set([7, 34, 77, 1600, 2390].filter((f) => f > 0 && f <= 2400))].sort((a, b) => a - b),
    async build(play) {
      await step(play, 'sea', async () => {
        await play.waitFor((x) => mine(x), { every: 2, limit: 1200, what: 'the first choice' });
        await play.mark('scene sea');
        await playOn(play, { limit: 2300, marks: [['ship', (x) => mine(x) && kindAt(x) === MV.SHIP], ['sail', (x) => mine(x) && kindAt(x) === MV.SAIL]] });
      });
      await play.until(2390);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera stays on the island, and the HUD sits on fixed parts of the
// canvas. Measured on this run's own three-player shots (the pool job of 2026-12-01): check them again after the polish.
export const targets = {
  island: { box: [480, 90, 1000, 840] },
  panels: { box: [14, 14, 480, 896] },
  redPanel: { box: [14, 14, 480, 290] },
  redCards: { box: [38, 108, 444, 88] },
  status: { box: [790, 22, 600, 60] },
  rolled: { box: [1290, 24, 144, 54] },
  dock: { box: [1556, 400, 214, 160] },
  tradePlaque: { box: [1566, 418, 170, 52] },
  harbours: { box: [520, 160, 920, 720] },
  footer: { box: [0, 934, 1920, 146] },
  sea: { box: [0, 0, 1920, 934] },
  result: { box: [568, 228, 1052, 452] },
};

const from = (name, back = 0) => Math.max(1, M[name] - back);

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Settle a windswept island. Build hamlets, paths and towns, and be the first to ten points.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: from('scene goal'), to: M['scene goal'] + 240 }, lines: [
    { text: 'Each game deals a new island. Each kind of land yields one kind of card: timber, clay, kelp, salt and basalt.', ring: 'island' },
    { text: 'The number on a land is the dice total that makes it yield. Six and eight come up most often, two and twelve the least.', ring: 'island' },
    { text: 'Here you play Red, against two computer players. Every hand lies face up on the left.', ring: [{ target: 'redPanel', for: 2.4 }, { target: 'panels', at: 2.6 }] },
  ] },
  { id: 'setup', clip: { capture: 'main', from: from('scene setup') }, lines: [
    { text: 'First, everyone places a hamlet on a corner, with a path on one of its sides. Then again, in reverse order.', ring: 'island' },
    { text: 'Your second hamlet takes one card from each land around it. Two buildings may never sit on neighboring corners.', ring: 'redCards' },
    { text: 'The cursor always starts on a good spot, so you can simply confirm, or move it to choose another.', ring: 'island' },
  ] },
  { id: 'roll', clip: { capture: 'main', from: from('scene roll') }, lines: [
    { text: 'Each turn starts with a roll of two dice.', ring: 'rolled' },
    { text: 'Every land showing that number yields its card to each hamlet on its corners, and two cards to a town.', ring: [{ target: 'island', for: 3.0 }, { target: 'panels', at: 3.2 }] },
    { text: 'The cards fly to the panels on the left, so everyone can see who got what.', ring: 'panels' },
  ] },
  { id: 'build', clip: { capture: 'main', from: from('scene build') }, lines: [
    { text: 'Then build what you can afford. Lit spots on the island show where you can build.', ring: 'redCards' },
    { text: 'A path costs timber and clay. A hamlet costs timber, clay, kelp and salt, and must join your paths.', ring: 'island' },
    { text: 'A town replaces your hamlet for two salt and three basalt, and yields double.', ring: 'island' },
    { text: 'A chart costs kelp, salt and basalt.', ring: 'redCards' },
  ] },
  { id: 'trade', clip: { capture: 'main', from: from('reply', 20), speed: 0.6 }, lines: [
    { text: 'Short of something? Trade with the bank: four of a kind for one, or three or two for one at a harbor you have built on.', ring: [{ target: 'tradePlaque', for: 2.6 }, { target: 'harbours', at: 2.8 }] },
    { text: 'Or offer a trade to another player, up to twice a turn.', ring: 'panels' },
  ] },
  { id: 'seven', clip: { capture: 'main', from: from('seven', 60), speed: 0.5 }, lines: [
    { text: 'A seven yields nothing. Anyone holding more than seven cards gives back half.', ring: 'rolled' },
    { text: 'Then the roller sails the corsair to a land, which stops yielding, and takes a random card from a player there.', ring: 'island' },
  ] },
  { id: 'charts', clip: { capture: 'main', from: 5030 }, lines: [
    { text: 'Charts: privateers move the corsair, causeways lay two free paths, bounties and levies bring cards, and landmarks are worth a point.', ring: 'redCards' },
    { text: 'Play one chart a turn, but never the one you just drew.' },
  ] },
  { id: 'points', clip: { capture: 'main', from: M.over + 60, to: M.over + 120 }, lines: [
    { text: 'Each hamlet scores one point, each town two, and each landmark one.', ring: 'redPanel' },
    { text: 'The longest path of five or more, and the largest fleet of three privateers or more, are worth two points each.', ring: 'panels' },
    { text: 'Those two can change hands, so keep an eye on your rivals.', ring: 'panels' },
  ] },
  { id: 'ending', clip: { capture: 'main', from: from('over', 30) }, lines: [
    { text: 'The first to ten points, on their own turn, wins!', ring: 'result' },
  ] },
  { id: 'sea', clip: { capture: 'sea', from: Math.max(1, S['scene sea']) }, lines: [
    { text: 'Four more maps put open water between islands, each with its own point target.', ring: 'sea' },
    { text: 'Build ships for timber and kelp out from a coastal hamlet, sail the open end of a shipping line once a turn, and settle a new island for bonus points.', ring: 'island' },
    { text: 'Ships and paths together count toward the longest path.' },
    { text: 'And keep the pirate off your shipping lines.' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: from('setup done') }, lines: [
    { text: 'A few tips. Settle beside sixes and eights, and on a mix of lands.', ring: 'island' },
    { text: 'Build toward a harbor that trades two for one in the card you get most.', ring: 'harbours' },
    { text: 'And watch everyone\'s open hand, and trade for what you\'re missing.', ring: 'panels' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to settle the island. Have fun!' },
  ] },
];
