// Tramontane's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'tramontane',
  title: 'Tramontane',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e8584a',
  tagline: 'Two fleets, five winds. Sail by the winds you hold, and hand each one to your rival.',
  heardAs: { squall: ['squal'] }, // a wind's name, said right, that the recognizer spells another way
};

const LOG = ['game.turn', 'game.phase', 'game.ply', 'game.result', 'game.end_reason', 'game.help', 'game.help_page', 'game.picks',
  'game.cursor', 'game.hands', 'game.person_kinds', 'game.cpu_moves', 'game.human_moves'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 11.19, at: [0.60, 2.34, 7.86] },
  winds: { dur: 4.83, at: [0.60] },
  table: { dur: 31.81, at: [0.60, 7.54, 13.94, 19.03, 22.01, 27.10] },
  card: { dur: 16.82, at: [0.60, 5.03, 9.71] },
  turn: { dur: 15.24, at: [0.60, 6.83, 8.73, 12.84] },
  swap: { dur: 17.35, at: [0.60, 6.51, 11.89] },
};
const fr = (s) => Math.round(s * 60);

// the game's phases (src/match.h) and what a pick is (game.pick_code: a wind 100 + card, a ship its square, a square
// 1000 + the move's kind: 0 sail, 1 sink, 2 the lead boat into the other harbor)
const PH_WIND = 1, PH_SHIP = 2, PH_TARGET = 3;
const SINK = 1001, HARBOR = 1002;

/** a press at an exact frame: run up to it, then press (at once when that frame has passed) */
async function pressAt(play, at, button = 'south') {
  const now = await play.now();
  if (at - 4 < now) at = now + 4;
  await play.until(at - 4);
  await play.tap(button);
}
/** Crimson (the person) is to choose a wind: her turn, the card shut, the game going on */
const mine = (s) => s['game.turn'] === 0 && s['game.phase'] === PH_WIND && !s['game.help'] && s['game.result'] === 0 && s['game.picks'] > 0;
/** step the cursor through the lit picks with the shoulder, one press at a time, to pick i */
async function stepTo(play, i) {
  for (let n = 0; n < 34; n++) {
    const s = await play.state();
    if (s['game.cursor'] === i) return;
    await play.tap('r', { after: 2, len: 3, settle: 7 });
  }
  throw new Error(`the cursor never reached pick ${i}`);
}
/** one scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 120)}`); }
}
/** the person's turn, as a player looks it over: each wind, each boat it can sail, and a square that sinks a boat or
 * takes the other harbor if one is lit; otherwise the first wind, boat and square */
async function playTurn(play) {
  const want = (s) => { const c = s['game.pick_code']; for (const k of [HARBOR, SINK]) { const i = c.findIndex((x, j) => j < s['game.picks'] && x === k); if (i >= 0) return i; } return -1; };
  for (let w = 0; w < 2; w++) {
    await stepTo(play, w);
    await play.tap('south', { after: 6, settle: 10 });
    let s = await play.state();
    if (s['game.phase'] !== PH_SHIP) return 'pass';
    const ships = s['game.picks'];
    for (let j = 0; j < ships; j++) {
      await stepTo(play, j);
      await play.tap('south', { after: 6, settle: 10 });
      s = await play.state();
      const t = want(s);
      if (s['game.phase'] === PH_TARGET && t >= 0) {
        await stepTo(play, t);
        await play.mark(s['game.pick_code'][t] === SINK ? 'red square' : 'harbor square');
        await play.wait(70);
        await play.tap('south');
        return s['game.pick_code'][t] === SINK ? 'sink' : 'harbor';
      }
      await play.tap('east', { after: 4, settle: 8 }); // back to the boats
    }
    await play.tap('east', { after: 4, settle: 8 }); // back to the winds
  }
  // nothing sinks: the first wind, the first boat, the first square
  await stepTo(play, 0);
  await play.tap('south', { after: 10, settle: 20 });
  if ((await play.state())['game.phase'] !== PH_SHIP) return 'pass';
  await play.tap('south', { after: 14, settle: 20 });
  await play.tap('south', { after: 20, settle: 10 });
  return 'sail';
}

export const captures = {
  // Crimson (a person on one pad) against Cobalt (an Easy computer), match seed 2026, whose deal has Crimson sail first.
  // The how-to-play card opens with the match: its first page for the goal, its second for the winds, then confirm
  // shuts it. The first turn is walked through at the narration's pace (the first wind, boat and square). After that the
  // person looks over each wind and boat for a square that sinks a boat or takes the harbor, and otherwise sails the
  // first choice, until the match ends.
  main: {
    app: 'tramontane',
    seed: 1,
    env: { TRAMONTANE_SEATS: 'p:c0', TRAMONTANE_SEED: '2026' },
    log: LOG,
    frames: 9000,
    pad: [[703, 'right'], [967, 'south'], [4157, 'south'], [4351, 'south'], [4735, 'south'], [5882, 'south'], [5901, 'south'], [5918, 'east'], [5931, 'r'], [5947, 'south'], [5964, 'east'], [5977, 'r'], [5993, 'south'], [6010, 'east'], [6023, 'r'], [6039, 'south'], [6056, 'east'], [6071, 'east'], [6084, 'r'], [6100, 'south'], [6119, 'south'], [6136, 'east'], [6149, 'r'], [6165, 'south'], [6182, 'east'], [6195, 'r'], [6211, 'south'], [6228, 'east'], [6241, 'r'], [6257, 'south'], [6274, 'east'], [6287, 'r'], [6303, 'south'], [6320, 'east'], [6335, 'east'], [6348, 'r'], [6368, 'south'], [6405, 'south'], [6448, 'south'], [6571, 'south'], [6590, 'south'], [6677, 'south'], [6802, 'south'], [6821, 'south'], [6838, 'east'], [6851, 'r'], [6867, 'south'], [6884, 'east'], [6897, 'r'], [6913, 'south'], [6930, 'east'], [6943, 'r'], [6959, 'south'], [6976, 'east'], [6991, 'east'], [7004, 'r'], [7020, 'south'], [7039, 'south'], [7056, 'east'], [7069, 'r'], [7085, 'south'], [7102, 'east'], [7115, 'r'], [7131, 'south'], [7148, 'east'], [7163, 'east'], [7176, 'r'], [7196, 'south'], [7233, 'south'], [7276, 'south'], [7383, 'south'], [7402, 'south'], [7419, 'east'], [7432, 'r'], [7448, 'south'], [7465, 'east'], [7478, 'r'], [7494, 'south'], [7511, 'east'], [7526, 'east'], [7539, 'r'], [7555, 'south'], [7574, 'south'], [7591, 'east'], [7604, 'r'], [7620, 'south'], [7637, 'east'], [7650, 'r'], [7666, 'south'], [7683, 'east'], [7696, 'r'], [7712, 'south'], [7729, 'east'], [7744, 'east'], [7757, 'r'], [7777, 'south'], [7814, 'south'], [7857, 'south']],
    expect: [
      // (set after the pool job from its replay log, main-check.json: ply 2 from frame 4840, Cobalt's win from 7940)
      { frame: 5000, state: { 'game.help': 0, 'game.ply': (p) => p >= 2 }, why: 'the card shut, Crimson and Cobalt have sailed' },
      { frame: 7000, state: { 'game.person_kinds': (k) => k[1] === 1 }, why: 'Crimson sank a Cobalt boat' },
      { frame: 9000, state: { 'game.result': 2, 'game.end_reason': 1 }, why: 'Cobalt sank the Crimson lead boat and won' },
    ],
    shots: [300, 900, 1400, 2200, 3000, 3600, 3900, 4100, 4300, 4600, 4900, 5300, 5700, 6100, 6500, 6900, 7300, 7700, 8100, 8500, 8990],
    async build(play) {
      const S = {};
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => x['game.help'] === 1 && x['game.phase'] === PH_WIND, { every: 2, what: 'the how-to-play card' });
        S.goal = s['cw.frame'];
        await play.mark('scene goal');
      });
      await step(play, 'winds', async () => {
        S.winds = S.goal + fr(T.goal.dur);
        await play.until(S.winds); await play.mark('scene winds');
        await pressAt(play, S.winds + fr(0.5), 'right');
      });
      await step(play, 'table', async () => {
        S.table = S.winds + fr(T.winds.dur);
        await play.until(S.table);
        await pressAt(play, S.table + 4);
        await play.mark('scene table');
      });
      await step(play, 'card', async () => {
        S.card = S.table + fr(T.table.dur);
        await play.until(S.card); await play.mark('scene card');
      });
      // the first turn at the narration's pace
      await step(play, 'turn', async () => {
        await play.waitFor(mine, { every: 4, what: "Crimson's first turn" });
        S.turn = Math.max(await play.now(), S.card + fr(T.card.dur));
        await play.until(S.turn); await play.mark('scene turn');
        await pressAt(play, S.turn + fr(T.turn.at[0] + 4.0));   // the first wind: its squares glow
        await play.mark('wind chosen');
        await pressAt(play, S.turn + fr(T.turn.at[1] + 1.0));   // the first boat: its squares light, the ghost shows
        await play.mark('boat chosen');
        await pressAt(play, S.turn + fr(T.turn.at[3] + 1.4));   // sail
        S.swap = S.turn + fr(T.turn.dur);
      });
      await step(play, 'swap', async () => {
        await play.until(S.swap || (await play.now())); await play.mark('scene swap');
        await play.waitFor((x) => x['game.turn'] === 1, { every: 2, what: "Cobalt's turn" });
        await play.mark('cobalt to sail');
        await play.waitFor((x) => x['game.turn'] === 0 || x['game.result'] !== 0, { every: 2, what: 'Cobalt sailing' });
        await play.mark('cobalt sailed');
        await play.until(Math.max(await play.now(), S.swap + fr(T.swap.dur)));
      });
      // the match goes on: Crimson looks over her winds and boats each turn
      await step(play, 'play', async () => {
        let n = 0;
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || x['game.result'] !== 0 || x['cw.frame'] >= 8200, { every: 4, what: 'a turn or the end', limit: 9000 });
          if (s['game.result'] !== 0) break;
          if (s['cw.frame'] >= 8200) throw new Error('the match did not end by frame 8200');
          await play.wait(40);
          const what = await playTurn(play);
          await play.mark(`turn ${++n}: ${what}`);
        }
        await play.mark('over');
      });
      await play.until(Math.max((await play.now()) + 1, 9000));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the shots of the pool job (main 3000, 4900, 6900). The camera
// never moves. The winds lie where the fleet holding them sits: Crimson's two on the left, Cobalt's two on the right, the
// waiting wind at the outer edge beside the fleet that takes it next (left when Crimson is next).
export const targets = {
  help: { box: [276, 160, 1372, 680] },               // the how-to-play card (both pages)
  crimsonPanel: { box: [28, 28, 380, 124] },
  cobaltPanel: { box: [1512, 28, 382, 124] },
  status: { box: [700, 20, 520, 95] },          // whose turn and what to choose, the last sail under it
  chart: { box: [595, 340, 755, 655] },
  crimsonWinds: { box: [290, 378, 325, 580] },
  cobaltWinds: { box: [1322, 385, 295, 560] },
  waitingLeft: { box: [62, 515, 268, 265] },    // the waiting wind when Crimson takes it next
  waitingRight: { box: [1592, 515, 268, 265] }, // re-measure: the mirror of waitingLeft, not seen on a shot yet
  card: { box: [360, 378, 255, 265] },          // Crimson's top wind card (Bora at the start)
  cardTip: { box: [14, 565, 545, 420] },        // the cursor's words on the wind under it
  crimsonLead: { box: [890, 750, 145, 215] },
  cobaltLead: { box: [895, 295, 135, 185] },
  crimsonHarbor: { box: [895, 830, 135, 130] },
  cobaltHarbor: { box: [900, 370, 125, 100] },
  result: { box: [380, 400, 1160, 175] },       // the result banner over the chart
  prompt: { box: [346, 996, 1228, 54] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play this game.' },
    { text: 'Two fleets face off on a small sea chart, and the winds decide how every boat can sail.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'There are two ways to win.', ring: 'help' },
    { text: 'Either sink the other fleet\'s lead boat, or sail your own lead boat into the other fleet\'s harbor.', ring: 'help' },
    { text: 'This card shows the rules whenever you need them.', ring: 'help' },
  ] },
  { id: 'winds', clip: { capture: 'main', from: 673 }, lines: [
    { text: 'Its second page is all about the winds. We\'ll see them in play.', ring: 'help' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 982 }, lines: [
    { text: 'Here is the table. We sail the red fleet, Crimson, from the near edge. The computer sails the blue fleet, Cobalt.', ring: ['crimsonPanel', 'cobaltPanel'] },
    { text: 'Each fleet has a lead boat in the middle, the tall ship with the gold flag, and four smaller boats beside it.', ring: ['crimsonLead', 'cobaltLead'] },
    { text: 'The lead boat sails just like the small boats. It is simply the one you must protect.', ring: ['crimsonLead', 'cobaltLead'] },
    { text: 'The square a lead boat starts on is its harbor.', ring: ['crimsonHarbor', 'cobaltHarbor'] },
    { text: 'Five wind cards are in play. Each fleet holds two, and one waits at the side.', ring: ['crimsonWinds', 'cobaltWinds', 'waitingLeft'] },
    { text: 'The little flag on the first waiting wind shows which fleet sails first.', ring: 'waitingLeft' },
  ] },
  { id: 'card', clip: { capture: 'main', from: 2872 }, lines: [
    { text: 'A wind card shows a boat in the middle, and the squares it can reach from there.', ring: 'card', zoom: { target: 'card', scale: 1.3 } },
    { text: 'Every wind has a name, like Zephyr or Squall, and its own pattern of moves.', ring: 'cardTip' },
    { text: 'Forward on a card always points toward the other fleet. Each card is drawn the way it works for the fleet holding it.', ring: 'card' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 3881 }, lines: [
    { text: 'On your turn, choose one of the two wind cards in your hand. The squares it can reach glow on the chart.', ring: 'crimsonWinds' },
    { text: 'Then choose a boat to sail.', ring: 'chart' },
    { text: 'Then choose where it goes. A see through boat shows where it will land.', ring: 'chart' },
    { text: 'Your own boats block the way.', ring: 'chart' },
  ] },
  { id: 'swap', clip: { capture: 'main', from: 4795 }, lines: [
    { text: 'Now the clever part. The wind you used moves to the side, and you take the wind that was waiting.', ring: ['crimsonWinds', 'waitingLeft'] },
    { text: 'So the wind you just used is the next one your rival gets. Think before you hand it over!', ring: 'cobaltWinds' },
    { text: 'The cards pass back and forth all game, so the moves each fleet can make keep changing.', ring: ['crimsonWinds', 'cobaltWinds'] },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 6461, to: 6560 }, lines: [
    { text: 'Now Cobalt reads the wind and sails, by the same rules.', ring: ['status', 'cobaltWinds'] },
    { text: 'While it thinks, the line at the top says it is reading the wind.', ring: 'status' },
  ] },
  { id: 'sink', clip: { capture: 'main', from: 6560 }, lines: [
    { text: 'Sail onto an enemy boat to sink it. A square that would sink a boat glows red.', ring: 'chart' },
    { text: 'A sunk boat is gone for good.', ring: 'chart' },
    { text: 'The boats each fleet has left are shown in its panel at the top.', ring: ['crimsonPanel', 'cobaltPanel'] },
  ] },
  { id: 'pass', clip: { capture: 'main', from: 5300, to: 5800 }, lines: [
    { text: 'If none of your boats can sail, you still give one of your winds away.', ring: 'crimsonWinds' },
    { text: 'It doesn\'t happen often, but the wind still changes hands.', ring: 'crimsonWinds' },
  ] },
  { id: 'ending', clip: { capture: 'main', from: 7840 }, lines: [
    { text: 'Here, the computer sails onto our lead boat and sinks it. Cobalt takes the game.', ring: 'chart' },
    { text: 'The game ends the moment a lead boat sinks, or reaches the other harbor.', ring: 'result' },
    { text: 'And if the same position comes up three times, the game is a draw.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 7289 }, lines: [
    { text: 'A few tips. Watch the waiting wind. It tells you what your rival will hold next.', ring: 'waitingLeft' },
    { text: 'Look at both of your rival\'s winds before you sail, and keep your lead boat out of their reach.', ring: 'cobaltWinds' },
    { text: 'Before you sail next to an enemy boat, check whether one of its winds can reach you.', ring: 'chart' },
    { text: 'And a small boat can make good bait, if losing it opens a path to the lead boat.', ring: 'chart' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to set sail. Have fun!' },
  ] },
];
