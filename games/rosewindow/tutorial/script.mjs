// Rose Window's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'rosewindow',
  title: 'Rose Window',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f2b24c',
  tagline: 'Draft glass dice and set them into a stained glass window lit from behind.',
};

const LOG = ['game.round', 'game.phase', 'game.turn', 'game.busy', 'game.plen', 'game.help', 'game.over', 'game.moves',
  'game.cpu_moves', 'game.person_kinds', 'game.favour', 'game.score', 'game.track_sum', 'game.winners', 'game.ntargets', 'game.cursor'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.94, at: [0.60, 4.21, 9.10] },
  frames: { dur: 14.14, at: [0.60, 6.57, 9.27] },
  table: { dur: 18.66, at: [0.60, 6.58, 9.98, 14.85] },
  pool: { dur: 13.82, at: [0.60, 6.05] },
  place: { dur: 12.22, at: [0.60, 3.91, 6.35, 9.38] },
  bram: { dur: 5.81, at: [0.60] },
  rules: { dur: 18.99, at: [0.60, 5.24, 11.08, 15.52] },
  tools: { dur: 15.47, at: [0.60, 6.98, 12.24] },
  pass: { dur: 8.39, at: [0.60, 3.57] },
  track: { dur: 6.09, at: [0.60] },
  tips: { dur: 16.30, at: [0.60, 4.91, 8.27, 12.47] },
};
const fr = (s) => Math.round(s * 60);

// the game's choice kinds (src/game.h): a choice's code is kind << 8 | index
const DIE = 1, TOOL = 3, BELL = 4;
const kindOf = (code) => code >> 8;

/** confirm (or another button) at an exact frame: run up to it, then press (at once when that frame has passed) */
async function pressAt(play, at, button = 'south') {
  const now = await play.now();
  if (at - 4 < now) at = now + 4;
  await play.until(at - 4);
  await play.tap(button);
}
/** the person (seat 0, Rosa) may choose: her turn, nothing moving, nothing chosen yet */
const mine = (s) => s['game.turn'] === 0 && s['game.ntargets'] > 0 && !s['game.busy'] && !s['game.over'] && !s['game.help'] && s['game.plen'] === 0;
/** the targets of one kind, as their indexes */
const ofKind = (s, k) => Array.from({ length: s['game.ntargets'] }, (_, i) => i).filter((i) => kindOf(s['game.target_code'][i]) === k);
/** walk the cursor with the d-pad to target i, one press at a time, toward it on the picture */
async function walkTo(play, i) {
  let s = await play.state();
  const want = s['game.target_code'][i];
  for (let n = 0; n < 24; n++) {
    if (s['game.cursor'] === want) return;
    const ci = s['game.target_code'].indexOf(s['game.cursor']);
    const px = s['game.target_px'];
    const dx = px[2 * i] - px[2 * ci], dy = px[2 * i + 1] - px[2 * ci + 1];
    await play.tap(Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up'), { after: 2, len: 3, settle: 9 });
    s = await play.state();
  }
  throw new Error(`the cursor never reached choice ${want}`);
}
/** one scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 120)}`); }
}
/** take the die the cursor offers, then set it where the see-through die shows */
async function takeAndSet(play, takeAt, setAt) {
  await pressAt(play, takeAt);
  await play.wait(6);
  if ((await play.state())['game.plen'] !== 1) throw new Error('confirm did not take the die');
  await play.mark('ghost');
  await pressAt(play, setAt);
}

export const captures = {
  // Rosa (a person on one pad) against Bram (a Normal computer), game seed 5. The person waits on each choice while it
  // is explained, then takes what the cursor offers (the game's suggestion); in round two the cursor visits a tool card
  // and the bell before she takes a die.
  main: {
    app: 'rosewindow',
    seed: 1,
    env: { ROSEWINDOW_SEATS: 'p,c1', ROSEWINDOW_SEED: '5' },
    log: LOG,
    frames: 9600,
    pad: [[1620, 'south'], [3732, 'south'], [4223, 'south'], [4802, 'south'], [5785, 'south'], [6118, 'right'], [6132, 'right'], [6146, 'up'], [7022, 'down'], [7212, 'left'], [7226, 'left'], [7240, 'left'], [7282, 'south'], [7342, 'south'], [7389, 'south'], [7429, 'south'], [7873, 'south'], [7923, 'south'], [8068, 'south'], [8118, 'south'], [8383, 'south'], [8433, 'south'], [8503, 'south'], [8553, 'south']],
    expect: [
      { frame: 3000, state: { 'game.phase': 1, 'game.round': 1 }, why: 'both frames chosen, round one under way' },
      { frame: 9600, state: { 'game.round': (r) => r >= 3, 'game.person_kinds': (k) => k[3] === 1 && k[0] >= 5 }, why: 'round three: Rosa chose a frame and set five dice or more' },
    ],
    shots: [200, 600, 1000, 1400, 1800, 2200, 2600, 3000, 3400, 3800, 4200, 4600, 5000, 5400, 5800, 6200, 6600, 7000, 7400, 7800, 8200, 8600, 9000, 9500],
    async build(play) {
      const S = {};
      // the frame choice: Rosa's two frames, left while the goal and the frames are explained, then the one offered
      await step(play, 'goal', async () => {
        const s = await play.waitFor(mine, { every: 2, what: 'the frame choice' });
        S.goal = s['cw.frame'];
        await play.mark('scene goal');
      });
      await step(play, 'frames', async () => {
        const F = S.goal + fr(T.goal.dur);
        await play.until(F); await play.mark('scene frames');
        await pressAt(play, F + fr(T.frames.dur - 0.8));
      });
      // Bram chooses his frame and the first dice roll out: the table is explained over the roll
      await step(play, 'table', async () => {
        await play.waitFor((s) => s['game.phase'] === 1, { every: 2, what: 'the draft' });
        S.table = await play.now();
        await play.mark('scene table');
      });
      await step(play, 'pool', async () => {
        await play.waitFor(mine, { every: 4, what: "Rosa's first pick" });
        S.pool = Math.max(await play.now() + 10, S.table + fr(T.table.dur));
        await play.until(S.pool); await play.mark('scene pool');
      });
      await step(play, 'place', async () => {
        const P = S.pool + fr(T.pool.dur);
        await play.until(P); await play.mark('scene place');
        await takeAndSet(play, P + fr(T.place.at[0] + 1.4), P + fr(T.place.at[3] + 0.8));
        S.bram = P + fr(T.place.dur);
      });
      // Bram picks twice (the order turns around), then Rosa's second pick of round one
      await step(play, 'bram', async () => {
        await play.until(S.bram); await play.mark('scene bram');
      });
      await step(play, 'rules', async () => {
        await play.waitFor(mine, { every: 4, what: "Rosa's second pick" });
        const R = Math.max(await play.now() + 10, S.bram + fr(T.bram.dur));
        await play.until(R); await play.mark('scene rules');
        await takeAndSet(play, R + fr(T.rules.at[0] + 1.2), R + fr(T.rules.dur - 0.8));
      });
      // round two: the cursor visits a tool card, then the bell, then Rosa takes the suggested die
      await step(play, 'tools', async () => {
        const s = await play.waitFor((x) => mine(x) && x['game.round'] === 2, { every: 4, what: "Rosa's first pick of round two" });
        S.tools = s['cw.frame'] + 20;
        S.cursor0 = s['game.cursor'];
        await play.until(S.tools); await play.mark('scene tools');
        await play.until(S.tools + fr(T.tools.at[0] + 0.8));
        const tools = ofKind(await play.state(), TOOL);
        if (!tools.length) throw new Error('no tool card lit');
        await walkTo(play, tools[0]);
        await play.mark('on a tool');
      });
      await step(play, 'pass', async () => {
        const P = (S.tools || (await play.now())) + fr(T.tools.dur);
        await play.until(P); await play.mark('scene pass');
        await play.until(P + fr(T.pass.at[0] + 0.4));
        const bell = ofKind(await play.state(), BELL);
        if (!bell.length) throw new Error('no bell lit');
        await walkTo(play, bell[0]);
        await play.mark('on the bell');
        // back to the die the game suggested, take it and set it where the see-through die shows
        await play.until(P + fr(T.pass.at[1] + 0.6));
        const s = await play.state();
        const back = s['game.target_code'].indexOf(S.cursor0);
        await walkTo(play, back >= 0 && back < s['game.ntargets'] ? back : ofKind(s, DIE)[0]);
        const f = await play.now();
        await takeAndSet(play, f + 30, f + 90);
        S.track = P + fr(T.pass.dur);
      });
      // Bram's picks, Rosa's second pick (the suggestion), then the leftover die goes to the round track
      await step(play, 'track', async () => {
        const s = await play.waitFor((x) => (mine(x) && x['game.round'] === 2) || x['game.round'] >= 3, { every: 4, what: "Rosa's second pick of round two" });
        if (s['game.round'] === 2) { const f = await play.now(); await takeAndSet(play, f + 20, f + 60); }
        await play.waitFor((x) => x['game.round'] >= 3, { every: 2, what: 'round three' });
        await play.until(Math.max(await play.now(), S.track || 0));
        S.trackAt = await play.now();
        await play.mark('scene track');
      });
      // the tips run over round three: Rosa takes the suggestion each time her turn comes
      await step(play, 'tips', async () => {
        const TP = (S.trackAt || (await play.now())) + fr(T.track.dur);
        await play.until(TP); await play.mark('scene tips');
        const END = TP + fr(T.tips.dur);
        while ((await play.now()) < END - 120) {
          const s = await play.waitFor((x) => mine(x) || x['cw.frame'] >= END - 120, { every: 5, what: 'a turn or the end' });
          if (s['cw.frame'] >= END - 120) break;
          const f = s['cw.frame'];
          await takeAndSet(play, f + 40, f + 90);
        }
      });
      await play.until(Math.max((await play.now()) + 1, 9600));
      await play.mark('end');
    },
  },
  // The same match played to its end with short waits: the person confirms the suggestion every 20 frames, as the
  // newcomer gate does; the windows score.
  ending: {
    app: 'rosewindow',
    seed: 1,
    env: { ROSEWINDOW_SEATS: 'p,c1', ROSEWINDOW_SEED: '5', ROSEWINDOW_FAST: '1' },
    log: LOG,
    frames: 4000,
    pad: [[10, 'south'], [33, 'south'], [56, 'south'], [79, 'south'], [102, 'south'], [125, 'south'], [148, 'south'], [171, 'south'], [194, 'south'], [217, 'south'], [240, 'south'], [263, 'south'], [286, 'south'], [309, 'south'], [332, 'south'], [355, 'south'], [378, 'south'], [401, 'south'], [424, 'south'], [447, 'south'], [470, 'south'], [493, 'south'], [516, 'south'], [539, 'south'], [562, 'south'], [585, 'south'], [608, 'south'], [631, 'south'], [654, 'south'], [677, 'south'], [700, 'south'], [723, 'south'], [746, 'south'], [769, 'south'], [792, 'south'], [815, 'south'], [838, 'south'], [861, 'south'], [884, 'south'], [907, 'south'], [930, 'south'], [953, 'south'], [976, 'south'], [999, 'south'], [1022, 'south'], [1045, 'south'], [1068, 'south'], [1091, 'south'], [1114, 'south'], [1137, 'south'], [1160, 'south'], [1183, 'south'], [1206, 'south'], [1229, 'south'], [1252, 'south'], [1275, 'south'], [1298, 'south'], [1321, 'south'], [1344, 'south'], [1367, 'south'], [1390, 'south'], [1413, 'south'], [1436, 'south'], [1459, 'south'], [1482, 'south'], [1505, 'south'], [1528, 'south'], [1551, 'south'], [1574, 'south'], [1597, 'south'], [1620, 'south'], [1643, 'south'], [1666, 'south'], [1689, 'south'], [1712, 'south'], [1735, 'south'], [1758, 'south'], [1781, 'south'], [1804, 'south'], [1827, 'south'], [1850, 'south']],
    expect: [{ frame: 4000, state: { 'game.over': 1, 'game.round': 10 }, why: 'ten rounds played, the windows scored' }],
    shots: [1000, 1500, 2000, 2400, 2800, 3200, 3600, 3990],
    async build(play) {
      let round = 0;
      await step(play, 'scoring', async () => {
        for (;;) {
          const f = await play.now();
          await pressAt(play, f + 8);
          await play.until(f + 20);
          const s = await play.state();
          if (s['game.round'] !== round) { round = s['game.round']; await play.mark(`round ${round}`); }
          if (s['game.over']) break;
          if (f > 3700) throw new Error('the match did not end');
        }
        await play.mark('scene scoring');
      });
      await play.until(Math.max((await play.now()) + 1, 4000));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the two seat table of the shots (main 1000, 3000; ending
// 2400). The camera never moves; the cursor's tooltip panel sits at the left, over nothing the lines ring.
export const targets = {
  roundLine: { box: [20, 10, 290, 85] },        // "Round 1 of 10" and the order of turns
  goals: { box: [365, 165, 430, 215] },         // the three goal cards and their names
  tools: { box: [1125, 140, 440, 240] },        // the three tool cards, their names and prices
  pool: { box: [690, 380, 440, 90] },           // the bag and the dice rolled out of it
  bell: { box: [1135, 400, 90, 70] },
  track: { box: [540, 65, 700, 75] },           // the round track's words and its ten places
  windowRosa: { box: [510, 478, 425, 345] },
  windowBram: { box: [990, 478, 425, 345] },
  plateRosa: { box: [513, 828, 422, 120] },
  plateBram: { box: [985, 828, 422, 120] },
  favorRosa: { box: [792, 834, 140, 108] },     // Rosa's beads and the favour count
  colourRosa: { box: [686, 843, 86, 90] },      // Rosa's own colour
  frameOffers: { box: [560, 290, 850, 425] },   // the two frames offered and their plates
  offerBeads: { box: [800, 632, 590, 78] },     // the beads each offered frame starts with
  result: { box: [362, 105, 1196, 420] },
  resultGoals: { box: [868, 212, 124, 185] },
  resultColour: { box: [1003, 212, 124, 185] },
  resultFavor: { box: [1138, 212, 124, 185] },
  resultEmpty: { box: [1273, 212, 124, 185] },
  resultTotal: { box: [1408, 212, 124, 185] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Rose Window.' },
    { text: 'You build a stained glass window out of colored glass dice, lit from behind.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 44 }, lines: [
    { text: 'Each player has a window of four rows and five panes.' },
    { text: 'Over ten rounds you fill it with dice, and the best window scores the most points.' },
    { text: 'Let\'s play a game against the computer and see how it works.' },
  ] },
  { id: 'frames', clip: { capture: 'main', from: 820 }, lines: [
    { text: 'First, choose one of two frames. Its marked panes take only one color, or only one number.', ring: 'frameOffers' },
    { text: 'A harder frame starts you with more favor.', ring: 'offerBeads' },
    { text: 'Favor is the little glass beads by your window. You spend them on tools.', ring: 'favorRosa' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 1663 }, lines: [
    { text: 'Here is the table. The goal cards on the left pay points at the end, and they count for everyone.', ring: 'goals' },
    { text: 'The tool cards on the right bend the rules, for a price.', ring: 'tools' },
    { text: 'Each window has a plate with its player\'s name, their favor, and their own color.', ring: ['plateRosa', 'plateBram'], caption: 'top' },
    { text: 'The round, and the order of turns, are at the top left.', ring: 'roundLine' },
  ] },
  { id: 'pool', clip: { capture: 'main', from: 2783 }, lines: [
    { text: 'Each round, dice come out of the bag and roll into the pool: two for each player, plus one.', ring: 'pool' },
    { text: 'You take turns picking one die. The order goes first to last, then back again, so everyone picks twice each round.', ring: 'roundLine' },
  ] },
  { id: 'place', clip: { capture: 'main', from: 3612 }, lines: [
    { text: 'Pick a die, and every space where it fits will light up.', ring: 'windowRosa', caption: 'top' },
    { text: 'A see through die shows where it will land.', ring: 'windowRosa', caption: 'top' },
    { text: 'Your first die goes on an edge or a corner pane.', ring: 'windowRosa', caption: 'top' },
    { text: 'Confirm, and the die is set for good.', ring: 'windowRosa', caption: 'top' },
  ] },
  { id: 'bram', clip: { capture: 'main', from: 4345 }, lines: [
    { text: 'Now the computer picks. The order has turned around, so it picks twice in a row.', ring: 'windowBram', caption: 'top' },
  ] },
  { id: 'rules', clip: { capture: 'main', from: 4694 }, lines: [
    { text: 'Every die after that must touch one already set, at a side or a corner.', ring: 'windowRosa', caption: 'top' },
    { text: 'A pane marked with a color takes only that color. A pane with a number takes only that number.', ring: 'windowRosa', caption: 'top' },
    { text: 'And dice that sit side by side may never share a color or a number.', ring: 'windowRosa', caption: 'top' },
    { text: 'Don\'t worry: only the spaces you can use light up.', ring: 'windowRosa', caption: 'top' },
  ] },
  { id: 'tools', clip: { capture: 'main', from: 6032 }, lines: [
    { text: 'Before you set a die, you may use one tool card. Tools change a number, roll again, or move a die.', ring: 'tools' },
    { text: 'The first time anyone uses a tool, it costs one bead. After that, it costs two.', ring: ['tools', 'favorRosa'] },
    { text: 'Rest the cursor on anything to read what it does.', ring: 'tools' },
  ] },
  { id: 'pass', clip: { capture: 'main', from: 6960 }, lines: [
    { text: 'If no die suits you, ring the bell to pass.', ring: 'bell' },
    { text: 'Passing is allowed, but every space you leave empty costs you at the end.', ring: 'windowRosa', caption: 'top' },
  ] },
  { id: 'track', clip: { capture: 'main', from: 7468 }, lines: [
    { text: 'The die nobody takes goes onto the round track at the top, and a new round begins.', ring: 'track' },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: 1720 }, lines: [
    { text: 'After ten rounds, the windows score.', ring: 'result' },
    { text: 'The goal cards on the table score for every window. One might pay for each row with five different colors.', ring: 'resultGoals' },
    { text: 'Your own color, the gem by your window, scores the numbers on its dice.', ring: 'resultColour' },
    { text: 'Each glass bead you have left is a point, and each empty space costs one.', ring: ['resultFavor', 'resultEmpty'] },
    { text: 'The highest total wins. Playing alone, you try to beat the round track.', ring: 'resultTotal' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 7833 }, lines: [
    { text: 'A few tips. Keep room for the colors and numbers your frame asks for.', ring: 'windowRosa', caption: 'top' },
    { text: 'Fill your window. Every empty pane costs a point.', ring: 'windowRosa', caption: 'top' },
    { text: 'Watch the other windows too. The die you take might be the one they need.', ring: 'windowBram', caption: 'top' },
    { text: 'And save your favor for the moment a tool really helps.', ring: 'favorRosa', caption: 'top' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to light up your window. Have fun!' },
  ] },
];
