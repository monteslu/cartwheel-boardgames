// Fever Line's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'feverline',
  title: 'Fever Line',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#6ad8e0',
  tagline: 'Four fevers, one team, every card face up. Cure them all before they spread.',
};

const LOG = ['feverline.matches', 'feverline.help', 'feverline.turn', 'feverline.phase', 'feverline.agent', 'feverline.decisions',
  'feverline.mode', 'feverline.cures', 'feverline.outbreaks', 'feverline.cubes', 'feverline.deck', 'feverline.over', 'feverline.result'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  setup: { dur: 8.2, at: [0.6] },
  goal: { dur: 16.74, at: [0.6, 7.62, 10.78] },
  table: { dur: 32.21, at: [0.6, 8.21, 14.72, 21.09, 25.08] },
  turn: { dur: 22.57, at: [0.6, 3.56, 8.26, 11.46, 18.54] },
  draw: { dur: 14.69, at: [0.6, 3.72, 10.15] },
  engineer: { dur: 13.76, at: [0.6, 6.27] },
  surge: { dur: 14.61, at: [0.6, 3.89, 10.91] },
  outbreak: { dur: 17.03, at: [0.6, 6.31, 13.29] },
  cure: { dur: 26.01, at: [0.6, 4.9, 12.71, 18.02, 19.44] },
  ending: { dur: 7.06, at: [0.6, 4.66] },
  tips: { dur: 14.95, at: [0.6, 5.49, 10.35] },
};
const fr = (s) => Math.round(s * 60);

/** confirm (or another button) at an exact frame: run up to it, then press */
async function pressAt(play, at, button = 'south') {
  const now = await play.now();
  if (at - 4 < now) throw new Error(`build: a press wanted at frame ${at}, already at ${now}`);
  await play.until(at - 4);
  await play.tap(button);
}

/** step until a state holds, and say at which frame (fine steps for the moments the clips start on) */
async function when(play, pred, what, every = 2) {
  const s = await play.waitFor(pred, { every, what });
  return s['cw.frame'];
}

export const captures = {
  // One person on one pad plays both agents of a two-agent team on the world map, Intro setup (the setup card is
  // skipped: the setup capture shows it). The person only ever confirms what the cursor offers (the game's suggestion),
  // at moments timed to the narration, and waits on each choice while it is explained.
  // Seed 14: the Analyst drives across the ocean to Los Angeles; the Engineer drives to Mexico City and builds a clinic,
  // then draws a surge that lands on Mexico City, whose card comes straight back and breaks it out (a chain of two,
  // then St. John's); the Analyst drives to the new clinic, cures Ember and treats Mexico City clean.
  main: {
    app: 'feverline',
    seed: 1,
    env: { FEVERLINE_SEATS: 'p', FEVERLINE_SETUP: '0', FEVERLINE_MAP: '0', FEVERLINE_SEED: '14', FEVERLINE_AGENTS: '2' },
    log: LOG,
    frames: 8211,
    pad: [[964, 'south'], [3507, 'south'], [3711, 'south'], [3891, 'south'], [4239, 'south'], [4568, 'south'], [4652, 'south'], [4736, 'south'], [5238, 'south'], [5835, 'south'], [6748, 'south'], [7037, 'south'], [7228, 'south'], [7344, 'south'], [7434, 'south'], [7524, 'south'], [7614, 'south'], [7704, 'south'], [7794, 'south'], [7884, 'south'], [7974, 'south'], [8064, 'south'], [8154, 'south']],
    expect: [
      { frame: 4472, state: { 'feverline.agent': 1, 'feverline.decisions': 4, 'feverline.phase': 0 }, why: 'the Analyst drove four times; the Engineer is up' },
      { frame: 5703, state: { 'feverline.outbreaks': 3, 'feverline.agent': 0, 'feverline.cures': 0 }, why: 'the surge and the outbreak chain; the Analyst is up' },
      { frame: 7284, state: { 'feverline.cures': 1, 'feverline.decisions': 12 }, why: 'Ember cured' },
      { frame: 8211, state: { 'feverline.decisions': 19, 'feverline.cures': 1 }, why: 'play goes on' },
    ],
    shots: [100, 1500, 3100, 3600, 4300, 4380, 4600, 5040, 5380, 5470, 5560, 5660, 6000, 6500, 6770, 7060, 7240, 7700],
    async build(play) {
      const actionsBy = (agent, decisions) => (s) => s['feverline.agent'] === agent && s['feverline.phase'] === 0 && s['feverline.decisions'] === decisions && !s['feverline.help'];
      // the how-to-play card opens with the match: the goal scene runs over it, and the card closes at its end
      const G = await when(play, (s) => s['feverline.matches'] >= 1 && s['feverline.help'] === 1, 'the how-to-play card');
      await play.mark('scene goal');
      await pressAt(play, G + fr(T.goal.dur - 0.7));
      const TB = G + fr(T.goal.dur);
      await play.until(TB); await play.mark('scene table');
      // the Analyst's turn: four drives (Bei'an, Magadan, Calgary, Los Angeles); the last one as the scene ends
      const U = TB + fr(T.table.dur);
      await play.until(U); await play.mark('scene turn');
      await pressAt(play, U + fr(T.turn.at[2] + 1.2));
      await pressAt(play, U + fr(T.turn.at[3] + 1.4));
      await pressAt(play, U + fr(T.turn.at[3] + 4.4));
      await pressAt(play, U + fr(T.turn.dur - 0.9));
      await when(play, (s) => s['feverline.phase'] === 1, 'the Analyst drawing'); await play.mark('draw');
      await when(play, (s) => s['feverline.phase'] === 4, 'the spread'); await play.mark('spread');
      // the Engineer: Tokyo, Los Angeles, Mexico City, then a clinic there
      const R1 = await when(play, actionsBy(1, 4), "the Engineer's turn", 4);
      const E = R1 + 40;
      await play.until(E); await play.mark('scene engineer');
      await pressAt(play, E + fr(T.engineer.at[0] + 1.0));
      await pressAt(play, E + fr(T.engineer.at[0] + 2.4));
      await pressAt(play, E + fr(T.engineer.at[0] + 3.8));
      await pressAt(play, E + fr(T.engineer.dur - 1.0));
      // her draws: a city card, then the surge; the surge's own card; then the spread breaks Mexico City out
      await when(play, (s) => s['feverline.phase'] === 1, 'the Engineer drawing'); await play.mark('draw 2');
      await when(play, (s) => s['feverline.phase'] === 2, 'the surge'); await play.mark('surge');
      await when(play, (s) => s['feverline.phase'] === 4, 'the spread after the surge'); await play.mark('spread 2');
      await when(play, (s) => s['feverline.outbreaks'] >= 1, 'the first outbreak'); await play.mark('outbreak');
      // the Analyst again: drive to Mexico City (the share plate shows while she stands with the Engineer and still
      // holds its card), cure Ember, treat Mexico City, drive to Caracas
      const R2 = await when(play, actionsBy(0, 8), "the Analyst's second turn", 4);
      const C = R2 + 30;
      await play.until(C); await play.mark('scene cure');
      await pressAt(play, C + fr(T.cure.at[0] + 1.6));
      await pressAt(play, C + fr(T.cure.at[3] - 0.6));
      await pressAt(play, C + fr(T.cure.at[4] + 2.8));
      await pressAt(play, C + fr(T.cure.dur - 0.6));
      // the tips run over more play: the person confirms the suggestion every second and a half
      const TP = C + fr(T.cure.dur) + 20;
      await play.until(TP); await play.mark('scene tips');
      for (let f = TP + 60; f < TP + fr(T.tips.dur); f += 90) await pressAt(play, f);
      await play.until(TP + fr(T.tips.dur) + 30);
      await play.mark('end');
    },
  },
  // The setup card a person sees first: the maps, the three setups and the number of agents, left as it opens.
  setup: {
    app: 'feverline',
    seed: 1,
    env: { FEVERLINE_SEATS: 'p', FEVERLINE_SEED: '14' },
    log: ['feverline.mode', 'feverline.targets', 'feverline.matches'],
    frames: 524,
    pad: [],
    expect: [{ frame: 524, state: { 'feverline.mode': 0, 'feverline.targets': 16 }, why: 'the setup card' }],
    shots: [300],
    async build(play) {
      const S = await when(play, (s) => s['feverline.mode'] === 0 && s['feverline.targets'] > 0, 'the setup card');
      await play.mark('scene setup');
      await play.until(S + fr(T.setup.dur) + 30);
      await play.mark('end');
    },
  },
  // The same match played to its end with short beats (the game's own self-playing pace): the person confirms the
  // suggestion every 20 frames, as the newcomer gate does; the team cures the fourth fever and wins.
  ending: {
    app: 'feverline',
    seed: 1,
    env: { FEVERLINE_SEATS: 'p', FEVERLINE_SETUP: '0', FEVERLINE_MAP: '0', FEVERLINE_SEED: '14', FEVERLINE_AGENTS: '2', FEVERLINE_FAST: '1' },
    log: LOG,
    frames: 2303,
    pad: [[10, 'south'], [33, 'south'], [56, 'south'], [79, 'south'], [102, 'south'], [125, 'south'], [148, 'south'], [171, 'south'], [194, 'south'], [217, 'south'], [240, 'south'], [263, 'south'], [286, 'south'], [309, 'south'], [332, 'south'], [355, 'south'], [378, 'south'], [401, 'south'], [424, 'south'], [447, 'south'], [470, 'south'], [493, 'south'], [516, 'south'], [539, 'south'], [562, 'south'], [585, 'south'], [608, 'south'], [631, 'south'], [654, 'south'], [677, 'south'], [700, 'south'], [723, 'south'], [746, 'south'], [769, 'south'], [792, 'south'], [815, 'south'], [838, 'south'], [861, 'south'], [884, 'south'], [907, 'south'], [930, 'south'], [953, 'south'], [976, 'south'], [999, 'south'], [1022, 'south'], [1045, 'south'], [1068, 'south'], [1091, 'south'], [1114, 'south'], [1137, 'south'], [1160, 'south'], [1183, 'south'], [1206, 'south'], [1229, 'south'], [1252, 'south'], [1275, 'south'], [1298, 'south'], [1321, 'south'], [1344, 'south'], [1367, 'south'], [1390, 'south'], [1413, 'south'], [1436, 'south'], [1459, 'south'], [1482, 'south'], [1505, 'south'], [1528, 'south'], [1551, 'south'], [1574, 'south'], [1597, 'south'], [1620, 'south'], [1643, 'south'], [1666, 'south'], [1689, 'south'], [1712, 'south'], [1735, 'south'], [1758, 'south'], [1781, 'south'], [1804, 'south'], [1827, 'south'], [1850, 'south'], [1873, 'south'], [1896, 'south'], [1919, 'south'], [1942, 'south'], [1965, 'south'], [1988, 'south']],
    expect: [{ frame: 2303, state: { 'feverline.over': 1, 'feverline.result': 1, 'feverline.cures': 4 }, why: 'the team cures the fourth fever and wins' }],
    shots: [1900, 1960, 2100, 2290],
    async build(play) {
      let cures = 0;
      for (;;) {
        const f = await play.now();
        await pressAt(play, f + 8);
        await play.until(f + 20);
        const s = await play.state();
        if (s['feverline.cures'] !== cures) { cures = s['feverline.cures']; await play.mark(`cures ${cures}`); }
        if (s['feverline.over']) break;
        if (f > 12000) throw new Error('build: the match did not end');
      }
      await play.mark('over');
      await play.wait(300);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts stay put
export const targets = {
  setupMaps: { box: [286, 264, 1290, 128] },    // the setup card's nine maps
  setupLevels: { box: [404, 400, 1046, 62] },   // Intro, Normal, Heroic
  setupAgents: { box: [404, 472, 1046, 62] },   // two, three or four agents
  helpGoal: { box: [130, 186, 1300, 92] },      // the how-to-play card's first lines: win and lose
  map: { box: [330, 180, 1260, 600] },
  cubeRegion: { box: [370, 280, 380, 230] },    // Mexico City, Caracas and St. John's with their cubes
  caracas: { box: [530, 432, 96, 76] },
  mexicoCity: { box: [396, 418, 96, 76] },
  stJohns: { box: [598, 296, 100, 70] },
  topOutbreaks: { box: [18, 12, 374, 78] },
  topSpread: { box: [408, 12, 374, 78] },
  topFevers: { box: [798, 12, 794, 78] },
  topEmber: { box: [798, 12, 190, 78] },
  topDeck: { box: [1604, 12, 300, 78] },
  tracks: { box: [104, 180, 220, 282] },        // the outbreak and spread tracks on the left of the board
  cityDeck: { box: [34, 468, 116, 156] },
  feverDeck: { box: [148, 468, 116, 156] },
  feverDiscard: { box: [140, 604, 112, 140] },
  panels: { box: [16, 826, 1888, 246] },
  handAnalyst: { box: [20, 918, 930, 64] },
  actionsAnalyst: { box: [114, 874, 330, 30] },
  emberCount: { box: [450, 868, 144, 38] },
  powerLine: { box: [596, 668, 728, 34] },
  infoLine: { box: [610, 736, 700, 44] },
  buildPlate: { box: [1578, 422, 244, 52] },
  curePlate: { box: [1566, 376, 246, 52] },
  sharePlate: { box: [1590, 476, 222, 50] },
  banner: { box: [420, 106, 1080, 60] },
  result: { box: [420, 264, 1080, 372] },
};

// Clips: game frames of the captures (out/tutorial/feverline/<capture>-built.json marks). The surge and the outbreak
// play at half speed or slower, then hold, so the narration can follow them.
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Four fevers are spreading across a map of real cities, and your team of agents has to stop them.' },
  ] },
  { id: 'setup', clip: { capture: 'setup', from: 2 }, lines: [
    { text: 'First, pick a map: the whole world or one of eight regions, how hard the fevers push, and how many agents you play.',
      ring: [{ target: 'setupMaps', at: 0.3, for: 3.6 }, { target: 'setupLevels', at: 4.0, for: 2.0 }, { target: 'setupAgents', at: 6.1 }] },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'You play together. The whole team wins or loses as one, and every card is face up, so you plan in the open.', ring: 'helpGoal' },
    { text: 'The team wins the moment all four fevers are cured.' },
    { text: 'You lose at eight outbreaks, when a fever runs out of cubes, or when the city deck runs out.' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 1006 }, lines: [
    { text: 'Here is the table. Every city belongs to one of four fevers, shown by its color: Ember, Tide, Moss and Dusk.',
      ring: [{ target: 'map', at: 0.3, for: 3.4 }, { target: 'topFevers', at: 3.9 }] },
    { text: 'The little cubes by a city show how sick it is. A city with three cubes of one fever has a red ring.',
      zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'caracas', at: 3.2 } },
    { text: 'Across the top: the outbreak count, the spread rate, the cubes each fever has left, and the city deck.',
      ring: [{ target: 'topOutbreaks', at: 0.9, for: 1.3 }, { target: 'topSpread', at: 2.1, for: 1.2 }, { target: 'topFevers', at: 3.2, for: 1.4 }, { target: 'topDeck', at: 4.5 }] },
    { text: 'Your agents sit along the bottom, with the city cards in their hands.', ring: 'panels', caption: 'top' },
    { text: 'Each agent has a power. The Analyst cures with one card fewer, and the Engineer builds clinics for free.', ring: { target: 'powerLine', at: 1.6 }, caption: 'top' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 2939 }, lines: [
    { text: 'On your turn, your agent takes four actions.', ring: 'actionsAnalyst', caption: 'top' },
    { text: 'The cursor starts on a good choice, and the line just above the prompt bar says what it does.', ring: { target: 'infoLine', at: 1.2 }, caption: 'top' },
    { text: 'Driving moves you along a road to the next city.', caption: 'top' },
    { text: 'You can also fly to a city by spending its card, or charter a flight anywhere with the card of the city you are in.', caption: 'top' },
    { text: 'The Analyst drives across the ocean to Los Angeles.', caption: 'top' },
  ] },
  { id: 'draw', clip: { capture: 'main', from: 4250, to: 4430, speed: 0.35 }, lines: [
    { text: 'After four actions, you draw two city cards.', ring: 'cityDeck' },
    { text: 'Then the fever spreads. Flip as many fever cards as the spread rate, and each city flipped gets a cube.', ring: [{ target: 'feverDeck', for: 3.0 }, { target: 'topSpread', at: 3.2 }] },
    { text: 'You can hold seven cards. Draw more, and you pick one to throw away.', ring: 'handAnalyst', caption: 'top' },
  ] },
  { id: 'engineer', clip: { capture: 'main', from: 4472 }, lines: [
    { text: 'Now it\'s the Engineer\'s turn. She drives over to Mexico City, one road at a time.', caption: 'top' },
    { text: 'Fevers are cured at clinics. A clinic usually costs the card of your city, but the Engineer builds one for free.', ring: { target: 'buildPlate', at: 1.0 }, caption: 'top' },
  ] },
  { id: 'surge', clip: { capture: 'main', from: 5298, to: 5500, speed: 0.5 }, lines: [
    { text: 'Then trouble. One of her two new cards is a surge.', ring: { target: 'banner', at: 0.6 } },
    { text: 'A surge raises the spread rate, puts three cubes on a fresh city, and shuffles the used fever cards back on top.',
      ring: [{ target: 'topSpread', for: 2.4 }, { target: 'mexicoCity', at: 2.6, for: 1.8 }, { target: 'feverDeck', at: 4.6 }] },
    { text: 'So the cities that just got sick will come up again soon.', ring: 'feverDeck' },
  ] },
  { id: 'outbreak', clip: { capture: 'main', from: 5496, to: 5672, speed: 0.4 }, lines: [
    { text: 'And here it comes. Mexico City already has three cubes, so a fourth makes it break out.', zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'mexicoCity', at: 0.4 } },
    { text: 'Every city on its roads gets a cube instead. A city that already has three breaks out too, and the chain goes on.', zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'stJohns', at: 3.0 } },
    { text: 'That makes three outbreaks. At eight, the team loses.', ring: ['topOutbreaks', 'tracks'] },
  ] },
  { id: 'cure', clip: { capture: 'main', from: 5703 }, lines: [
    { text: 'Back to the Analyst. She drives to the new clinic in Mexico City.', caption: 'top' },
    { text: 'To cure a fever, stand at a clinic and spend cards of its color. Most agents need four here, but the Analyst needs three.',
      ring: [{ target: 'curePlate', at: 0.4, for: 3.4 }, { target: 'emberCount', at: 4.0 }], caption: 'top' },
    { text: 'Two agents in the same city can also share, giving or taking the card of that city.', ring: 'sharePlate', caption: 'top' },
    { text: 'Ember is cured!', ring: 'topEmber' },
    { text: 'Treating takes one cube off your city. Once a fever is cured, one treat clears every cube of it.', zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'mexicoCity', at: 2.4 } },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 1890 }, lines: [
    { text: 'Keep it up, turn after turn, until all four fevers are cured.', ring: { target: 'topFevers', at: 0.8 } },
    { text: 'Then the whole team wins together!', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 7284 }, lines: [
    { text: 'A few tips. Every card is face up, so plan the whole team\'s moves together.', ring: { target: 'panels', at: 1.4 }, caption: 'top' },
    { text: 'Watch the cities with red rings, and treat them before their cards come back around.', ring: { target: 'cubeRegion', at: 0.8 } },
    { text: 'And gather one color in one agent\'s hand, so she can cure it sooner.', ring: { target: 'handAnalyst', at: 0.8 }, caption: 'top' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to hold the line. Have fun!' },
  ] },
];
