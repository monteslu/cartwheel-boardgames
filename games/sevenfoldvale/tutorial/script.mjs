// Sevenfold Vale's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'sevenfoldvale',
  title: 'Sevenfold Vale',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e8b84a',
  tagline: 'Reshape a river valley into your folk\'s home land and build on it.',
};

// Each clip scene's lines: [start, length] in seconds from the scene's start (timing.json from tools/tutorial/tts.mjs).
// The person's presses below are timed to the narration with these, so a change to the narration means running
// tts.mjs, pasting these again and building the pad schedule again.
const NARR = {goal: {dur: 9.1,lines: [[0.6,5.02],[6.07,2.24]]},table: {dur: 18.01,lines: [[0.6,5.26],[6.31,5.09],[11.85,5.35]]},folk: {dur: 11.25,lines: [[0.6,4.96],[6.01,4.43]]},setup: {dur: 17.03,lines: [[0.6,3.34],[4.39,3.03],[7.87,4.28],[12.6,3.63]]},income: {dur: 17.91,lines: [[0.6,6.16],[7.21,5.76],[13.42,3.69]]},settle: {dur: 22.35,lines: [[0.6,5.49],[6.54,5.54],[12.52,5.57],[18.55,3]]},boon: {dur: 18.4,lines: [[0.6,2.82],[3.87,4.06],[8.38,4.26],[13.09,4.51]]},round2: {dur: 29.57,lines: [[0.6,2.77],[3.82,5.05],[10.52,4.95],[15.92,4.37],[20.74,5.96],[27.15,1.63]]},path: {dur: 14.94,lines: [[0.6,5.52],[6.57,5.32],[12.34,1.8]]},shrine: {dur: 12.95,lines: [[0.6,5.44],[6.49,3.38],[10.32,1.83]]},power: {dur: 12.17,lines: [[0.6,5.61],[6.66,2],[9.1,2.27]]}};

const LOG = ['sv.round', 'sv.phase', 'sv.turn', 'sv.help', 'sv.vp', 'sv.ntargets', 'sv.target', 'sv.pad_kinds', 'sv.cpu_moves',
  'sv.decisions', 'sv.over', 'sv.winner'];
// the person (Amber, seat 0) has a choice to make now
const mine = (s) => s['sv.turn'] === 0 && !s['sv.help'] && s['sv.ntargets'] > 0 && !s['sv.over'];
const F = (s) => Math.round(s * 60);

// The move kinds the person makes (rules.h SV_MV_*): each press checks the cursor offers the move the line names
const K = { FOLK: 1, PLACE: 2, BOON: 3, SETTLE: 4, UPGRADE: 5, PATH: 6, POWER: 9, SPECIAL: 10, PASS: 11, BUILD: 12, LEAVE: 13,
  SHRINE: 14, TOWN: 16, TAKE: 17 };

/** the scene and line helpers for build(): a scene starts at a cart frame; `end(i)` is the frame its line i ends */
function sceneAt(name, start) {
  const n = NARR[name];
  return { start, end: (i, d = 0) => start + F(n.lines[i][0] + n.lines[i][1] + d), at: (i, d = 0) => start + F(n.lines[i][0] + d), stop: start + F(n.dur) };
}

/** wait for the person's next choice, then confirm it at frame `at` (or 20 frames after it comes, when later); the
 * cursor must stand on a move of kind `kind` (the newcomer switch starts it on a kind not made yet) */
async function decide(play, at, kind, what) {
  const s = await play.waitFor(mine, { every: 5, limit: 4000, what });
  const t = Math.max(at, s['cw.frame'] + 20);
  await play.until(t - 4);
  const st = await play.state();
  const code = st['sv.target_code'][st['sv.target']];
  if (Math.floor(code / 1000) !== kind) throw new Error(`${what}: the cursor offers move ${code}, want kind ${kind}`);
  await play.tap('south', { after: 4, settle: 6 });
  await play.mark(`${what} (move ${code})`);
  return t;
}

// The pieces the overlays follow, found with pieces.mjs (the engine's `screen` over a replay of each capture). The
// fixed pieces are boxed by the engine at every frame's end (`screen watch`, at most 16 nodes), the same list in both
// captures: the path board, the ends of the power and boon rows and the plaque row, the person's boons and the power
// action taken, the plaques for shipping, digging and the town tiles, the person's ghosts (the land a reshape would
// make, and the cottage, market and keep a choice would build) and the person's marker on the sun path.
const WATCH = ['Paths', 'PowerAction', 'PowerAction4', 'PowerAction5', 'Boon', 'Boon3', 'Boon5', 'Option', 'Option2', 'Option4',
  'Option7', 'GhostLand', 'Ghost', 'Ghost2', 'Ghost4', 'PathMarker'];
// Buildings come and go: a building is a node from the moment it lands until it is upgraded (a new node, which takes the
// freed name when it is free). Each is asked for by name before every frame (`screen <node>`, its reply one frame
// behind the picture), so one that is not built yet simply has no box. In the main capture: Building is the person's
// first cottage, later its market and then its shrine (the same hex); Building2 and Building3 are Teal's starting
// cottages; Building5 the person's round-one cottage; Building7 Teal's market built beside the person's. In the ending
// capture Town, Town3 and Town4 are three of the five town discs under the person's first town, which span it.
const PLACED = ['Building', 'Building2', 'Building3', 'Building5', 'Building7', 'Town', 'Town3', 'Town4'];

export const captures = {
  // A person (Amber) on one pad against a Normal computer (Teal), seed 11, with the newcomer switch, so the cursor
  // starts each choice on a kind of move not made yet: the how-to-play card, the folks, the starting cottages and
  // boons, then rounds 1 and 2 and the start of round 3. The person waits on each choice while the narration explains
  // it, then confirms what the cursor offers.
  main: {
    app: 'sevenfoldvale',
    seed: 1,
    env: { SEVENFOLDVALE_SEATS: 'p,c1', SEVENFOLDVALE_SEED: '11', SEVENFOLDVALE_NEWCOMER: '1' },
    log: LOG,
    commands: [`screen watch ${WATCH.join(' ')}`],
    frames: 11320,
    pad: [[529, 'south'], [2244, 'south'], [2523, 'south'], [2732, 'south'], [3261, 'south'], [5475, 'south'], [5611, 'south'], [5936, 'south'], [6201, 'south'], [6483, 'south'], [6781, 'south'], [7570, 'south'], [8249, 'south'], [9666, 'south'], [10070, 'south'], [10181, 'south'], [10363, 'south'], [10461, 'south'], [11038, 'south'], [11112, 'south'], [11206, 'south']],
    expect: [{frame: 5620,state: {'sv.round':1,'sv.phase':3,'sv.vp':[22,20,0,0],'sv.pad_kinds':[0,1,2,1,1,0,0,0,0,0,0,0,1,0,0,0,0,0,0]},why: 'the cottage'},{frame: 8258,state: {'sv.round':2,'sv.phase':3,'sv.vp':[23,34,0,0],'sv.pad_kinds':[0,1,2,2,2,1,0,0,0,0,1,1,1,0,0,0,0,1,0]},why: 'take the power'},{frame: 10190,state: {'sv.round':2,'sv.phase':9,'sv.vp':[23,34,0,0],'sv.pad_kinds':[0,1,2,2,2,2,1,0,0,0,1,1,1,0,1,0,0,1,0]},why: 'the shrine'},{frame: 11320,state: {'sv.round':3,'sv.phase':3,'sv.vp':[23,33,0,0],'sv.pad_kinds':[0,1,2,3,3,2,1,0,0,1,1,2,1,1,1,0,0,1,0]},why: 'end'}],
    shots: [849, 2200, 2700, 3200, 3800, 5400, 5495, 5560, 5900, 6150, 6450, 6700, 7500, 7700, 8270, 8400, 9500, 10000, 10150, 10950, 11130],
    async build(play) {
      const ready = async (pred, what) => (await play.waitFor(pred, { every: 1, limit: 4000, what }))['cw.frame'];
      const next = async (prev, what) => { const f = (await play.waitFor(mine, { every: 5, limit: 4000, what }))['cw.frame']; return Math.max(prev, f - 30); };
      // the how-to-play card, closed at the end of its scene
      const G = sceneAt('goal', await ready((s) => s['sv.help'] === 1, 'the how-to-play card'));
      await play.mark('scene goal');
      await play.until(G.stop - 24);
      await play.tap('south', { after: 4, settle: 6 });
      const T = sceneAt('table', G.stop);
      await play.until(T.start); await play.mark(`scene table from ${T.start}`);
      const Fk = sceneAt('folk', T.stop);
      await play.until(Fk.start); await play.mark(`scene folk from ${Fk.start}`);
      await decide(play, Fk.end(1, -0.2), K.FOLK, 'the Haywards');
      const S = sceneAt('setup', Fk.stop);
      await play.until(S.start); await play.mark(`scene setup from ${S.start}`);
      await decide(play, S.end(0, -0.3), K.PLACE, 'the first cottage');
      await decide(play, S.end(1, -0.3), K.PLACE, 'the second cottage');
      await decide(play, S.end(3, -0.3), K.BOON, 'the starting boon');
      const I = sceneAt('income', await next(S.stop, 'round 1'));
      await play.until(I.start); await play.mark(`scene income from ${I.start}`);
      const St = sceneAt('settle', I.stop);
      await play.until(St.start); await play.mark(`scene settle from ${St.start}`);
      await decide(play, St.end(2, -0.2), K.SETTLE, 'the reshape');
      await decide(play, St.at(3, 1.6), K.BUILD, 'the cottage');
      const B = sceneAt('boon', await next(St.stop, 'the boon step'));
      await play.until(B.start); await play.mark(`scene boon from ${B.start}`);
      await decide(play, B.end(0, -0.2), K.SPECIAL, 'the boon step');
      await decide(play, B.end(1, -0.3), K.SETTLE, 'the free step\'s hex');
      await decide(play, B.end(2, -0.3), K.PASS, 'pass');
      await decide(play, B.end(3, -0.3), K.BOON, 'the next boon');
      const R = sceneAt('round2', await next(B.stop, 'round 2'));
      await play.until(R.start); await play.mark(`scene round2 from ${R.start}`);
      await decide(play, R.end(1, -0.2), K.UPGRADE, 'the market');
      await play.waitFor((s) => mine(s) && s['sv.phase'] === 9, { every: 1, limit: 4000, what: 'the power offer' });
      await play.mark('the power offer');
      await decide(play, R.end(3, -0.3), K.TAKE, 'take the power');
      const P = sceneAt('path', await next(R.stop, 'the path'));
      await play.until(P.start); await play.mark(`scene path from ${P.start}`);
      await decide(play, P.end(2, -0.1), K.PATH, 'the sun path');
      const Sh = sceneAt('shrine', await next(P.stop, 'the shrine'));
      await play.until(Sh.start); await play.mark(`scene shrine from ${Sh.start}`);
      await decide(play, Sh.end(0, -0.2), K.UPGRADE, 'upgrade the market');
      await decide(play, Sh.at(1, 1.2), K.SHRINE, 'the shrine');
      await decide(play, Sh.at(2, 0.4), K.PASS, 'pass again');
      await decide(play, Sh.end(2, 0.2), K.BOON, 'a new boon');
      const Pw = sceneAt('power', await next(Sh.stop, 'round 3'));
      await play.until(Pw.start); await play.mark(`scene power from ${Pw.start}`);
      await decide(play, Pw.end(1, -0.2), K.POWER, 'the power action');
      await decide(play, Pw.at(2, 0.6), K.SETTLE, 'the step\'s hex');
      await decide(play, Pw.end(2, -0.1), K.LEAVE, 'leave it bare');
      await play.until(Pw.stop + 60);
      await play.mark('end');
    },
  },
  // A whole game for the town, the end and the tips: a person against a Normal computer, seed 24, the newcomer switch,
  // the person confirming what the cursor offers half a second after each choice comes; it lingers on the town tiles
  // and on the result.
  ending: {
    app: 'sevenfoldvale',
    seed: 1,
    env: { SEVENFOLDVALE_SEATS: 'p,c1', SEVENFOLDVALE_SEED: '24', SEVENFOLDVALE_NEWCOMER: '1' },
    log: LOG,
    commands: [`screen watch ${WATCH.join(' ')}`],
    frames: 5091,
    pad: [[41, 'south'], [90, 'south'], [167, 'south'], [274, 'south'], [341, 'south'], [398, 'south'], [455, 'south'], [532, 'south'], [659, 'south'], [716, 'south'], [773, 'south'], [860, 'south'], [957, 'south'], [1014, 'south'], [1301, 'south'], [1358, 'south'], [1475, 'south'], [1532, 'south'], [1659, 'south'], [1726, 'south'], [1783, 'south'], [1910, 'south'], [1967, 'south'], [2114, 'south'], [2241, 'south'], [2298, 'south'], [2355, 'south'], [2482, 'south'], [2589, 'south'], [2666, 'south'], [2763, 'south'], [2820, 'south'], [2877, 'south'], [3034, 'south'], [3131, 'south'], [3188, 'south'], [3275, 'south'], [3332, 'south'], [3449, 'south'], [3506, 'south'], [3773, 'south'], [3890, 'south'], [3977, 'south'], [4044, 'south'], [4111, 'south'], [4168, 'south']],
    expect: [{frame: 3796,state: {'sv.round':6,'sv.phase':3,'sv.vp':[50,48,0,0],'sv.pad_kinds':[0,1,2,6,8,4,2,1,1,2,0,5,3,1,1,1,1,1,0],'sv.over':0,'sv.winner':-1},why: 'town taken'},{frame: 4191,state: {'sv.round':6,'sv.phase':10,'sv.vp':[80,94,0,0],'sv.pad_kinds':[0,1,2,6,9,5,4,1,1,2,0,6,3,1,1,1,1,1,0],'sv.over':1,'sv.winner':1},why: 'over'},{frame: 5091,state: {'sv.round':6,'sv.phase':10,'sv.vp':[80,94,0,0],'sv.pad_kinds':[0,1,2,6,9,5,4,1,1,2,0,6,3,1,1,1,1,1,0],'sv.over':1,'sv.winner':1},why: 'end'}],
    shots: [2700,3460,3530,3700,4300,4800],
    async build(play) {
      await play.waitFor((s) => s['sv.help'] === 1, { every: 5, what: 'the how-to-play card' });
      await play.wait(30);
      await play.tap('south');
      let round = 0;
      for (;;) {
        const s = await play.waitFor((x) => mine(x) || x['sv.over'], { every: 10, limit: 30000, what: 'a choice or the end' });
        if (s['sv.over']) break;
        if (s['sv.round'] !== round) { round = s['sv.round']; await play.mark(`round ${round}`); }
        if (s['sv.phase'] === 8) { await play.mark('town tiles'); await play.wait(240); }
        else await play.wait(30);
        await play.tap('south', { settle: 20 });
        if (s['sv.phase'] === 8) await play.mark('town taken');
      }
      await play.mark('over');
      await play.wait(900);
      await play.mark('end');
    },
  },
};
// HUD boxes [x, y, w, h] in the 1920x1080 frame: the HUD is drawn straight to the picture, so its parts are fixed rects.
// Everything on the table is tracked: its box comes from the capture's sidecar frame by frame, and a union boxes the
// tracked members that are on the picture.
export const targets = {
  ...Object.fromEntries(WATCH.map((n, k) => [n, { source: { field: 'screen.box', index: 8 * k } }])),
  ...Object.fromEntries(PLACED.map((n) => [n, { source: { command: `screen ${n}`, path: 'nodes.0', lag: 1 } }])),
  board: { box: [340, 262, 1180, 600] },
  panels: { box: [38, 14, 1830, 158] },
  panelAmber: { box: [38, 14, 904, 158] },
  bowlsAmber: { box: [76, 104, 336, 54] },
  bowlThree: { box: [320, 106, 88, 50] },
  roundTiles: { box: [8, 272, 210, 606] },
  roundTile1: { box: [8, 272, 210, 98] },
  results: { box: [480, 262, 960, 376] },
  infoLine: { box: [300, 922, 1320, 92] },          // the line under the table (empty while a look-closer card is up)
  // the look-closer card beside the cursor, where each line's choice is explained (the camera stands still, so each sits
  // in one place while its line plays)
  tipFolk: { box: [16, 444, 500, 372] },
  tipGrove: { box: [1290, 216, 546, 424] },
  tipBuild: { box: [186, 558, 542, 344] },
  tipBoonStep: { box: [174, 564, 552, 336] },
  tipDune: { box: [1244, 176, 550, 394] },
  tipPass: { box: [966, 526, 536, 378] },
  tipCottage: { box: [1210, 190, 548, 254] },
  offerLine: { box: [560, 858, 800, 112] },
  howToPlay: { box: [1082, 1030, 240, 50] },
  paths: { union: ['Paths'] },
  topRow: { union: ['PowerAction', 'PowerAction5', 'Boon', 'Boon5'] },
  powerRow: { union: ['PowerAction', 'PowerAction5'] },
  boonRow: { union: ['Boon', 'Boon5'] },
  plaques: { union: ['Option', 'Option7'] },          // the seven folk plaques
  meadowFolk: { union: ['Option'] },                  // the folk the person picks
  optionBar: { union: ['Option', 'Option2'] },        // shipping and digging
  townTiles: { union: ['Option', 'Option4'] },        // the town tiles, on the plaques
  ourBoon: { union: ['Boon'] },                       // the starting boon (two coins and a free step)
  sageBoon: { union: ['Boon3'] },                     // the boon taken on passing (a sage)
  freeStep: { union: ['PowerAction4'] },              // the power action taken in round three
  firstCottage: { union: ['Ghost', 'Building'], within: [1080, 330, 160, 150] }, // its ghost, then the cottage
  secondCottage: { union: ['Ghost'], within: [790, 390, 160, 150] },
  tealCottageA: { union: ['Building2'] },
  tealCottageB: { union: ['Building3'] },
  reshapeHex: { union: ['GhostLand'] },               // the hex the cursor would reshape, in the new land
  newCottage: { union: ['Ghost', 'Building5'], within: [1160, 330, 160, 150] },
  market: { union: ['Ghost2', 'Building'] },          // the market's ghost over the cottage, then the market
  tealMarket: { union: ['Building7'] },
  ourMarket: { union: ['Ghost4', 'Building'] },        // the market, with the keep's ghost over it
  shrine: { union: ['Building'] },
  leaveBare: { union: ['Option2'] },                  // the plaque that leaves a reshaped hex bare
  sunMarker: { track: 'PathMarker', pad: 12 },        // the person's marker on the sun path (it climbs a step)
  townGroup: { union: ['Town', 'Town3', 'Town4'] },
};
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Sevenfold Vale.' },
    { text: 'Seven folks share a river valley. Reshape the land into your home, and build on it.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 3 }, lines: [
    { text: 'Over six rounds, you build and grow your buildings to score points. Most points wins.' },
    { text: 'This card is always there under how to play.', ring: 'howToPlay' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 549 }, lines: [
    { text: 'Each hex is one of seven kinds of land. Blue hexes are rivers, where nothing is built.', ring: 'board', caption: 'top' },
    { text: 'Each panel at the top shows a player\'s points, coins, workers, sages and power.', ring: 'panels' },
    { text: 'On the right are four paths for your sages. Along the top are the power actions and the boons.', ring: ['paths', { target: 'topRow', at: 2.6 }] },
  ] },
  { id: 'folk', clip: { capture: 'main', from: 1630 }, lines: [
    { text: 'First, choose a folk. Each folk calls one kind of land home, and has its own skill.', ring: 'plaques', caption: 'top' },
    { text: 'We pick the folk whose home is the meadow. Their cottages cost one coin less.', ring: [{ target: 'meadowFolk', for: 4.0 }, 'tipFolk'], caption: 'top' },
  ] },
  { id: 'setup', clip: { capture: 'main', from: 2305 }, lines: [
    { text: 'Next, each player places two cottages on their homeland.', say: 'Next, each player places two cottages on their home land.', ring: 'firstCottage', caption: 'top' },
    { text: 'Teal places two cottages, then we place our second.', ring: ['tealCottageA', { target: 'tealCottageB', at: 0.6 }], arrow: { target: 'secondCottage', at: 1.6, for: 0.7 }, caption: 'top' },
    { text: 'Then everyone takes a starting boon. A boon gives a bonus every round.', ring: 'boonRow', caption: 'top' },
    { text: 'Ours gives two coins and one free reshaping step each round.', ring: ['ourBoon', 'infoLine'], caption: 'top' },
  ] },
  { id: 'income', clip: { capture: 'main', from: 3327 }, lines: [
    { text: 'Each of the six rounds begins with income from your buildings: workers, coins, power and sages.', ring: 'panelAmber' },
    { text: 'The round tile on the left gives bonus points. This round, each cottage you build is worth two.', ring: 'roundTile1' },
    { text: 'Then players take turns, one action each, until all have passed.' },
  ] },
  { id: 'settle', clip: { capture: 'main', from: 4402 }, lines: [
    { text: 'The main action is to settle: pick a hex next to your buildings, and reshape it into your homeland.', say: 'The main action is to settle: pick a hex next to your buildings, and reshape it into your home land.', ring: 'reshapeHex', caption: 'top' },
    { text: 'The seven lands sit on a circle: meadow, grove, fen, heath, crag, dune and redrock.', caption: 'top' },
    { text: 'Each step around the circle costs workers. Grove is one step from meadow, so this costs three.', ring: [{ target: 'reshapeHex', for: 4.9 }, 'tipGrove'], caption: 'top' },
    { text: 'Then you may build a cottage there, for a worker and a coin.', ring: ['newCottage', 'tipBuild'], caption: 'top' },
  ] },
  { id: 'boon', clip: { capture: 'main', from: 5743 }, lines: [
    { text: 'Our boon gives one free reshaping step each round.', say: 'Our boon gives one free re-shaping step each round.', ring: ['ourBoon', 'tipBoonStep'], caption: 'top' },
    { text: 'This dune is two steps from meadow, so we pay workers for the second step.', ring: [{ target: 'reshapeHex', for: 3.7 }, 'tipDune'], caption: 'top' },
    { text: 'When you are done for the round, pass. The first to pass goes first next round.', ring: 'tipPass', caption: 'top' },
    { text: 'You also trade your boon for a new one. We take one that gives a sage each round.', ring: 'sageBoon' },
  ] },
  { id: 'round2', clip: { capture: 'main', from: 7050 }, lines: [
    { text: 'In round two, we upgrade a cottage to a market.', ring: 'market', caption: 'top' },
    { text: 'Markets pay coins and power each round, and they cost less next to a rival\'s building.', ring: 'tipCottage', caption: 'top', hold: 1.2 },
    { text: 'Teal just built next to us. When a rival builds beside you, you may take power from it.', ring: ['tealMarket', 'offerLine'], caption: 'top' },
    { text: 'It costs points: one less than the power. We take three power for two points.', ring: 'offerLine', caption: 'top' },
    { text: 'Power moves through three bowls. New power goes from bowl one to bowl two, and then on to bowl three.', zoom: { target: 'bowlsAmber', scale: 2.2 }, ring: 'bowlsAmber' },
    { text: 'You spend power from bowl three.', zoom: { target: 'bowlsAmber', scale: 2.2 }, ring: 'bowlThree' },
  ] },
  { id: 'path', clip: { capture: 'main', from: 8824 }, lines: [
    { text: 'Sages climb the four paths. Some steps pay power, and each path\'s leaders score at the end.', ring: 'paths', caption: 'top' },
    { text: 'You can also improve shipping, to reach across rivers, or digging, to make reshaping cheaper.', ring: 'optionBar', caption: 'top' },
    { text: 'We send our sage up the sun path.', ring: 'sunMarker', caption: 'top' },
  ] },
  { id: 'shrine', clip: { capture: 'main', from: 9720 }, lines: [
    { text: 'A market can become a shrine, which pays sages, or your keep, which gives your folk a bonus.', ring: 'ourMarket', caption: 'top' },
    { text: 'We build a shrine. Later, a shrine can become the sanctum.', ring: 'shrine', caption: 'top' },
    { text: 'Then we pass, and take a new boon.', caption: 'top' },
  ] },
  { id: 'power', clip: { capture: 'main', from: 10530 }, lines: [
    { text: 'Power actions along the top cost power from bowl three. Each one can be taken once each round.', ring: 'powerRow' },
    { text: 'This one gives a free reshaping step.', say: 'This one gives a free re-shaping step.', ring: ['freeStep', 'infoLine'], caption: 'top' },
    // the hex's ghost shows until it is chosen (then the hex itself turns over); the ring goes before the ghost does
    { text: 'We reshape a hex, and leave it bare for now.', ring: { target: 'reshapeHex', at: -0.5, for: 0.8 }, arrow: { target: 'leaveBare', at: 1.0, for: 0.8 }, caption: 'top' },
  ] },
  { id: 'town', clip: { capture: 'ending', from: 3440, to: 3768 }, lines: [
    { text: 'Join four or more of your buildings, worth seven power together, and you found a town.', ring: { target: 'townGroup', at: 1.2 }, caption: 'top' },
    { text: 'You score points, take a bonus, and get a key for the top of a path.', ring: 'townTiles', caption: 'top' },
  ] },
  { id: 'final', clip: { capture: 'ending', from: 4150 }, lines: [
    { text: 'After six rounds, the biggest group of joined buildings, the leaders on each path, and leftovers all score.', ring: { target: 'results', at: 0.8 } },
    { text: 'Then the player with the most points wins.' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: 2448 }, lines: [
    { text: 'A few tips. Build near your rivals: you gain power when they build, and markets cost less.' },
    { text: 'And build what each round tile rewards.', ring: 'roundTiles' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to shape the valley. Have fun!' },
  ] },
];
