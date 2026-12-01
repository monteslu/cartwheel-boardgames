// Kilowatt Country's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'kilowattcountry',
  title: 'Kilowatt Country',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f2b84a',
  tagline: 'Bid on power plants, buy fuel, and light up real cities on seven maps.',
  // the game's sounds are short and soft (a tock a bid, a clink a fuel buy): louder than the default under the voice so
  // they are heard, still ducked about 11 dB while a line plays
  gameVolume: 1.4,
  gameDucked: 0.4,
};

const LOG = ['kc.round', 'kc.step', 'kc.phase', 'kc.turn', 'kc.mode', 'kc.busy', 'kc.help', 'kc.setup', 'kc.ntargets', 'kc.cursor',
  'kc.decisions', 'kc.cpu_moves', 'kc.last_kind', 'kc.auc_plant', 'kc.auc_bid', 'kc.money', 'kc.cities', 'kc.nplants', 'kc.stored', 'kc.lit', 'kc.powered', 'kc.over'];
const mine = (s) => s['kc.ntargets'] > 0 && s['kc.turn'] === 0 && !s['kc.busy'] && !s['kc.over'] && !s['kc.help'] && !s['kc.setup'];

// Each clip scene's length in seconds (timing.json from tools/tutorial/tts.mjs): the person's presses below are timed to
// the narration with these, so a change to the narration means building the pad schedule again
const NARR = { map: 12.99, goal: 15.49, table: 27.79, card: 14.75, auction: 28.78, fuel: 20.73, build: 20.63, power: 16.11, tips: 16.86 };
const sec = (base, s) => base + Math.round(s * 60);

// The pieces the main capture follows, in screen.box order (at most 16). A numbered node is a slot: Plant<i> is the card of
// the i-th plant by number (Plant3 is plant 6, Plant4 plant 7), House<c>_<k> the k-th house in city c (7 is San Jose, 5
// Dallas, 24 Lubbock), City8 San Jose's spot, Stored<n> a fuel piece shown in a tray (25 to 27: Amber's first three
// garbage), Flyer<n> a piece in flight from the fuel market; Marker is the cursor's ring, GhostHouse the house a build
// would place, Tray Amber's tray.
const WATCHED = ['Marker', 'GhostHouse', 'Plant2', 'Plant3', 'Plant4', 'House7_0', 'City8', 'Stored25', 'Stored26', 'Stored27',
  'Flyer', 'Flyer2', 'Flyer3', 'House5_0', 'House24_0', 'Tray'];
const WATCH = 'screen watch ' + WATCHED.join(' ');
const watched = (node, pad = 0) => ({ capture: 'main', source: { field: 'screen.box', index: 8 * WATCHED.indexOf(node) }, pad });

export const captures = {
  // A person (Amber) on one pad against a Normal computer (Cobalt), on the map the setup card starts on (the United
  // States): the setup card, the how-to-play card, then round 1 part by part and the start of round 2. The person waits
  // on each choice while the narration explains it, then takes the choice the cursor offers (the game's suggestion),
  // except on the first auction, where the cursor hops along the market first.
  main: {
    app: 'kilowattcountry',
    seed: 1,
    env: { KILOWATTCOUNTRY_SEATS: 'p,c1', KILOWATTCOUNTRY_SEED: '3' },
    log: LOG,
    // the pieces the narration names, boxed by the engine at every frame's end (`screen watch`, the field screen.box), and
    // watched again once the match has begun (its trays and stored fuel are made new then)
    commands: [WATCH],
    commandsAt: [[900, WATCH]],
    frames: 10330,
    // from scenario.mjs build (out/tutorial/kilowattcountry/main-built.json)
    pad: [[171, 'up'], [207, 'up'], [279, 'down'], [315, 'down'], [761, 'south'], [1504, 'south'], [4517, 'left'], [4577, 'right'], [4649, 'south'], [5627, 'south'], [5789, 'south'], [6686, 'south'], [6818, 'south'], [7066, 'south'], [8268, 'south'], [9345, 'south'], [9506, 'south'], [9667, 'south'], [9993, 'south'], [10154, 'south'], [10315, 'south']],
    expect: [
      { frame: 4760, state: { 'kc.auc_plant': 6, 'kc.auc_bid': 11 }, why: 'the computer raised plant 6 to $11' },
      { frame: 5810, state: { 'kc.nplants': [1, 1, 0, 0], 'kc.money': [43, 39, 0, 0] }, why: 'Amber bought plant 7 for $7, Cobalt plant 6 for $11' },
      { frame: 7090, state: { 'kc.phase': 3, 'kc.stored': [3, 2, 0, 0] }, why: 'the build begins, Amber holding three garbage' },
      { frame: 8330, state: { 'kc.round': 2, 'kc.cities': [1, 2, 0, 0], 'kc.lit': 1 }, why: 'round 2, the cities lit' },
      { frame: 10330, state: { 'kc.decisions': 20 }, why: 'the round 2 auction played' },
    ],
    shots: [63, 200, 800, 1520, 1800, 3400, 4540, 4760, 5700, 5810, 5900, 6600, 6720, 7150, 7500, 8340, 8420, 8700, 9300, 9600],
    async build(play) {
      const frame = async () => (await play.state())['cw.frame'];
      const scene = async (name) => { await play.mark(`scene ${name}`); };
      // the setup card: the cursor hops up the maps and back to Begin, then Begin
      await play.waitFor((s) => s['kc.setup'] === 1 && s['kc.ntargets'] > 0, { every: 1, what: 'the setup card' });
      const A = await frame();
      await scene('map');
      for (const [t, b] of [[2.8, 'up'], [3.4, 'up'], [4.6, 'down'], [5.2, 'down']]) await play.tapAt(sec(A, t), b);
      await play.tapAt(sec(A, NARR.map - 0.35), 'south');
      // the how-to-play card, closed as the line about it begins
      await play.waitFor((s) => s['kc.setup'] === 0 && s['kc.help'] === 1, { every: 1, what: 'the how-to-play card' });
      const G = await frame();
      await scene('goal');
      await play.tapAt(sec(G, 12.2), 'south');
      const T = sec(G, NARR.goal), C = sec(T, NARR.table), U = sec(C, NARR.card);
      // the first auction: hop left and back, open plant 6, then drop out when the computer raises
      await play.waitFor(mine, { what: "Amber's first turn" });
      await play.until(T); await scene('table');
      await play.until(C); await scene('card');
      await play.until(U); await scene('auction');
      await play.tapAt(sec(U, 4.4), 'left');
      await play.tapAt(sec(U, 5.4), 'right');
      await play.tapAt(sec(U, 6.6), 'south');
      await play.waitFor((s) => mine(s) && s['kc.auc_plant'] >= 0, { every: 5, what: 'the computer raising' });
      await play.mark('raised');
      await play.tapAt(sec(U, 22.9), 'south');
      await play.waitFor(mine, { every: 5, what: "Amber's next opening" });
      await play.tapAt(Math.max((await frame()) + 30, sec(U, 25.6)), 'south');
      await play.waitFor((s) => s['kc.nplants'][0] === 1, { every: 5, what: 'Amber buying plant 7' });
      await play.mark('won');
      // fuel: the computer buys first, then Amber picks garbage, three cubes, Done
      await play.waitFor((s) => s['kc.phase'] === 2, { every: 2, what: 'the fuel part' });
      const FU = (await frame()) - 6;
      await play.mark('fuel begins');
      await play.waitFor(mine, { every: 5, what: "Amber's fuel turn" });
      await play.tapAt(sec(FU, 14.0), 'south');
      await play.waitFor((s) => mine(s) && s['kc.mode'] === 1, { every: 5, what: 'the count' });
      await play.tapAt(sec(FU, 16.2), 'south');
      await play.waitFor(mine, { every: 5, what: 'Done' });
      await play.tapAt(sec(FU, NARR.fuel - 0.4), 'south');
      // build: the computer builds first, then Amber builds her first city where the cursor offers
      const B = sec(FU, NARR.fuel);
      await play.waitFor((s) => mine(s) && s['kc.phase'] === 3, { every: 5, what: "Amber's build" });
      await play.until(B); await scene('build');
      // (the cursor waits on the city offered, its ghost house and the links' costs showing, through the narration)
      await play.tapAt(sec(B, NARR.build - 1.0), 'south');
      // power, then round 2: Amber takes what the cursor offers, a little after each turn comes
      const P = sec(B, NARR.build), TP = sec(P, NARR.power), END = sec(TP, NARR.tips);
      await play.until(P); await scene('power');
      await play.until(TP); await scene('tips');
      let last = 0;
      while ((await frame()) < END - 60) {
        const s = await play.waitFor((x) => mine(x) || x['cw.frame'] >= END - 60, { every: 5, what: 'a turn or the end' });
        if (s['cw.frame'] >= END - 60) break;
        await play.tapAt(Math.max(s['cw.frame'] + 50, last + 150), 'south');
        last = await frame();
      }
      await play.until(END);
      await scene('end');
    },
  },
  // Later in a game: four Normal computers with short beats on the first map (the game's own test seats, so its seed
  // switch holds: the self-playing cart starts its match before a start command can set one), through step 2 and
  // step 3 to the result
  ending: {
    app: 'kilowattcountry',
    seed: 1,
    env: { KILOWATTCOUNTRY_SEATS: 'c1,c1,c1,c1', KILOWATTCOUNTRY_SEED: '5', KILOWATTCOUNTRY_MAP: 'usa', KILOWATTCOUNTRY_FAST: '1' },
    controlEnv: { KILOWATTCOUNTRY_SEED: '6' }, // another seed deals another game, which must miss the expect entries
    log: ['kc.round', 'kc.step', 'kc.phase', 'kc.over', 'kc.winner', 'kc.cities', 'kc.powered', 'kc.money', 'kc.games_done'],
    frames: 4992,
    pad: [],
    expect: [
      { frame: 1880, state: { 'kc.step': 2, 'kc.round': 5 }, why: 'step 2 in round 5' },
      { frame: 3390, state: { 'kc.step': 3, 'kc.round': 7 }, why: 'step 3 in round 7' },
      { frame: 4992, state: { 'kc.games_done': 1, 'kc.winner': 2, 'kc.cities': [5, 2, 10, 9], 'kc.money': [57, 22, 118, 85] }, why: 'the third company wins with ten cities' },
    ],
    shots: [3300, 3400, 3500, 4612, 4700, 4800, 4900],
    async build(play) {
      await play.waitFor((s) => s['kc.step'] >= 2, { every: 10, limit: 9000, what: 'step 2' });
      await play.mark('step 2');
      await play.waitFor((s) => s['kc.step'] >= 3, { every: 2, limit: 9000, what: 'step 3' });
      await play.mark('step 3');
      await play.waitFor((s) => s['kc.over'], { every: 2, limit: 9000, what: 'the end' });
      await play.mark('over');
      await play.wait(300);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts and the HUD stay put; the
// pieces are followed by the engine's screen tracking (watched, below)
export const targets = {
  mapList: { box: [100, 225, 390, 440] },      // the setup card's maps and Begin
  setupInfo: { box: [345, 12, 1230, 168] },    // the setup card's text: the map, its regions
  map: { box: [452, 248, 1016, 496] },
  howToPlay: { box: [1045, 1030, 192, 44] },   // the prompt bar's "how to play"
  phaseLine: { box: [20, 202, 840, 34] },      // round, step and what is happening now
  infoLine: { box: [210, 150, 1500, 46] },     // whose turn it is and what the cursor offers
  auctionLine: { box: [540, 120, 850, 36] },   // the auction under way
  panels: { box: [444, 12, 1026, 106] },
  panelAmber: { box: [515, 12, 437, 94] },
  orderCobalt: { box: [1268, 70, 200, 38] },   // "2nd in order"
  marketNow: { box: [160, 280, 352, 82] },
  marketLater: { box: [128, 398, 348, 88] },
  bigCard: { box: [972, 274, 552, 546] },
  bigNumber: { box: [1162, 315, 173, 87] },
  bigFuel: { box: [1177, 427, 143, 68] },
  bigHouse: { box: [1162, 505, 173, 68] },
  bidRow: { box: [350, 740, 1235, 70] },
  fuel: { box: [1345, 205, 495, 335] },
  garbageRow: { box: [1436, 378, 380, 74] },
  powerLabels: { box: [436, 956, 1048, 50] },
  linkCosts: { box: [520, 405, 140, 100] },   // the link costs shown around it
  stepBanner: { box: [370, 248, 1190, 56] },  // a step's banner over the map
  resultPanel: { box: [430, 298, 1070, 500] }, // the result at the end
  // pieces, followed frame by frame (screen tracking)
  cursor: watched('Marker', 4), ghost: watched('GhostHouse', 4), plant5: watched('Plant2'), plant6: watched('Plant3'), plant7: watched('Plant4'),
  houseSanJose: watched('House7_0', 6), sanJoseSpot: watched('City8', 6), garbage1: watched('Stored25', 4), garbage2: watched('Stored26', 4),
  garbage3: watched('Stored27', 4), flyer1: watched('Flyer', 4), flyer2: watched('Flyer2', 4), flyer3: watched('Flyer3', 4),
  houseDallas: watched('House5_0', 6), houseLubbock: watched('House24_0', 6), trayAmberPiece: watched('Tray'),
  garbage: { union: ['garbage1', 'garbage2', 'garbage3'] }, // Amber's three garbage, once they sit in her tray
  flyers: { union: ['flyer1', 'flyer2', 'flyer3'] },          // fuel pieces in flight
  cobaltHouses: { union: ['houseLubbock', 'houseDallas'] },
  // what the zooms frame (the view eases onto these and pans between them)
  zMapList: { box: [100, 225, 390, 440] },
  zMarket: { box: [120, 240, 420, 260] },     // both rows of the plant market
  zFuel: { box: [1345, 205, 495, 335] },
  zPanels: { box: [430, 0, 1060, 140] },
  zTrays: { box: [370, 760, 1180, 300] },
  zTrayAmber: { box: [380, 760, 570, 300] },
  zWest: { box: [540, 400, 440, 140] },       // San Jose to Dallas: the first houses
  zPower: { box: [430, 330, 1060, 680] },      // the houses and the power labels under the map
  zPromptBar: { box: [900, 1000, 480, 80] },
  zPhase: { box: [0, 150, 900, 220] },       // the round's line and the market under it
  zSteps: { box: [370, 248, 1190, 300] },
};

// A zoom that holds to the end of its scene: the next zoom of the scene takes over from it (a pan), and the last one
// eases back out as the scene ends. It takes a target name or
// a zoom spec ({ target, scale }).
const hold = (target, at) => ({ ...(target.target ? target : { target }), until: 'scene', ...(at !== undefined ? { at } : {}) });

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Kilowatt Country.', say: 'Welcome to Kilo-watt Country.' },
    { text: 'You run a power company, and your job is to light up the cities of a real country.' },
  ] },
  { id: 'map', clip: { capture: 'main', from: 3 }, lines: [
    { text: 'First, pick a map. There are seven, from the United States to the Balkans, each with thirty real cities.', ring: 'mapList', zoom: hold('zMapList') },
    { text: 'With two companies, three of the five regions are in play. The dark ones sit out this game.', ring: 'map', zoom: hold('map'), caption: 'top' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 772 }, caption: 'top', lines: [
    { text: 'Each round, you buy power plants, buy fuel for them, and build houses in cities.' },
    { text: 'When a company reaches the city goal, that round is the last, and the company that lights the most cities is the winner.' },
    { text: 'This card is always there under how to play.', ring: { target: 'howToPlay', at: 0.6 }, zoom: hold('zPromptBar') },
  ] },
  { id: 'table', clip: { capture: 'main', from: 1701 }, lines: [
    { text: 'Here is the table. The map is in the middle. Cities are the round spots, and the lines between them are links.',
      ring: [{ target: 'map', for: 2.4 }, { target: 'sanJoseSpot', at: 2.8 }], zoom: hold('map', 1.6) },
    { text: 'On the left are the plants for sale. The front row can be bought now. The row behind it comes later.',
      ring: [{ target: 'marketNow', at: 1.6, for: 2.4 }, { target: 'marketLater', at: 4.0 }], zoom: hold('zMarket') },
    { text: 'On the right is the fuel market: wood, oil, garbage and uranium.', ring: 'fuel', zoom: hold('zFuel') },
    { text: 'Each company has a panel at the top, with its money, its cities, and its place in the turn order.', ring: 'panels', zoom: hold('zPanels') },
    { text: 'And the plants you own sit in your tray along the near edge.', ring: 'trayAmberPiece', zoom: hold('zTrays'), caption: 'top' },
  ] },
  { id: 'card', clip: { capture: 'main', from: 3368 }, caption: 'top', lines: [
    { text: 'Let\'s read a plant card. The big number is the plant\'s number, and also its opening bid.', zoom: { target: 'bigCard', scale: 1.3 }, ring: { target: 'bigNumber', at: 1.4 } },
    { text: 'The middle shows the fuel it burns each round. This one burns two wood or oil.', zoom: { target: 'bigCard', scale: 1.3 }, ring: 'bigFuel' },
    { text: 'The house at the bottom shows how many cities it can light.', zoom: { target: 'bigCard', scale: 1.3 }, ring: 'bigHouse' },
  ] },
  // game frame = 4253 + 60 t: the cursor hops along the market at 4517 and 4577 and opens plant 6 at 4649; Cobalt takes
  // plant 6 at 5628 (it slides to Cobalt's tray); plant 7 slides up to the front row, and into Amber's tray at 5793
  { id: 'auction', clip: { capture: 'main', from: 4253, to: 5846 }, lines: [
    { text: 'Every round has four parts. First, plants.', ring: 'phaseLine', zoom: hold('zPhase') },
    { text: 'On your turn, move to a plant and confirm to put it up for auction.', ring: 'cursor', zoom: hold('zMarket') },
    { text: 'Then everyone still in raises the bid or drops out. The last one in pays and takes the plant.',
      ring: { target: 'bidRow', at: 0.8 }, zoom: hold({ target: 'bidRow', scale: 1.1 }), caption: 'top' },
    { text: 'Each company buys one plant each round at most, and can own three.', ring: 'trayAmberPiece', zoom: hold('zTrays'), caption: 'top' },
    { text: 'Cobalt bid eleven dollars for plant six. That is more than we want to pay, so we drop out.',
      ring: [{ target: 'plant6', for: 4.8 }], zoom: hold('zMarket') },
    { text: 'Then we open an auction on plant seven, and this time nobody outbids us.',
      ring: { target: 'plant7', until: 'scene' }, zoom: [hold('zMarket'), hold('zTrayAmber', 1.4)] },
  ] },
  // game frame = 5846 + 60 t: Cobalt's fuel flies at 5896; Amber's three garbage fly at 6820 and land by 6870
  { id: 'fuel', clip: { capture: 'main', from: 5846 }, lines: [
    { text: 'Second, fuel. The company last in turn order buys first.', ring: 'orderCobalt', zoom: hold('zPanels') },
    { text: 'Each fuel fills its track from the expensive end. The cheapest cube left sets the price, so prices climb as a fuel runs short.', ring: 'fuel', zoom: hold('zFuel') },
    { text: 'A plant stores up to twice what it burns. Plant seven burns three garbage, so we buy three: enough for one round.',
      ring: [{ target: 'garbageRow', for: 2.8 }, { target: 'flyers', at: 2.95, for: 0.9 }, { target: 'garbage', at: 4.0 }],
      zoom: hold('zTrayAmber', 2.7), caption: 'top' },
  ] },
  // game frame = 7090 + 60 t: Cobalt's houses drop into Lubbock at 7121 and Dallas at 7163; the see-through house waits
  // on San Jose from 7204; Amber's house drops there at 8269
  { id: 'build', clip: { capture: 'main', from: 7090 }, lines: [
    { text: 'Third, build. Again, the last in turn order goes first.', ring: ['houseLubbock', { target: 'houseDallas', at: 1.2 }], zoom: hold('zWest', -0.3) },
    { text: 'Your first house costs just the house: ten dollars here.', ring: 'ghost' },
    { text: 'Every house after that also pays for the links back to your network. Each link shows its cost.', ring: 'linkCosts' },
    { text: 'For now, each city has room for one company. Step two makes room for two, and step three for three.',
      ring: [{ target: 'sanJoseSpot', for: 5.6 }, { target: 'houseSanJose', at: 5.8, until: 'scene' }] },
  ] },
  // at half speed (game frame = 8328 + 30 t): the power labels stay up for the first line
  { id: 'power', clip: { capture: 'main', from: 8328, speed: 0.5 }, lines: [
    { text: 'Fourth, power. Your plants burn their fuel and light your cities, and every city lit pays you.',
      ring: ['houseSanJose', 'houseLubbock', 'houseDallas', { target: 'powerLabels', at: 1.2, for: 3.4 }], zoom: hold('zPower'), caption: 'top' },
    { text: 'Then the fuel market refills a little, and a new round begins.', ring: 'fuel', zoom: hold('zFuel') },
    { text: 'The company with the most cities goes first in the auction, but buys fuel and builds last.', ring: 'panels', zoom: hold('zPanels') },
  ] },
  { id: 'steps', clip: { capture: 'ending', from: 3300 }, lines: [
    { text: 'As the map fills up, the game moves to step two, then step three, and bigger plants come up for sale.',
      ring: { target: 'stepBanner', at: 1.2 }, zoom: hold('zSteps', 0.4), caption: 'top' },
  ] },
  { id: 'gameover', clip: { capture: 'ending', from: 4612 }, lines: [
    { text: 'When a company reaches the city goal, the game ends after that round. The most cities lit wins, and a tie goes to the most money.',
      ring: { target: 'resultPanel', at: 2.4 }, zoom: hold('resultPanel', 1.6) },
  ] },
  // game frame = 9295 + 60 t
  { id: 'tips', clip: { capture: 'main', from: 9295 }, lines: [
    { text: 'A few tips. Don\'t overpay for your first plant. You need money left for fuel and houses.', ring: 'marketNow', zoom: hold('zMarket') },
    { text: 'Watch the fuel prices. A plant that burns a cheap fuel saves you money every round.', ring: 'fuel', zoom: hold('zFuel') },
    { text: 'And build where links are cheap, before another company takes the cities you want.',
      ring: { target: 'cobaltHouses', at: 1.6 }, zoom: hold('map') },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to light up the country. Have fun!' },
  ] },
];
