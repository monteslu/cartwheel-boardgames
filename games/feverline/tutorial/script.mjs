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
  gameVolume: 1.1, gameDucked: 0.35, // the game's sounds are short, sparse ticks: lifted so each one is heard under the voice (still 10 dB ducked)
};

const LOG = ['feverline.matches', 'feverline.help', 'feverline.turn', 'feverline.phase', 'feverline.agent', 'feverline.decisions',
  'feverline.mode', 'feverline.cures', 'feverline.outbreaks', 'feverline.cubes', 'feverline.deck', 'feverline.over', 'feverline.result'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  setup: { dur: 8.2, at: [0.6] },
  goal: { dur: 16.74, at: [0.6, 7.62, 10.78] },
  table: { dur: 33.76, at: [0.6, 8.21, 14.72, 20.81, 26.63] },
  turn: { dur: 16.7, at: [0.6, 3.56, 8.99, 12.68] },
  engineer: { dur: 13.76, at: [0.6, 6.27] },
  cure: { dur: 20.71, at: [0.6, 4.9, 12.71, 14.13] },
  share: { dur: 12.18, at: [0.6, 4.34, 8.96] },
  flights: { dur: 13.6, at: [0.6, 7.93] },
  shuttle: { dur: 10.38, at: [0.6, 5.91] },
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

// The cities this tutorial travels to (the world map's city numbers, feverline_maps.h)
const CITY = { shanghai: 0, mexicoCity: 6, london: 9, caracas: 21 };
const PLATE_X = 1080; // the action plates stand right of the board: canvas x beyond this (cities end near 1015)

/** every city's point on the canvas (the city stones' halos sit on them; Halo, Halo2, ... one a city in map order) */
async function cityPoints(play) {
  const names = Array.from({ length: 40 }, (_, k) => (k ? `Halo${k + 1}` : 'Halo'));
  const r = await play.h.command(`screen ${names.join(' ')}`);
  return r.nodes.map((n) => [n.canvas.x + n.canvas.w / 2, n.canvas.y + n.canvas.h / 2]);
}
const targetPoints = (s) => Array.from({ length: s['feverline.targets'] }, (_, i) => [s['feverline.target_px'][2 * i], s['feverline.target_px'][2 * i + 1]]);
/** the cursor target standing on a city */
function cityTarget(s, pts, city) {
  const t = targetPoints(s);
  let best = -1, bd = 1e9;
  t.forEach((p, i) => { const d = Math.hypot(p[0] - pts[city][0], p[1] - pts[city][1]); if (d < bd) bd = d, best = i; });
  if (bd > 4) throw new Error(`build: no target on city ${city} (nearest ${bd.toFixed(1)} px away)`);
  return best;
}
/** the action plates, top to bottom (the share plate is the one before Rest; in the share list, the moves then Back) */
const plates = (s) => targetPoints(s).map((p, i) => [p, i]).filter(([p]) => p[0] > PLATE_X).map(([, i]) => i);
/** walk the cursor with the d-pad to a target, one press at a time, toward it on the picture */
async function walkTo(play, target) {
  let s = await play.state(), tried = new Set();
  for (let n = 0; n < 30; n++) {
    const cur = s['feverline.cursor'];
    if (cur === target) return;
    const t = targetPoints(s), dx = t[target][0] - t[cur][0], dy = t[target][1] - t[cur][1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[0];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 7 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${target} (at ${s['feverline.cursor']})`);
}
/** a city for the agent to move to: the cursor walks there, then confirm at a frame */
async function goCity(play, pts, city, at) {
  await walkTo(play, cityTarget(await play.state(), pts, city));
  await pressAt(play, at);
}

// the pieces the overlays follow (targets below, in this order)
const WATCH = ['Pawn0', 'Pawn1', 'Marker', 'FeverFlip', 'RateMarker', 'OutbreakMarker', 'Clinic7', 'Clinic'];

export const captures = {
  // One person on one pad plays both agents of a two-agent team on the world map, Intro setup (the setup card is
  // skipped: the setup capture shows it). The person mostly confirms what the cursor offers (the game's suggestion),
  // at moments timed to the narration, and waits on each choice while it is explained; for the moves the narration
  // teaches, the cursor walks to them with the d-pad.
  // Seed 14: the Analyst drives across the ocean to Los Angeles; the Engineer drives to Mexico City and builds a clinic,
  // then draws a surge that lands on Mexico City, whose card comes straight back and breaks it out (a chain of two,
  // then St. John's); the Analyst drives to the new clinic, cures Ember, treats Mexico City clean and drives to Caracas.
  // Then the Engineer drives to Caracas, takes the Caracas card from the Analyst (share), charters a flight to Shanghai
  // with it and flies to London with London's card; the Analyst drives back to Mexico City and shuttles to Shanghai.
  main: {
    app: 'feverline',
    seed: 1,
    env: { FEVERLINE_SEATS: 'p', FEVERLINE_SETUP: '0', FEVERLINE_MAP: '0', FEVERLINE_SEED: '14', FEVERLINE_AGENTS: '2' },
    commandsAt: [[400, `screen watch ${WATCH.join(' ')}`]],
    log: LOG,
    frames: 9989,
    pad: [[964, 'south'], [3619, 'south'], [3709, 'south'], [3811, 'south'], [3919, 'south'], [4248, 'south'], [4332, 'south'], [4416, 'south'], [4918, 'south'], [5515, 'south'], [6110, 'south'], [6399, 'south'], [6416, 'left'], [6590, 'south'], [6959, 'south'], [7011, 'down'], [7023, 'down'], [7279, 'south'], [7407, 'south'], [7548, 'left'], [7560, 'left'], [7858, 'south'], [7920, 'right'], [8178, 'south'], [8421, 'left'], [8433, 'left'], [8445, 'left'], [8457, 'left'], [8469, 'up'], [8481, 'left'], [8611, 'south'], [8653, 'right'], [8665, 'right'], [8870, 'south'], [9122, 'south'], [9212, 'south'], [9302, 'south'], [9392, 'south'], [9482, 'south'], [9572, 'south'], [9662, 'south'], [9752, 'south'], [9842, 'south'], [9932, 'south']],
    expect: [
      { frame: 4152, state: { 'feverline.agent': 1, 'feverline.decisions': 4, 'feverline.phase': 0 }, why: 'the Analyst drove four times; the Engineer is up' },
      { frame: 5383, state: { 'feverline.outbreaks': 3, 'feverline.agent': 0, 'feverline.cures': 0 }, why: 'the surge and the outbreak chain; the Analyst is up' },
      { frame: 6800, state: { 'feverline.cures': 1, 'feverline.decisions': 12, 'feverline.agent': 1 }, why: 'Ember cured; the Engineer is up' },
      { frame: 7300, state: { 'feverline.mode': 2, 'feverline.decisions': 13 }, why: 'the Engineer drove to Caracas and opened the share list' },
      { frame: 7420, state: { 'feverline.mode': 1, 'feverline.decisions': 14 }, why: 'she took the Caracas card' },
      { frame: 8200, state: { 'feverline.decisions': 16, 'feverline.agent': 1, 'feverline.phase': 1 }, why: 'the charter and the flight; her draws' },
      { frame: 8880, state: { 'feverline.decisions': 18, 'feverline.agent': 0 }, why: 'the Analyst drove to Mexico City and shuttled to Shanghai' },
      { frame: 9989, state: { 'feverline.decisions': 24, 'feverline.cures': 1 }, why: 'play goes on' },
    ],
    // the share list, the charter, the flight and the shuttle as each is confirmed (look at them)
    shots: [7300, 7850, 8175, 8600, 8880],
    async build(play) {
      const actionsBy = (agent, decisions) => (s) => s['feverline.agent'] === agent && s['feverline.phase'] === 0 && s['feverline.decisions'] === decisions && !s['feverline.help'];
      // the how-to-play card opens with the match: the goal scene runs over it, and the card closes at its end
      const G = await when(play, (s) => s['feverline.matches'] >= 1 && s['feverline.help'] === 1, 'the how-to-play card');
      await play.mark('scene goal');
      const pts = await cityPoints(play);
      await pressAt(play, G + fr(T.goal.dur - 0.7));
      const TB = G + fr(T.goal.dur);
      await play.until(TB); await play.mark('scene table');
      // the Analyst's turn: four drives (Bei'an, Magadan, Calgary, Los Angeles); the ocean as the last line starts
      const U = TB + fr(T.table.dur);
      await play.until(U); await play.mark('scene turn');
      await pressAt(play, U + fr(T.turn.at[2] + 0.8));
      await pressAt(play, U + fr(T.turn.at[2] + 2.3));
      await pressAt(play, U + fr(T.turn.at[3] + 0.3));
      await pressAt(play, U + fr(T.turn.at[3] + 2.1));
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
      // the Analyst again: drive to Mexico City, cure Ember, treat Mexico City, drive to Caracas
      const R2 = await when(play, actionsBy(0, 8), "the Analyst's second turn", 4);
      const C = R2 + 30;
      await play.until(C); await play.mark('scene cure');
      await pressAt(play, C + fr(T.cure.at[0] + 1.6));
      await pressAt(play, C + fr(T.cure.at[2] - 0.6));
      await pressAt(play, C + fr(T.cure.at[3] + 2.8));
      await goCity(play, pts, CITY.caracas, C + fr(T.cure.dur - 0.6));
      // the Engineer's third turn: drive to Caracas, take its card from the Analyst, charter to Shanghai, fly to London
      const R3 = await when(play, actionsBy(1, 12), "the Engineer's third turn", 4);
      const S = R3 + 30;
      await play.until(S); await play.mark('scene share');
      await goCity(play, pts, CITY.caracas, S + fr(T.share.at[0] + 1.8));
      await play.until(S + fr(T.share.at[0] + 1.8) + 50);
      let s = await play.state(), p = plates(s);
      await walkTo(play, p[p.length - 2]);
      await pressAt(play, S + fr(T.share.at[1] + 3.4)); // the share list opens
      await play.wait(8);
      s = await play.state(), p = plates(s);
      if (p.length !== 2) throw new Error(`build: the share list has ${p.length} plates, want the take and Back`);
      await walkTo(play, p[0]);
      await pressAt(play, S + fr(T.share.at[2] + 0.9)); // take Caracas
      const F = S + fr(T.share.dur);
      await play.until(F); await play.mark('scene flights');
      await goCity(play, pts, CITY.shanghai, F + fr(T.flights.at[0] + 4.6)); // charter, spending Caracas
      await play.until(F + fr(T.flights.at[0] + 4.6) + 60);
      await goCity(play, pts, CITY.london, F + fr(T.flights.at[1] + 2.6)); // fly, spending London
      await when(play, (s) => s['feverline.phase'] === 1, 'the Engineer drawing again'); await play.mark('draw 3');
      // the Analyst's fourth turn: drive to Mexico City, shuttle to Shanghai
      const R4 = await when(play, actionsBy(0, 16), "the Analyst's fourth turn", 4);
      const H = R4 + 30;
      await play.until(H); await play.mark('scene shuttle');
      await goCity(play, pts, CITY.mexicoCity, H + fr(T.shuttle.at[0] + 2.6));
      await play.until(H + fr(T.shuttle.at[0] + 2.6) + 40);
      await goCity(play, pts, CITY.shanghai, H + fr(T.shuttle.at[1] + 1.6)); // shuttle
      // the tips run over more play: the person confirms the suggestion every second and a half
      const TP = H + fr(T.shuttle.dur) + 20;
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
    controlEnv: { FEVERLINE_SETUP: '1' }, // straight into the match, no setup card: must miss the expect entry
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
    // the discard (the Engineer holds nine cards), the last cure and the win
    shots: [1365, 1900, 1960, 2100, 2290],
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

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the board, its cities and the HUD stay put.
// The pieces that move (the pawns, the cursor, the flipped fever card, the track markers, the clinics as they are built)
// are followed through the engine's screen tracking: the main capture sends `screen watch` for WATCH once the pawns exist
// (cart frame 400) and each target reads its slot of the field screen.box. The clinics are one slot a city (Clinic for
// city 0, Clinic7 for city 6), made once, so a slot is the city's clinic for the whole match.
export const targets = {
  pawnAnalyst: { source: { field: 'screen.box', index: 0 }, capture: 'main', pad: 2 }, // Pawn0
  pawnEngineer: { source: { field: 'screen.box', index: 8 }, capture: 'main', pad: 2 }, // Pawn1
  cursor: { source: { field: 'screen.box', index: 16 }, capture: 'main', pad: 4 }, // Marker
  feverFlip: { source: { field: 'screen.box', index: 24 }, capture: 'main', pad: 2 }, // FeverFlip
  rateMarker: { source: { field: 'screen.box', index: 32 }, capture: 'main', pad: 4 }, // RateMarker
  outbreakMarker: { source: { field: 'screen.box', index: 40 }, capture: 'main', pad: 4 }, // OutbreakMarker
  clinicMexico: { source: { field: 'screen.box', index: 48 }, capture: 'main', pad: 2 }, // Clinic7 (city 6, Mexico City)
  clinicShanghai: { source: { field: 'screen.box', index: 56 }, capture: 'main', pad: 2 }, // Clinic (city 0, Shanghai)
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
  handEngineer: { box: [972, 916, 930, 104] },
  discardPlates: { box: [1474, 278, 440, 416] }, // the ending capture's discard lists (nine cards in two columns, then eight in one)
  actionsAnalyst: { box: [140, 902, 380, 38] },
  cureLine: { box: [350, 802, 660, 34] },      // the move line: the cure spends three Ember cards
  infoLine: { box: [340, 796, 720, 36] },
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
    { text: 'Your agents sit along the bottom, with the city cards in their hands. Their pawns stand on the map.',
      ring: [{ target: 'panels', for: 3.4 }, { target: 'pawnAnalyst', at: 3.6 }, { target: 'pawnEngineer', at: 3.6 }], caption: 'top' },
    { text: 'Each agent has a power. The Analyst cures with one card fewer, and the Engineer builds clinics for free.', ring: { target: 'panels', at: 1.6 }, caption: 'top' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 3032 }, lines: [
    { text: 'On your turn, your agent takes four actions.', ring: 'actionsAnalyst', caption: 'top' },
    { text: 'The cursor starts on a good choice, and the line just above the prompt bar says what it does.',
      ring: [{ target: 'cursor', for: 2.4 }, { target: 'infoLine', at: 2.6 }], caption: 'top' },
    { text: 'Driving moves your agent along a road to the next city.', ring: 'pawnAnalyst', caption: 'top' },
    { text: 'The Analyst drives across the ocean to Los Angeles.', ring: 'pawnAnalyst', caption: 'top' },
  ] },
  { id: 'draw', clip: { capture: 'main', from: 3925, to: 4110, speed: 0.35 }, lines: [
    { text: 'After four actions, you draw two city cards.', ring: 'cityDeck' },
    { text: 'Then the fever spreads. Flip as many fever cards as the spread rate, and each city flipped gets a cube.',
      ring: [{ target: 'feverFlip', at: 0, for: 3.0 }, { target: 'topSpread', at: 3.2 }] },
  ] },
  { id: 'engineer', clip: { capture: 'main', from: 4152 }, lines: [
    { text: 'Now it\'s the Engineer\'s turn. She drives over to Mexico City, one road at a time.', ring: 'pawnEngineer', caption: 'top' },
    { text: 'Fevers are cured at clinics. A clinic usually costs the card of your city, but the Engineer builds one for free.', ring: { target: 'buildPlate', at: 1.0 }, caption: 'top' },
  ] },
  { id: 'surge', clip: { capture: 'main', from: 4978, to: 5180, speed: 0.5 }, lines: [
    { text: 'Then trouble. One of her two new cards is a surge.', ring: { target: 'banner', at: 0.6 } },
    { text: 'A surge raises the spread rate, puts three cubes on a fresh city, and shuffles the used fever cards back on top.',
      ring: [{ target: 'rateMarker', for: 2.4 }, { target: 'mexicoCity', at: 2.6, for: 1.8 }, { target: 'feverDeck', at: 4.6 }] },
    { text: 'So the cities that just got sick will come up again soon.', ring: 'feverDeck' },
  ] },
  { id: 'outbreak', clip: { capture: 'main', from: 5176, to: 5352, speed: 0.4 }, lines: [
    { text: 'And here it comes. Mexico City already has three cubes, so a fourth makes it break out.', zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'mexicoCity', at: 0.4 } },
    { text: 'Every city on its roads gets a cube instead. A city that already has three breaks out too, and the chain goes on.', zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'stJohns', at: 3.0 } },
    { text: 'That makes three outbreaks. At eight, the team loses.', ring: ['outbreakMarker', 'topOutbreaks'] },
  ] },
  { id: 'cure', clip: { capture: 'main', from: 5383 }, lines: [
    { text: 'Back to the Analyst. She drives to the new clinic in Mexico City.', ring: [{ target: 'pawnAnalyst', for: 3.0 }, { target: 'clinicMexico', at: 2.4 }], caption: 'top' },
    { text: 'To cure a fever, stand at a clinic and spend cards of its color. Most agents need four here, but the Analyst needs three.',
      ring: [{ target: 'curePlate', at: 0.4, for: 3.4 }, { target: 'cureLine', at: 4.0 }], caption: 'top' },
    { text: 'Ember is cured!', ring: 'topEmber' },
    { text: 'Treating takes one cube off your city. Once a fever is cured, one treat clears every cube of it.', zoom: { target: 'cubeRegion', scale: 1.25 }, ring: { target: 'mexicoCity', at: 2.4 } },
  ] },
  { id: 'share', clip: { capture: 'main', from: 6815 }, lines: [
    { text: 'The Engineer drives to Caracas, where the Analyst stands.', ring: 'pawnEngineer', caption: 'top' },
    { text: 'Two agents in the same city can share: give or take the card of that city.', ring: [{ target: 'pawnEngineer', for: 2.0 }, { target: 'pawnAnalyst', for: 2.0 }, { target: 'sharePlate', at: 2.2 }], caption: 'top' },
    { text: 'She takes the Caracas card from the Analyst.', ring: 'handEngineer', caption: 'top' },
  ] },
  { id: 'flights', clip: { capture: 'main', from: 7546 }, lines: [
    { text: 'Holding the card of the city you are in, you can charter a flight to any city. She spends Caracas and flies to Shanghai.', ring: 'pawnEngineer', caption: 'top' },
    { text: 'Or spend a city\'s card to fly straight to that city. She spends London and lands there.', ring: 'pawnEngineer', caption: 'top' },
  ] },
  { id: 'shuttle', clip: { capture: 'main', from: 8419 }, lines: [
    { text: 'Clinics are linked. From one clinic, you can shuttle to any other without spending a card.', ring: ['clinicMexico', 'clinicShanghai'], caption: 'top' },
    { text: 'The Analyst drives to Mexico City, then shuttles to Shanghai.', ring: 'pawnAnalyst', caption: 'top' },
  ] },
  { id: 'discard', clip: { capture: 'ending', from: 1340, to: 1400, speed: 0.3 }, lines: [
    { text: 'You can hold seven cards. Draw more, and you pick one to throw away.', ring: [{ target: 'discardPlates', at: 1.0, for: 2.2 }, 'handEngineer'], caption: 'top' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 1890 }, lines: [
    { text: 'Keep it up, turn after turn, until all four fevers are cured.', ring: { target: 'topFevers', at: 0.8 } },
    { text: 'Then the whole team wins together!', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 9062 }, lines: [
    { text: 'A few tips. Every card is face up, so plan the whole team\'s moves together.', ring: { target: 'panels', at: 1.4 }, caption: 'top' },
    { text: 'Watch the cities with red rings, and treat them before their cards come back around.', ring: { target: 'map', at: 0.8 } },
    { text: 'And gather one color in one agent\'s hand, so she can cure it sooner.', ring: { target: 'handAnalyst', at: 0.8 }, caption: 'top' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to hold the line. Have fun!' },
  ] },
];
