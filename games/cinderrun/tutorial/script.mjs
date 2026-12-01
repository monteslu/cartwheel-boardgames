// Cinder Run's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'cinderrun',
  title: 'Cinder Run',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f07a2a',
  tagline: 'Three cars, three dice, one road, and it falls away behind you.',
  heardAs: { veer: ['vear', 'vere', 'veir'], wrecks: ['recs', 'rex'] },
};

const LOG = ['cr.phase', 'cr.turn', 'cr.round', 'cr.busy', 'cr.help', 'cr.cursor', 'cr.decisions', 'cr.cpu_moves', 'cr.pad_moves',
  'cr.points', 'cr.running', 'cr.homes', 'cr.wrecked', 'cr.lost', 'cr.scrolls', 'cr.rams', 'cr.shots', 'cr.pad_kinds', 'cr.last_kind',
  'cr.over', 'cr.winner'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.34, at: [0.6, 7.2] },
  table: { dur: 21.5, at: [0.6, 6.33, 12.08, 16.86] },
  turn: { dur: 33.08, at: [0.6, 4.61, 7.75, 14.62, 21.7, 28.52] },
  veer: { dur: 16.57, at: [0.6, 6.65, 12.97] },
  third: { dur: 12.84, at: [0.6, 4.92] },
};
const fr = (s) => Math.round(s * 60);

// The plan: every scene of the person's first turn runs on fixed frames, so the shots and expect entries fall on the
// moments the lines describe. The how-to card opens with the match; the goal scene runs over it.
const P = {};
P.goal = 60;
P.table = P.goal + fr(T.goal.dur);
P.turn = P.table + fr(T.table.dur);
P.veer = P.turn + fr(T.turn.dur);
P.third = P.veer + fr(T.veer.dur);
P.cpu = P.third + fr(T.third.dur);
P.close = P.table - 12; // confirm closes the how-to card as the goal scene ends
P.die = P.turn + fr(T.turn.at[2] + 5.0); // the first die chosen
P.car = P.turn + fr(T.turn.at[3] + 5.4); // its car
P.way = P.turn + fr(T.turn.at[5] - 0.6); // straight on
P.die2 = P.veer + fr(T.veer.at[0] + 1.0); // the second die and car, then a veer
P.car2 = P.veer + fr(T.veer.at[0] + 2.4);
P.way2 = P.veer + fr(T.veer.at[0] + 4.6);
P.die3 = P.third + fr(T.third.at[0] + 1.0); // the third die, its car and way (fire or hold after, as the cursor offers)
const FRAMES = 9600;

const DIE = 2, CAR = 3, PATH = 4, ATTACK = 5, ROCK = 7;
const K_VEER = 4;
const mine = (s) => s['cr.turn'] === 0 && !s['cr.busy'] && !s['cr.help'] && !s['cr.over'] && [DIE, CAR, PATH, ATTACK, ROCK].includes(s['cr.phase']);
const px = (s, t) => [s['cr.target_px'][2 * t], s['cr.target_px'][2 * t + 1]];

/** run to a planned frame; a plan already passed is a missed moment */
async function at(play, f, what) {
  const now = await play.now();
  if (f < now) throw new Error(`build: ${what} planned at frame ${f}, already at ${now}`);
  await play.until(f);
}
/** the person's choice at a planned frame (or as soon as the table is ready, when the drive before ran long) */
async function choose(play, f, phase, button = 'south') {
  const s = await play.waitFor((x) => mine(x) && (phase === undefined || x['cr.phase'] === phase), { every: 2, what: `the person's choice (phase ${phase})`, limit: 1500 });
  if (s['cw.frame'] < f - 4) await play.until(f - 4);
  await play.tap(button, { after: 4, settle: 8 });
}
/** walk the cursor with the d-pad to target t, toward it on the picture */
async function walkTo(play, t) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 20; n++) {
    if (s['cr.cursor'] === t) return s;
    const [cx, cy] = px(s, s['cr.cursor']), [wx, wy] = px(s, t), dx = wx - cx, dy = wy - cy;
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${s['cr.cursor']}:${x}`)) || order[0];
    tried.add(`${s['cr.cursor']}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 9 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${t} (at ${s['cr.cursor']})`);
}
/** one scene's steps: a failure marks the scene missed and the build carries on */
async function scene(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/** confirm whatever the cursor offers until the person's turn has passed (fire or hold included) */
async function finishTurn(play) {
  for (let n = 0; n < 12; n++) {
    const s = await play.waitFor((x) => mine(x) || x['cr.turn'] !== 0 || x['cr.over'], { every: 2, what: 'the rest of the turn', limit: 1500 });
    if (s['cr.turn'] !== 0 || s['cr.over']) return;
    await play.tap('south', { after: 20, settle: 8 });
  }
}

export const captures = {
  // One person (Ember) on one pad races a Normal computer crew (Tide), seed 7. The how-to card opens with the race and is
  // read over the goal scene. Then Ember's first turn waits on the narration: the first die goes to the car the cursor
  // offers, straight on; the second die's car veers; the third is confirmed as offered (and the Sting fires if a rival is
  // in range). Then the computer drives, and the two race on (the person confirming what the cursor offers) until the
  // road first falls away behind them.
  main: {
    app: 'cinderrun',
    seed: 1,
    env: { CINDERRUN_SEATS: 'p,c1', CINDERRUN_SEED: '7', CINDERRUN_IDLE: '0' },
    log: LOG,
    frames: FRAMES,
    pad: [[788, 'south'], [2855, 'south'], [3291, 'south'], [3765, 'south'], [4171, 'south'], [4255, 'south'], [4387, 'south'], [5165, 'south'], [5196, 'south'], [5227, 'south'], [6705, 'south'], [6740, 'south'], [6775, 'south'], [6846, 'south'], [6881, 'south'], [6916, 'south'], [6997, 'south'], [7032, 'south'], [7067, 'south'], [7116, 'south']],
    expect: [
      { frame: P.goal + 30, state: { 'cr.help': 1 }, why: 'the how-to card' },
      { frame: P.turn, state: { 'cr.help': 0, 'cr.turn': 0, 'cr.phase': DIE }, why: "Ember's first turn: the dice are rolled" },
      { frame: P.way - 30, state: { 'cr.phase': PATH, 'cr.pad_kinds': (v) => v[1] === 1 && v[2] === 1 }, why: 'a die and a car chosen; the way is next' },
      { frame: P.third, state: { 'cr.pad_kinds': (v) => v[3] >= 1 && v[4] >= 1 }, why: 'one car drove straight on, one veered' },
      { frame: FRAMES, state: { 'cr.scrolls': (v) => v >= 1, 'cr.decisions': (v) => v >= 12 }, why: 'the road fell away behind the race' },
    ],
    shots: [P.goal + 120, P.table + 120, P.turn + 60, P.die - 30, P.car - 20, P.way - 30, P.way + 60, P.way2 - 30, P.way2 + 70,
      P.third + 200, P.cpu + 120, ...Array.from({ length: 9 }, (_, k) => P.cpu + 400 + 400 * k)],
    async build(play) {
      // the how-to card opens with the race: the goal scene runs over it, and confirm closes it as the scene ends
      await scene(play, 'goal', async () => {
        await play.waitFor((x) => x['cr.help'] === 1, { every: 2, what: 'the how-to card', limit: 300 });
        await at(play, P.goal, 'the goal scene');
      });
      await play.mark('scene goal');
      await scene(play, 'card', async () => { await at(play, P.close - 4, 'the card closing'); await play.tap('south', { after: 4, settle: 6 }); });
      await at(play, P.table, 'the table scene'); await play.mark('scene table');
      await scene(play, 'turn start', async () => {
        await play.waitFor(mine, { every: 4, what: "Ember's first turn", limit: 1200 });
        await at(play, P.turn, 'the turn scene');
      });
      await play.mark('scene turn');
      // the first die: the biggest (as offered), the car furthest back (as offered), straight on (as offered)
      await scene(play, 'turn', async () => {
        await choose(play, P.die, DIE); await play.mark('die chosen');
        await choose(play, P.car, CAR); await play.mark('car chosen');
        await choose(play, P.way, PATH); await play.mark('drove');
        // a rival in range: fire as offered (the line after the drives explains it)
        const s = await play.waitFor((x) => mine(x) || x['cr.turn'] !== 0, { every: 2, what: 'after the drive', limit: 900 });
        if (s['cr.phase'] === ATTACK) { await play.tap('south', { after: 10, settle: 8 }); await play.mark('fired'); }
      });
      await scene(play, 'veer scene', async () => { await at(play, P.veer, 'the veer scene'); });
      await play.mark('scene veer');
      // the second die: as offered, then the cursor walks to a veer mark
      await scene(play, 'veer', async () => {
        await choose(play, P.die2, DIE);
        await choose(play, P.car2, CAR);
        const s = await play.waitFor((x) => mine(x) && x['cr.phase'] === PATH, { every: 2, what: 'the ways', limit: 600 });
        const veers = [];
        for (let t = 0; t < s['cr.target_kind'].length; t++) if (s['cr.target_kind'][t] === K_VEER) veers.push(t);
        if (!veers.length) throw new Error('no veer offered');
        await walkTo(play, veers[0]);
        await play.mark('on a veer');
        await choose(play, P.way2, PATH); await play.mark('veered');
        const s2 = await play.waitFor((x) => mine(x) || x['cr.turn'] !== 0, { every: 2, what: 'after the veer', limit: 900 });
        if (s2['cr.phase'] === ATTACK) { await play.tap('south', { after: 10, settle: 8 }); await play.mark('fired'); }
      });
      await scene(play, 'third scene', async () => { await at(play, P.third, 'the third scene'); });
      await play.mark('scene third');
      await scene(play, 'third', async () => {
        await choose(play, P.die3, DIE);
        await finishTurn(play);
        await play.mark('turn over');
      });
      await scene(play, 'cpu scene', async () => {
        await play.waitFor((x) => x['cr.turn'] === 1, { every: 2, what: "the computer's turn", limit: 900 });
        await play.mark('cpu turn');
        await at(play, P.cpu, 'the computer scene');
      });
      await play.mark('scene cpu');
      // race on, confirming what the cursor offers, until the road falls away behind the race
      await scene(play, 'falls', async () => {
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || x['cr.scrolls'] > 0 || x['cr.over'], { every: 2, what: 'a turn or the road falling away', limit: 3000 });
          if (s['cr.scrolls'] > 0) { await play.mark('road falls'); break; }
          if (s['cw.frame'] > FRAMES - 600) throw new Error('the road never fell away in time');
          await play.tap('south', { after: 24, settle: 8 });
        }
        const f = await play.now();
        await play.until(f + 420);
      });
      await play.mark('end');
    },
  },
  // The same race to its end with short beats: the person confirms what the cursor offers every few frames, the computer
  // races its own way, until the race ends and the results card shows.
  ending: {
    app: 'cinderrun',
    seed: 1,
    env: { CINDERRUN_SEATS: 'p,c1', CINDERRUN_SEED: '7', CINDERRUN_IDLE: '0', CINDERRUN_FAST: '1' },
    log: LOG,
    frames: 3400,
    pad: [[6, 'south'], [17, 'south'], [28, 'south'], [39, 'south'], [50, 'south'], [61, 'south'], [72, 'south'], [83, 'south'], [94, 'south'], [105, 'south'], [116, 'south'], [127, 'south'], [138, 'south'], [149, 'south'], [160, 'south'], [171, 'south'], [182, 'south'], [193, 'south'], [204, 'south'], [215, 'south'], [226, 'south'], [237, 'south'], [248, 'south'], [259, 'south'], [270, 'south'], [281, 'south'], [292, 'south'], [303, 'south'], [314, 'south'], [325, 'south'], [336, 'south'], [347, 'south'], [358, 'south'], [369, 'south'], [380, 'south'], [391, 'south'], [402, 'south'], [413, 'south'], [424, 'south'], [435, 'south'], [446, 'south'], [457, 'south'], [468, 'south'], [479, 'south'], [490, 'south'], [501, 'south'], [512, 'south'], [523, 'south'], [534, 'south'], [545, 'south'], [556, 'south'], [567, 'south'], [578, 'south'], [589, 'south'], [600, 'south'], [611, 'south'], [622, 'south'], [633, 'south'], [644, 'south'], [655, 'south'], [666, 'south'], [677, 'south'], [688, 'south'], [699, 'south'], [710, 'south'], [721, 'south'], [732, 'south'], [743, 'south'], [754, 'south'], [765, 'south'], [776, 'south'], [787, 'south'], [798, 'south'], [809, 'south'], [820, 'south'], [831, 'south'], [842, 'south'], [853, 'south'], [864, 'south'], [875, 'south'], [886, 'south'], [897, 'south'], [908, 'south'], [919, 'south'], [930, 'south'], [941, 'south'], [952, 'south'], [963, 'south'], [974, 'south'], [985, 'south'], [996, 'south'], [1007, 'south'], [1018, 'south'], [1029, 'south'], [1040, 'south'], [1051, 'south'], [1062, 'south'], [1073, 'south'], [1084, 'south'], [1095, 'south'], [1106, 'south'], [1117, 'south'], [1128, 'south'], [1139, 'south'], [1150, 'south'], [1161, 'south'], [1172, 'south'], [1183, 'south'], [1194, 'south'], [1205, 'south'], [1216, 'south'], [1227, 'south'], [1238, 'south'], [1249, 'south'], [1260, 'south'], [1271, 'south'], [1282, 'south'], [1293, 'south'], [1304, 'south'], [1315, 'south'], [1326, 'south'], [1337, 'south'], [1348, 'south'], [1359, 'south'], [1370, 'south'], [1381, 'south'], [1392, 'south'], [1403, 'south'], [1414, 'south'], [1425, 'south'], [1436, 'south'], [1447, 'south'], [1458, 'south'], [1469, 'south'], [1480, 'south'], [1491, 'south'], [1502, 'south'], [1513, 'south'], [1524, 'south'], [1535, 'south'], [1546, 'south'], [1557, 'south'], [1568, 'south'], [1579, 'south'], [1590, 'south'], [1601, 'south'], [1612, 'south'], [1623, 'south'], [1634, 'south'], [1645, 'south'], [1656, 'south'], [1667, 'south'], [1678, 'south'], [1689, 'south'], [1700, 'south'], [1711, 'south'], [1722, 'south'], [1733, 'south'], [1744, 'south'], [1755, 'south'], [1766, 'south'], [1777, 'south'], [1788, 'south'], [1799, 'south'], [1810, 'south'], [1821, 'south'], [1832, 'south'], [1843, 'south'], [1854, 'south'], [1865, 'south'], [1876, 'south'], [1887, 'south'], [1898, 'south'], [1909, 'south'], [1920, 'south'], [1931, 'south'], [1942, 'south'], [1953, 'south'], [1964, 'south'], [1975, 'south'], [1986, 'south'], [1997, 'south'], [2008, 'south'], [2019, 'south'], [2030, 'south'], [2041, 'south'], [2052, 'south'], [2063, 'south'], [2074, 'south'], [2085, 'south'], [2096, 'south'], [2107, 'south'], [2118, 'south'], [2129, 'south'], [2140, 'south'], [2151, 'south'], [2162, 'south'], [2173, 'south'], [2184, 'south'], [2195, 'south'], [2206, 'south'], [2217, 'south'], [2228, 'south'], [2239, 'south'], [2250, 'south'], [2261, 'south'], [2272, 'south'], [2283, 'south'], [2294, 'south'], [2305, 'south'], [2316, 'south'], [2327, 'south'], [2338, 'south'], [2349, 'south'], [2360, 'south'], [2371, 'south'], [2382, 'south'], [2393, 'south'], [2404, 'south'], [2415, 'south'], [2426, 'south'], [2437, 'south'], [2448, 'south'], [2459, 'south'], [2470, 'south'], [2481, 'south'], [2492, 'south'], [2503, 'south'], [2514, 'south'], [2525, 'south'], [2536, 'south'], [2547, 'south'], [2558, 'south'], [2569, 'south'], [2580, 'south'], [2591, 'south'], [2602, 'south'], [2613, 'south'], [2624, 'south'], [2635, 'south'], [2646, 'south'], [2657, 'south'], [2668, 'south'], [2679, 'south'], [2690, 'south'], [2701, 'south'], [2712, 'south'], [2723, 'south'], [2734, 'south'], [2745, 'south'], [2756, 'south'], [2767, 'south'], [2778, 'south'], [2789, 'south'], [2800, 'south'], [2811, 'south'], [2822, 'south'], [2833, 'south'], [2844, 'south']],
    expect: [
      { frame: 3400, state: { 'cr.over': 1, 'cr.winner': (v) => v === 0 || v === 1 || v === 9, 'cr.points': (v) => v[0] + v[1] > 0 }, why: 'the race ended and scored' },
    ],
    shots: [2200, 2500, 2800, 2900, 3100, 3300],
    async build(play) {
      for (;;) {
        const f = await play.now();
        await play.tapAt(f + 4, 'south', { settle: 4 });
        const s = await play.state();
        if (s['cr.over']) break;
        if (f > 8400) throw new Error('build: the race did not end');
      }
      await play.mark('over');
      await play.wait(420);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame. The camera looks down the road from the side and stays put; the crew panels
// across the top are laid out for two crews here (measured from the GPU job's shots, main 3735 and ending 5000).
export const targets = {
  howCard: { box: [206, 136, 1508, 570] },
  panels: { box: [434, 4, 1052, 194] },
  panelEmber: { box: [434, 4, 520, 194] },
  panelTide: { box: [964, 4, 522, 194] },
  road: { box: [0, 290, 1920, 610] },
  rearSection: { box: [0, 290, 700, 610] },
  frontSection: { box: [1300, 290, 620, 610] },
  dice: { box: [186, 886, 494, 160] },
  roundLine: { box: [6, 1026, 430, 50] },
  banner: { box: [700, 206, 520, 74] },     // what just happened, in words, under the panels
  prompt: { box: [696, 1022, 528, 54] },
  results: { box: [552, 318, 816, 240] },
};

// Clips: game frames of the captures (out/tutorial/cinderrun/<capture>-built.json marks).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Cinder Run! Let\'s learn how to play.' },
    { text: 'Each crew races three cars down a road through the ash, and the road falls away behind them.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: P.goal }, lines: [
    { text: 'Score the most points: cross the finish line early, wreck rival cars, and be the last crew still racing.', ring: 'howCard' },
    { text: 'Two to four crews can race. Here, one person races a computer crew.', ring: 'howCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: P.table + 20 }, lines: [
    { text: 'The road runs from left to right, in three sections, with loose cinder along both edges.', ring: 'road' },
    { text: 'Each crew has three cars: a fast Dart, a Hammer that rams hard, and a Sting with a gun.', ring: 'panels', caption: 'bottom' },
    { text: 'Their panels show each car\'s hull: the hits it can still take before it is wrecked.', ring: 'panelEmber', caption: 'bottom' },
    { text: 'Down in the corner, the round, and how many sections are left to the finish.', ring: 'roundLine' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: P.turn }, lines: [
    { text: 'On your turn, three dice are rolled for you. They sit on the dash.', ring: 'dice' },
    { text: 'Choose a die. The cursor starts on the biggest one.', ring: 'dice' },
    { text: 'What you can choose lights up, and the cursor always starts on a sensible choice, so confirming it is a fair move.', ring: 'prompt' },
    { text: 'Then choose the car it drives. The cursor offers the car furthest back, since the road falls away behind it first.', ring: 'road' },
    { text: 'Then choose the way: veer left, straight on, or veer right. Rest on a mark, and a card says how far it goes.', ring: 'road' },
    { text: 'The car drives that many rows. A Dart goes one row further.', ring: 'road' },
  ] },
  { id: 'veer', clip: { capture: 'main', from: P.veer }, lines: [
    { text: 'The second die drives another car. This time it veers: the first step moves it one lane over.', ring: 'road' },
    { text: 'Drive into a car ahead to ram it. Veer into a car beside you to shove it a lane over, with a hit.', ring: 'road' },
    { text: 'Shove a car off the edge of the road, and it is wrecked.', ring: 'road' },
  ] },
  { id: 'third', clip: { capture: 'main', from: P.third }, lines: [
    { text: 'The third die drives the last car. Each car moves once a turn.', ring: 'dice' },
    { text: 'After a drive, if a rival car is in range, your Sting may fire. A four or five hits once, and a six hits twice.', ring: 'panelEmber' },
  ] },
  // from the 'cpu turn' mark: Tide drives its three cars (its Hammer rams at about 5539), then starts round 2 as well
  { id: 'hazards', clip: { capture: 'main', from: 5238 }, lines: [
    { text: 'Then the computer crew drives.', ring: 'panelTide' },
    { text: 'Watch the road. A boulder or a burning wreck stops a car with a hit.', ring: 'road' },
    { text: 'Ash spins a car to a stop, lava burns it as it passes, and loose cinder costs two steps for each one.', ring: 'road' },
    { text: 'A car with no hull left is wrecked. It burns where it stopped, a wall for everyone behind.', ring: 'road' },
  ] },
  // the 'road falls' mark is 7127: the round ends with Tide's cars in the front section and the back section falls away
  { id: 'falls', clip: { capture: 'main', from: 7080 }, lines: [
    { text: 'When a round ends with a car in the front section, the back section falls away, and a new one is laid ahead.', ring: [{ target: 'rearSection', for: 4.0 }, { target: 'frontSection', at: 4.2 }] },
    { text: 'Any car still on the falling section is lost to the ash.', ring: 'rearSection' },
    { text: 'So cars at the back get a tailwind: they drive two rows further.', ring: 'rearSection' },
  ] },
  // the ending capture's last turns (cars cross the line), then the results card at its 'over' mark (2851)
  { id: 'scoring', clip: { capture: 'ending', from: 2100 }, lines: [
    { text: 'Cars that cross the finish line score ten, eight, six, five, four and three, in the order they cross.' },
    { text: 'Wrecking a rival car scores three, and the last crew still racing scores five.' },
    { text: 'A crew with no car left on the road still plays. It rolls boulders down from the ridge, and scores when a car hits one.' },
    { text: 'When the race ends, the most points wins. A tie goes to the crew with more cars across the line.', ring: 'results' },
  ] },
  // Ember's turn in round 3, waiting on the dice (the capture's last part)
  { id: 'tips', clip: { capture: 'main', from: 8000 }, lines: [
    { text: 'A few tips. Don\'t leave a car at the back too long. When the road falls away, it goes with it.', ring: 'rearSection' },
    { text: 'Save your biggest dice for the cars that have far to go.', ring: 'dice' },
    { text: 'Look for a shove toward the edge. Pushing a rival off the road wrecks it, and scores you three.', ring: 'road' },
    { text: 'And keep your Hammer near the pack. It rams harder and takes no hit for it.', ring: 'road' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to race. Have fun!' },
  ] },
];
