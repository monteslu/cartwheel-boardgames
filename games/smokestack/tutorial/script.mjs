// Smokestack's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'smokestack',
  title: 'Smokestack',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e07b2a',
  tagline: 'Lay track across a river valley and haul goods to the cities that want them.',
};

const LOG = ['rl.round', 'rl.phase', 'rl.turn', 'rl.help', 'rl.decisions', 'rl.pad_moves', 'rl.cpu_moves', 'rl.score', 'rl.trains_run',
  'rl.tiles_landed', 'rl.target', 'rl.games_done', 'rl.winner'];
const PH = { BID: 0, ACTION: 1, FREIGHT: 2, BUILD: 3, EXIT: 4, TOWN: 5, COLOR: 6, HAUL: 7, ROUTE: 8, PAYOUT: 9, PRODUCE: 10, OVER: 11 };

// Where the board's places stand on the screen (the camera never moves): the table plane (hex axial q, r with a hex
// of size 1) to the 1280x720 canvas the cursor reports in rl.target_px, fitted to the centres of eight settlements
// of the two-player valley (Lower Vale) on a frame of the current build (the camera frames the map closer than it did).
const H = [55.901254, -20.966069, 426.13601, -0.44075899, 35.545142, 220.94001, -0.0011282197, -0.021550208];
const S3 = Math.sqrt(3);
const plane = (q, r) => [S3 * (q + r / 2), 1.5 * r];
const screen = ([x, y]) => { const w = H[6] * x + H[7] * y + 1; return [(H[0] * x + H[1] * y + H[2]) / w / 1.5, (H[3] * x + H[4] * y + H[5]) / w / 1.5]; };
const mix = (a, b, k) => [a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k];
// hexes of Lower Vale by (q, r); a start site sits 0.35 of the way from the tile's hex toward the settlement, an
// exit site 0.41 of the way toward the hex the tile leaves for, a good 0.58 hex nearer the camera than its city
const startSite = (tile, set) => screen(mix(plane(...tile), plane(...set), 0.35));
const exitSite = (tile, next) => screen(mix(plane(...tile), plane(...next), 0.41));
const DIRS = [[1, 0], [1, -1], [0, -1], [-1, 0], [-1, 1], [0, 1]];
const around = (h) => DIRS.map(([dq, dr]) => [h[0] + dq, h[1] + dr]);
const same = (a, b) => a[0] === b[0] && a[1] === b[1];
const exitRivals = (tile, next) => around(tile).filter((n) => !same(n, next)).map((n) => exitSite(tile, n));
const startRivals = (tile, set) => around(set).filter((n) => !same(n, tile)).map((n) => startSite(n, set));
const goodSite = (city, slot) => { const [x, y] = plane(...city); return screen([x + 2 * (-0.255 + 0.17 * slot), y + 0.58]); };
const citySite = (city) => screen(plane(...city));
const PLAQUE_Y = 547;
const plaque = (i, n) => [466.5 + (i - (n - 1) / 2 + 0.5) * 141.5, PLAQUE_Y];
const TAMWELL = [-1, 2], WICKGATE = [-1, 5];
const ROUTE = [[0, 2], [0, 3], [-1, 4]]; // the person's first link: Tamwell, two hill tiles, a plain tile, Wickgate

// Each gameplay scene's length in seconds (timing.json from tools/tutorial/tts.mjs): the person's presses are timed to the
// narration with these, so a change to the narration means building the pad schedule again
const NARR = { goal: 11.36, table: 18.71, bid: 17.98, jobs: 16.69, build: 29.73, share: 17.04, haul: 35.35, income: 8.75, tips: 11.22 };
const G0 = 30; // the how-to-play card is up from frame 7
const SCENE = {};
{ let f = G0; for (const [k, d] of Object.entries(NARR)) { SCENE[k] = f; f += Math.round(d * 60); } SCENE.end = f; }
// the job cards as the narration names them: [card, seconds into the jobs scene]
const JOB_STEPS = [[0, 3.0], [1, 4.9], [2, 7.1], [3, 9.3], [4, 11.2], [5, 13.0]];

// The pieces the highlights follow: the engine boxes these nodes on the picture at every frame (screen watch, into the
// debug field screen.box, 8 numbers a node). Numbered nodes are slots: in this match the board's first five tiles are the
// person's link (Tile, Tile2, Tile3, laid Tamwell to Wickgate) and the computer's (Tile4, Tile5), none torn up; Good21 and
// Good22 are Tamwell's first two goods (settlement 5, four slots each), Good5 and Good6 Wickgate's (settlement 1); City6
// is Tamwell, City2 Wickgate, City5 Pellmoor, City4 Holgate (the board builds settlements in map order). A tile's node is
// made as it is laid, and a watch names nodes that exist: until then its slot watches the large valley's board, which is
// hidden in a two-player game (so its box has the visible flag off), and the watch starts again just after each tile
// appears (TILE_AT: five frames after a replay of this schedule saw rl.tiles_shown step to 1..5).
const B = 'World/BoardSmall/';
const WATCH = [['tile1', B + 'Tile'], ['tile2', B + 'Tile2'], ['tile3', B + 'Tile3'], ['tile4', B + 'Tile4'], ['tile5', B + 'Tile5'],
  ['goodT1', B + 'Good21'], ['goodT2', B + 'Good22'], ['goodW1', B + 'Good5'], ['goodW2', B + 'Good6'],
  ['loco', 'World/Train'], ['wagon', 'World/Wagon'], ['marker', 'World/Marker'],
  ['tamwell', B + 'City6'], ['wickgate', B + 'City2'], ['pellmoor', B + 'City5'], ['holgate', B + 'City4']];
const TILE_AT = [4660, 4980, 6350, 6540, 6625];
const watchCmd = (tiles = 0) => 'screen watch ' + WATCH.map(([k, n], i) => (i < 5 && i >= tiles ? 'World/BoardLarge' : n)).join(' ');
const watched = (name, extra = {}) => ({ source: { field: 'screen.box', index: 8 * WATCH.findIndex(([n]) => n === name) }, ...extra });

export const captures = {
  // A person (Ember) on one pad against a Normal computer (Tide) on the two-player valley: the how-to-play card,
  // then round 1 choice by choice (the auction, a job, a link of three tiles with a share issued on the way, two
  // goods hauled over it) and the start of round 2. The person's cursor walks to each choice the way a pad does.
  main: {
    app: 'smokestack',
    seed: 1,
    env: { SMOKESTACK_SEATS: 'p,c1', SMOKESTACK_SEED: '3' },
    log: LOG,
    commands: [watchCmd(0)],
    commandsAt: TILE_AT.map((f, i) => [f, watchCmd(i + 1)]),
    frames: 10040,
    // the pad schedule scenario.mjs build wrote from build() below (frames are game frames from the load)
    pad: [[688, 'south'], [2525, 'right'], [2651, 'south'], [3094, 'up'], [3111, 'up'], [3128, 'up'], [3145, 'up'], [3162, 'up'], [3208, 'down'], [3340, 'down'], [3472, 'down'], [3586, 'down'], [3694, 'down'], [3832, 'south'], [3975, 'left'], [3996, 'left'], [4017, 'left'], [4038, 'left'], [4059, 'left'], [4080, 'left'], [4101, 'left'], [4122, 'left'], [4143, 'left'], [4164, 'left'], [4185, 'up'], [4206, 'up'], [4227, 'left'], [4248, 'left'], [4269, 'down'], [4491, 'south'], [4575, 'down'], [4653, 'south'], [4851, 'down'], [4872, 'left'], [4893, 'left'], [4971, 'south'], [5819, 'down'], [5840, 'right'], [5861, 'right'], [5975, 'south'], [6245, 'up'], [6266, 'down'], [6341, 'south'], [6425, 'south'], [7315, 'south'], [7381, 'south'], [8161, 'south'], [8485, 'left'], [8575, 'south'], [8635, 'south'], [8737, 'right'], [8797, 'south']],
    expect: [
      { frame: 2700, state: { 'rl.phase': PH.ACTION, 'rl.turn': 0 }, why: 'the person won the auction for $1 and picks a job first' },
      { frame: 4000, state: { 'rl.phase': PH.BUILD, 'rl.turn': 0 }, why: 'the person builds first' },
      { frame: 6450, state: { 'rl.score': (v) => v[0] === 3, 'rl.tiles_landed': 3 }, why: 'one finished link (2), $9 (2), one share (-1)' },
      { frame: 8830, state: { 'rl.trains_run': 2 }, why: 'two goods hauled' },
      { frame: 10040, state: { 'rl.round': 2, 'rl.phase': PH.BID, 'rl.score': (v) => v[0] === 4, 'rl.pad_moves': 14 }, why: 'round 2 begins, the point taken' },
    ],
    shots: [2670],
    async build(play) {
      const st = () => play.state();
      const now = async () => (await st())['cw.frame'];
      const mine = (s) => s['rl.turn'] === 0 && !s['rl.help'];
      const dist = (s, g) => Math.hypot(s['rl.target_px'][0] - g[0], s['rl.target_px'][1] - g[1]);
      const late = [];
      // a press at frame `at` (as soon as possible, and noted, when that frame has passed)
      async function tapAt(at, b, settle = 4) {
        const f = await now();
        if (at < f + 1) { late.push(`${b} wanted ${at}, at ${f + 1}`); at = f + 1; }
        await play.tap(b, { after: at - f, settle });
      }
      // walk the cursor to the place at `goal` (canvas px), one hop every `gap` frames, starting at frame `from`: it is
      // there when `goal` is the nearest of it and its `rivals` (the places next to it) to where the cursor stands
      const at = (s, goal, rivals) => dist(s, goal) < 40 && rivals.every((r) => dist(s, r) > dist(s, goal));
      async function walk(goal, { rivals = [], gap = 14, from = 0, what = 'a place' } = {}) {
        const V = { right: [1, 0], left: [-1, 0], down: [0, 1], up: [0, -1] };
        const tried = new Map(), trail = [];
        let s = await st(), first = true;
        for (let i = 0; i < 24 && !at(s, goal, rivals); i++) {
          const [x, y] = s['rl.target_px'], t = s['rl.target'];
          if (!tried.has(t)) tried.set(t, new Set());
          const gx = goal[0] - x, gy = goal[1] - y, gl = Math.hypot(gx, gy) || 1;
          const order = Object.keys(V).sort((p, q) => (V[q][0] * gx + V[q][1] * gy) - (V[p][0] * gx + V[p][1] * gy));
          const b = order.find((o) => !tried.get(t).has(o) && V[o][0] * gx / gl + V[o][1] * gy / gl > -0.2) || order.find((o) => !tried.get(t).has(o));
          if (!b) break;
          tried.get(t).add(b);
          await tapAt(first ? Math.max(from, s['cw.frame'] + 1) : s['cw.frame'] + gap, b);
          first = false;
          s = await st();
          trail.push(`${b}->${s['rl.target']}@${s['rl.target_px']}`);
        }
        console.log(`  walk ${what}: goal ${goal.map(Math.round)}: ${trail.join(' ') || '(there)'} by frame ${s['cw.frame']}`);
        if (!at(s, goal, rivals)) throw new Error(`build: the cursor did not reach ${what} (${JSON.stringify(goal.map(Math.round))}, at ${JSON.stringify(s['rl.target_px'])}, target ${s['rl.target']})`);
        return s;
      }
      async function confirmAt(when, want, what) {
        const before = await st();
        await tapAt(when, 'south', 12);
        const s = await st();
        if (s['rl.decisions'] <= before['rl.decisions']) throw new Error(`build: ${what}: confirm played nothing (phase ${s['rl.phase']})`);
        if (want !== undefined && s['rl.phase'] !== want) throw new Error(`build: after ${what} the phase is ${s['rl.phase']}, want ${want}`);
        await play.mark(what);
        return s;
      }
      const myTurn = (what, pred = () => true) => play.waitFor((s) => mine(s) && pred(s), { every: 2, what });
      const T = (id, sec) => SCENE[id] + Math.round(sec * 60);

      // goal: the how-to-play card, closed just before the table scene
      await play.waitFor((s) => s['rl.help'] === 1, { every: 2, what: 'the how-to-play card' });
      if ((await now()) > SCENE.goal) throw new Error('build: the card came after the goal scene starts');
      await play.until(SCENE.goal); await play.mark('scene goal');
      await tapAt(T('table', -0.4), 'south', 2);
      await play.until(SCENE.table); await play.mark('scene table');
      // the auction: raise 1 as the line about it begins; the computer drops out
      await myTurn('the first bid', (x) => x['rl.phase'] === PH.BID);
      await play.until(SCENE.bid); await play.mark('scene bid');
      await walk(plaque(1, 4), { from: T('bid', 11.5), what: 'Raise 1' });
      await confirmAt(T('bid', 13.6), undefined, 'raise 1');
      await play.waitFor((x) => x['rl.phase'] !== PH.BID, { every: 2, what: 'the auction to end' });
      await play.mark('auction over');
      if ((await st())['rl.turn'] !== 0) throw new Error('build: the person did not win the auction');
      // the jobs: the cursor steps down the cards as the narration names them, then takes Lead Shipper
      await myTurn('the job', (x) => x['rl.phase'] === PH.ACTION);
      await play.until(SCENE.jobs); await play.mark('scene jobs');
      const card = async (k, sec) => {
        const s = await st();
        if (s['rl.target'] === k) return;
        await tapAt(T('jobs', sec), s['rl.target'] < k ? 'down' : 'up');
        for (let i = 0; i < 6 && (await st())['rl.target'] !== k; i++) await tapAt((await now()) + 10, (await st())['rl.target'] < k ? 'down' : 'up');
        if ((await st())['rl.target'] !== k) throw new Error(`build: the cursor did not reach job card ${k}`);
      };
      for (const [k, sec] of JOB_STEPS) await card(6 + k, sec);
      await confirmAt(T('jobs', 15.3), undefined, 'Lead Shipper');
      // building: Tamwell to Wickgate, two hill tiles and a plain one
      await myTurn('the build', (x) => x['rl.phase'] === PH.BUILD);
      await play.until(SCENE.build); await play.mark('scene build');
      await walk(startSite(ROUTE[0], TAMWELL), { rivals: startRivals(ROUTE[0], TAMWELL), from: T('build', 1.0), what: 'the edge out of Tamwell' });
      await confirmAt(T('build', 9.6), PH.EXIT, 'start the link');
      await walk(exitSite(ROUTE[0], ROUTE[1]), { rivals: exitRivals(ROUTE[0], ROUTE[1]), from: T('build', 11.0), what: 'the first exit' });
      await confirmAt(T('build', 12.3), PH.BUILD, 'tile 1');
      await walk(exitSite(ROUTE[1], ROUTE[2]), { rivals: exitRivals(ROUTE[1], ROUTE[2]), from: T('build', 15.6), what: 'the second exit' });
      await confirmAt(T('build', 17.6), PH.BUILD, 'tile 2');
      // the share, the last tile, the end of building
      await play.until(SCENE.share); await play.mark('scene share');
      await walk(plaque(1, 3), { from: T('share', 2.0), what: 'Issue share' });
      await confirmAt(T('share', 4.6), PH.BUILD, 'share');
      await walk(exitSite(ROUTE[2], WICKGATE), { rivals: exitRivals(ROUTE[2], WICKGATE), from: T('share', 9.1), what: 'the last exit' });
      await confirmAt(T('share', 10.7), PH.BUILD, 'tile 3');
      await walk(plaque(0, 3), { from: T('share', 11.5), what: 'End building' });
      await confirmAt(T('share', 12.1), undefined, 'end building');
      // hauling
      await myTurn('the first haul', (x) => x['rl.phase'] === PH.HAUL);
      await play.mark('haul 1 ready');
      await play.until(SCENE.haul); await play.mark('scene haul');
      await walk(goodSite(TAMWELL, 0), { rivals: [goodSite(TAMWELL, 1)], from: T('haul', 7.6), what: "Tamwell's red good" });
      await confirmAt(T('haul', 9.9), PH.ROUTE, 'pick the red good');
      await walk(citySite(WICKGATE), { from: T('haul', 10.4), what: 'Wickgate' });
      await confirmAt(T('haul', 11.0), PH.PAYOUT, 'haul it to Wickgate');
      await walk(plaque(0, 2), { from: T('haul', 13.0), what: 'As income' });
      await confirmAt(T('haul', 24.0), PH.HAUL, 'as income');
      await myTurn('the second haul', (x) => x['rl.phase'] === PH.HAUL);
      await play.mark('haul 2 ready');
      await walk(goodSite(WICKGATE, 0), { rivals: [goodSite(WICKGATE, 1)], from: T('haul', 29.4), what: "Wickgate's blue good" });
      await confirmAt(T('haul', 30.9), PH.ROUTE, 'pick the blue good');
      await walk(citySite(TAMWELL), { from: T('haul', 31.4), what: 'Tamwell' });
      await confirmAt(T('haul', 31.9), PH.PAYOUT, 'haul it to Tamwell');
      await walk(plaque(1, 2), { from: T('haul', 33.6), what: 'As points' });
      await confirmAt(T('haul', 34.6), undefined, 'as points');
      // income, new goods, round 2; then the tips over the new round's auction
      await play.until(SCENE.income); await play.mark('scene income');
      await play.waitFor((x) => x['rl.round'] === 2, { every: 2, what: 'round 2' });
      await play.mark('round 2');
      await play.until(SCENE.tips); await play.mark('scene tips');
      await play.until(SCENE.end); await play.mark('the end');
      if (late.length) console.log(`LATE presses: ${late.join('; ')}`);
    },
  },
  // The end of a game: two computers (Normal and Hard) with short beats on the same valley, to the final count
  ending: {
    app: 'smokestack',
    seed: 1,
    env: { SMOKESTACK_SEATS: 'c1,c2', SMOKESTACK_SEED: '7', SMOKESTACK_FAST: '1' },
    log: ['rl.round', 'rl.phase', 'rl.games_done', 'rl.winner', 'rl.score'],
    commands: [watchCmd(0)],
    frames: 1700,
    pad: [],
    controlEnv: { SMOKESTACK_SEED: '8' }, // another seed deals another game, which must miss the expect entries
    expect: [
      { frame: 700, state: { 'rl.round': 8, 'rl.games_done': 0 }, why: 'the last round is under way' },
      { frame: 1700, state: { 'rl.games_done': 1, 'rl.phase': PH.OVER, 'rl.winner': 0, 'rl.score': (v) => v[0] === 55 && v[1] === 48 }, why: 'the game ends, Ember 55 to 48' },
    ],
    shots: [1200],
  },
};

// Pieces follow their nodes (watched above; the box after each is where it stands when the sidecar has none). The HUD
// is drawn directly, so its parts are fixed boxes [x, y, w, h] in the 1920x1080 frame (the camera never moves).
export const targets = {
  helpCard: { box: [384, 173, 1152, 756] },
  tamwell: watched('tamwell', { box: [217, 243, 169, 135] }),     // a blue city, where the person's link starts
  wickgate: watched('wickgate', { box: [324, 496, 182, 160] }),   // a red city, where it ends
  pellmoor: watched('pellmoor', { box: [911, 320, 123, 143] }),
  holgate: watched('holgate', { box: [1307, 496, 171, 160] }),
  fenby: { box: [275, 440, 140, 118] },         // the four towns (they never move; centred where the board's fit puts them)
  rookholm: { box: [572, 428, 144, 127] },
  wickford: { box: [1103, 429, 136, 127] },
  ellmoor: { box: [1030, 197, 115, 104] },
  goodT1: watched('goodT1', { pad: 8 }), goodT2: watched('goodT2', { pad: 8 }),
  goodW1: watched('goodW1', { pad: 8 }), goodW2: watched('goodW2', { pad: 8 }),
  goodsTamwell: { union: ['goodT1', 'goodT2'], box: [340, 352, 86, 50] },
  goodsWickgate: { union: ['goodW1', 'goodW2'], box: [446, 592, 86, 50] },
  tile1: watched('tile1'), tile2: watched('tile2'), tile3: watched('tile3'), tile4: watched('tile4'), tile5: watched('tile5'),
  loco: watched('loco', { pad: 10 }), wagon: watched('wagon', { pad: 10 }),
  train: { union: ['loco', 'wagon'] },  // the train on its run: the locomotive and its wagon with the good
  marker: watched('marker', { pad: 22 }),       // the cursor's ring on the board
  panelEmber: { box: [30, 20, 740, 135] },
  emberMoney: { box: [60, 72, 150, 84] },
  emberPoints: { box: [232, 72, 166, 84] },
  emberIncome: { box: [576, 28, 186, 46] },
  emberCash: { box: [56, 66, 160, 92] },        // money and what it earns each round
  emberShares: { box: [400, 28, 126, 46] },
  tideEngine: { box: [1312, 82, 210, 66] },
  roundInfo: { box: [1618, 16, 292, 130] },
  bidRow: { box: [380, 790, 848, 70] },
  dropOut: { box: [380, 790, 216, 70] },
  raise1: { box: [644, 788, 166, 66] },
  jobColumn: { box: [1397, 180, 398, 664] },
  trackGang: { box: [1406, 178, 218, 80] },
  charter: { box: [1410, 260, 228, 84] },
  newEngine: { box: [1438, 350, 240, 90] },
  freight: { box: [1459, 450, 250, 96] },
  leadBuilder: { box: [1491, 569, 250, 98] },
  leadShipper: { box: [1523, 691, 260, 154] },
  emberLink: { union: ['tile1', 'tile2', 'tile3'], box: [330, 288, 180, 262] }, // the person's link as its tiles land
  tideLinks: { union: ['tile4', 'tile5'], box: [1160, 330, 235, 230] },
  issueShare: { box: [714, 790, 188, 62] },
  asIncome: { box: [646, 788, 164, 62] },
  asPoints: { box: [824, 792, 184, 58] },
  winner: { box: [779, 250, 373, 110] },         // the final count's table
  linksCol: { box: [905, 352, 112, 180] },
  moneyCol: { box: [1022, 352, 108, 180] },
  sharesCol: { box: [1133, 352, 98, 180] },
  totalCol: { box: [1248, 352, 98, 180] },
};

const clip = (id) => ({ capture: 'main', from: SCENE[id] });
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Smokestack.' },
    { text: 'Lay track across a river valley, and haul goods to the cities that want them.' },
  ] },
  { id: 'goal', clip: clip('goal'), caption: 'top', lines: [
    { text: 'This card sums up the rules, and you can open it again from the pause menu.', ring: { target: 'helpCard', at: 0.3 } },
    { text: 'Two players play eight rounds, three play seven, and four play six. The most points wins.' },
  ] },
  { id: 'table', clip: clip('table'), lines: [
    { text: 'Cities have colored roofs, and each one wants goods of its own color.', ring: ['tamwell', 'wickgate', 'pellmoor', 'holgate'] },
    { text: 'Towns want nothing, but trains can pass through them.', ring: ['fenby', 'rookholm', 'wickford', 'ellmoor'] },
    { text: 'Goods are the little cubes in each city.', ring: ['goodsTamwell', 'goodsWickgate'] },
    { text: 'Your panel shows your money, your points, what you earn each round, and your engine.', ring: 'panelEmber' },
    { text: 'The round, and what is happening now, are at the top right.', ring: 'roundInfo' },
  ] },
  { id: 'bid', clip: clip('bid'), caption: 'top', lines: [
    { text: 'Each round has five parts. First, bid for first place.', ring: { target: 'roundInfo', at: 2.0 } },
    { text: 'Raise the bid or drop out. The last one bidding goes first and pays.', ring: 'bidRow' },
    { text: 'Nobody else pays, and the first to drop out goes last.', ring: { target: 'dropOut', at: 2.0 } },
    { text: 'We raise by one, the computer drops out, so we go first and pay the bid.', ring: [{ target: 'raise1', for: 0.9 }, { target: 'emberMoney', at: 1.5 }], caption: 'bottom' },
  ] },
  { id: 'jobs', clip: clip('jobs'), lines: [
    { text: 'Second, each player takes a job.', ring: 'jobColumn' },
    { text: 'Track Gang lays an extra tile. Charter turns a town into a city. New Engine adds a car.', ring: [{ target: 'trackGang', for: 2.0 }, { target: 'charter', at: 2.0, for: 2.3 }, { target: 'newEngine', at: 4.3 }] },
    { text: 'Freight Office brings two new goods. Lead Builder builds first, and Lead Shipper hauls first.', ring: [{ target: 'freight', for: 2.0 }, { target: 'leadBuilder', at: 2.0, for: 1.7 }, { target: 'leadShipper', at: 3.7 }] },
    { text: 'We take Lead Shipper.', ring: 'leadShipper' },
  ] },
  { id: 'build', clip: clip('build'), caption: 'top', lines: [
    { text: 'Third, lay up to three tiles of track.', ring: 'roundInfo' },
    { text: 'Start at a lit edge beside a town or city, then turn each tile the way you want to go.', ring: { target: 'marker', at: 3.4 } },
    { text: 'We start from Tamwell, a blue city, and build toward Wickgate, a red city.', say: 'We start from Tamwell, a blue city, and build toward Wick-gate, a red city.', ring: [{ target: 'tamwell', at: 0.6 }, { target: 'wickgate', at: 2.7 }] },
    { text: 'A tile costs two dollars on open ground, three in a forest or over the river, and four in the hills.', ring: [{ target: 'tile1', at: 0.2, for: 3.2 }, { target: 'emberLink', at: 4.6 }, { target: 'emberMoney', at: 4.6 }] },
    { text: 'A link runs from one town or city to another, and it\'s yours once it reaches the far end.', ring: ['tamwell', 'wickgate'] },
    { text: 'An unfinished link must be continued next turn, or it\'s torn up.' },
  ] },
  { id: 'share', clip: clip('share'), caption: 'top', lines: [
    { text: 'Low on money? Under eight dollars, you can issue a share.', ring: [{ target: 'emberMoney', for: 2.0 }, { target: 'issueShare', at: 2.0 }] },
    { text: 'It pays five dollars now, but costs a dollar every round and a point at the end.', ring: [{ target: 'emberMoney', at: 0.4, for: 2.2 }, { target: 'emberShares', at: 0.4 }, { target: 'emberIncome', at: 2.6 }], caption: 'bottom' },
    { text: 'We issue one, and finish our link from Tamwell to Wickgate.', ring: { target: 'emberLink', at: 1.2 } },
    { text: 'Then the computer builds its links on the far side of the river.', ring: 'tideLinks' },
  ] },
  { id: 'haul', clip: clip('haul'), caption: 'top', lines: [
    { text: 'Fourth, hauling goods. Everyone gets two turns.', ring: 'roundInfo' },
    { text: 'A good rides over finished links to the first city of its color.', ring: 'emberLink' },
    { text: 'Tamwell has a red good. Our link ends at a red city, so our train takes it there.', ring: [{ target: 'goodT1', at: 0.3, for: 2.2 }, { target: 'wickgate', at: 2.5, for: 1.0 }, { target: 'train', at: 3.5, for: 3.0 }] },
    { text: 'Each link it uses pays its owner one. On your own link, take a point, or a dollar more every round.', ring: [{ target: 'emberLink', for: 3.5 }, { target: 'asPoints', at: 3.5 }, { target: 'asIncome', at: 4.4 }] },
    { text: 'If your good uses someone else\'s link, they score the point.', ring: 'tideLinks' },
    { text: 'Early on, income is the better deal.', ring: [{ target: 'asIncome', for: 1.1 }, { target: 'emberIncome', at: 1.4 }] },
    { text: 'The computer grows its engine. Each car lets a good travel one more link.', ring: { target: 'tideEngine', at: 0.5 }, caption: 'bottom' },
    { text: 'Our second turn brings a blue good back to Tamwell, and this time we take the point.', ring: [{ target: 'goodW1', at: 0.2, for: 1.7 }, { target: 'train', at: 2.0, for: 3.3 }, { target: 'emberPoints', at: 3.6 }] },
  ] },
  { id: 'income', clip: clip('income'), lines: [
    { text: 'Fifth, income: two dollars, plus your income, minus a dollar for each share.', ring: { target: 'emberCash', at: 1.0 } },
    { text: 'Then new goods appear, and the next round begins.', ring: { target: 'roundInfo', at: 1.4 } },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 900 }, lines: [
    { text: 'After the last round comes the final count.', ring: 'winner' },
    { text: 'Each finished link scores two points, every four dollars scores one, and each share takes one away. The most points wins.', ring: [{ target: 'linksCol', at: 0.6, for: 1.9 }, { target: 'moneyCol', at: 2.5, for: 1.9 }, { target: 'sharesCol', at: 4.4, for: 1.8 }, { target: 'totalCol', at: 6.2 }] },
  ] },
  { id: 'tips', clip: clip('tips'), lines: [
    { text: 'A tip: link cities that have goods for each other, so every delivery pays you.', ring: 'emberLink' },
    { text: 'Grow your engine to reach cities farther away.', ring: 'tideEngine' },
    { text: 'And only issue the shares you really need.', ring: 'emberShares' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to lay some track. Have fun!' },
  ] },
];
