// Crokinole's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'crokinole',
  title: 'Crokinole',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#d9a866',
  tagline: 'Flick your discs toward the hole in the middle, and knock theirs off the board.',
};

const LOG = ['game.phase', 'game.turn', 'game.round', 'game.rounds', 'game.shots', 'game.shots_round', 'game.over', 'game.overlay',
  'game.score', 'round.points', 'game.twenties', 'game.fouls', 'game.pad_shots', 'game.cpu_shots', 'game.standby_turns', 'game.replays',
  'board.discs', 'board.opposing', 'aim.pos', 'aim.aim', 'aim.meter', 'aim.charging', 'ghost.opp', 'match.finished'];
// the match's phases (game.h GP_*): aiming, a shot in flight, its result, the round's count card, the match over
const GP = { aim: 0, flight: 1, result: 2, round: 3, over: 4 };
const mine = (s) => s['game.phase'] === GP.aim && s['game.turn'] === 0 && !s['game.overlay'] && !s['aim.cpu'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 20.66, at: [0.6, 5.32, 10.49, 16.34] },
  table: { dur: 28.27, at: [0.6, 7.18, 11.58, 16.21, 22.32] },
  aim: { dur: 20.33, at: [0.6, 4.06, 8.51, 13.55, 16.14] },
  flick: { dur: 17.99, at: [0.6, 5.41, 8.84, 13.71] },
  cpu: { dur: 11.22, at: [0.6, 5.73] },
  hit: { dur: 20.32, at: [0.6, 7.01, 10.07, 13.37] },
};
const fr = (s) => Math.round(s * 60);
// where each scene of the main capture starts (cart frames after the how-to-play card opens, G): each starts where the
// one before it ends, so the clips run on without a jump
const G0 = 4; // the card opens a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'aim', 'flick', 'cpu', 'hit'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
  AT.rest = f;
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

// the shots' power (meter steps of 200 = 2.6 m/s, one step a frame the flick is held): 72 from the shooting line
// straight in passes over the hole at about 0.36 m/s, slow enough to drop in (crk.c: friction 1.15 m/s^2 + 0.1 v, the
// hole takes a disc under 0.65 m/s); a hit is a firm 120
const POWER_IN = 72, POWER_HIT = 120;

/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
const myTurn = (play, what, limit = 4000) => play.waitFor(mine, { every: 2, limit, what });
/** hold a button `len` frames from frame f (a press already late goes now) */
const holdAt = (play, f, button, len) => play.tapAt(f, button, { len, settle: 4 });
/** the person's aim scan: hold aim one way in steps until the dashed line meets an opposing disc first (ghost.opp),
 *  then the other way; true when it does */
async function aimAtOpponent(play) {
  let s = await play.state();
  if (s['ghost.opp']) return true;
  for (const [way, back] of [['l', 'r'], ['r', 'l']]) {
    let n = 0;
    for (; n < 8; n++) {
      await play.tap(way, { after: 4, len: 24, settle: 6 });
      s = await play.state();
      if (s['ghost.opp']) return true;
    }
    for (let k = 0; k < n; k++) await play.tap(back, { after: 4, len: 24, settle: 6 }); // back to straight in
  }
  return false;
}

export const captures = {
  // A person (Maple) on one pad against a Normal computer (Ebony), to a hundred points, the first shots of round 1.
  // The how-to-play card is up as the match begins and the person closes it after the goal. Then, timed to the
  // narration: the disc slides along the shooting line and back, the aim turns and comes back, and the flick is
  // charged to 72 straight in (into the hole for twenty). The computer shoots; the person then turns the aim until the
  // dashed line meets an opposing disc and flicks hard, watches the replay of that shot, and play goes on.
  main: {
    app: 'crokinole',
    seed: 1,
    env: { CRK_SEATS: 'p,c1', CRK_SEED: '3', CRK_IDLE: '0' },
    log: LOG,
    frames: 9000,
    pad: [[1212, 'south'], [3200, 'right', 40], [3278, 'left', 40], [3461, 'l', 30], [3533, 'r', 30], [4212, 'south', 72], [7159, 'north'], [7268, 'south', 72]],
    expect: [
      { frame: at('goal', 3), state: { 'game.overlay': 1 }, why: 'the how-to-play card is up as the match begins' },
      { frame: at('flick', T.flick.at[0] + 1.0), state: { 'aim.charging': 1, 'game.pad_shots': 0 }, why: 'the flick charging' },
      { frame: at('cpu'), state: { 'game.pad_shots': 1, 'game.twenties': (n) => n >= 1, 'round.points': (p) => p[0] === 20 }, why: 'the first shot dropped into the hole: twenty' },
      { frame: at('rest'), state: { 'game.pad_shots': 1, 'game.cpu_shots': 1, 'game.fouls': 0, 'game.twenties': 2 }, why: 'the computer dropped one in too: the board stays empty' },
      { frame: 9000, state: { 'game.replays': (n) => n >= 1, 'game.pad_shots': 2, 'game.twenties': (n) => n >= 3 }, why: 'the replay watched, a third shot made' },
    ],
    shots: [at('goal', 3), at('table', 2), at('table', T.table.at[1] + 2), at('table', T.table.at[2] + 2), at('table', T.table.at[3] + 2),
      at('aim', T.aim.at[1] + 1.2), at('aim', T.aim.at[1] + 2.4), at('aim', T.aim.at[2] + 1.0), at('aim', T.aim.at[3] + 2),
      at('flick', T.flick.at[0] + 1.5), at('flick', T.flick.at[1] + 1.5), at('flick', T.flick.dur - 0.5), at('cpu', 4), at('cpu', T.cpu.dur - 0.3),
      at('hit', T.hit.at[2] + 1), at('hit', T.hit.at[3] + 1), at('hit', T.hit.dur - 0.3),
      ...Array.from({ length: 7 }, (_, i) => Math.min(8990, at('rest', 4 + 4 * i)))],
    async build(play) {
      const s0 = await play.waitFor((s) => s['game.overlay'] === 1 && s['game.players'] === 2, { every: 1, what: 'the how-to-play card' });
      const G = s0['cw.frame'];
      await play.mark(`card at ${G} (nominal ${G0})`);
      const F = (id, s = 0) => G + AT[id] + fr(s);
      await play.mark('scene goal');
      await step(play, 'goal', async () => {
        await play.tapAt(F('goal', T.goal.dur - 0.5), 'south');
      });
      await play.until(F('table')); await play.mark('scene table');
      // the first shot: slide along the line and back, turn the aim and back, then charge straight in
      await play.until(F('aim')); await play.mark('scene aim');
      await step(play, 'aim', async () => {
        await myTurn(play, 'the first shot');
        await holdAt(play, F('aim', T.aim.at[1] + 0.3), 'right', 40);
        await holdAt(play, F('aim', T.aim.at[1] + 1.6), 'left', 40);
        await holdAt(play, F('aim', T.aim.at[2] + 0.2), 'l', 30);
        await holdAt(play, F('aim', T.aim.at[2] + 1.4), 'r', 30);
        const s = await play.state();
        await play.mark(`aimed: pos ${s['aim.pos']} aim ${s['aim.aim']}`);
      });
      await play.until(F('flick')); await play.mark('scene flick');
      await step(play, 'flick', async () => {
        await holdAt(play, F('flick', T.flick.at[0] + 0.3), 'south', POWER_IN);
        await play.mark('flicked');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // the second shot: an opposing disc is on the board, so it must be hit
      await play.until(F('hit')); await play.mark('scene hit');
      await step(play, 'hit', async () => {
        const s = await myTurn(play, 'the second shot');
        if (!s['board.opposing']) throw new Error('no opposing disc on the board');
        await play.until(F('hit', T.hit.at[2]));
        if (!(await aimAtOpponent(play))) throw new Error('no aim meets an opposing disc first');
        await play.mark('aimed at a disc');
        await holdAt(play, Math.max(await play.now() + 8, F('hit', T.hit.at[3] + 0.4)), 'south', POWER_HIT);
        await play.mark('flicked hard');
      });
      // the replay of that shot (on the person's next turn), then the shots go on
      await play.until(F('rest')); await play.mark('scene rest');
      await step(play, 'replay', async () => {
        await myTurn(play, 'the third shot');
        await play.tap('north', { after: 30, settle: 10 });
        await play.mark('replay');
        await play.waitFor((x) => x['game.phase'] === GP.aim && x['crk.replaying'] !== 1 && mine(x), { every: 4, limit: 900, what: 'the replay over' });
        await play.mark('replay over');
        await holdAt(play, (await play.now()) + 40, 'south', POWER_IN);
        await play.mark('third shot');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
  // A whole one-round match (the shorter length the menu offers), the person's seat played by the game's own stand-in
  // for an idle player, so the round runs through: every disc shot, the round counted and the match won.
  ending: {
    app: 'crokinole',
    seed: 1,
    env: { CRK_SEATS: 'p,c1', CRK_SEED: '3', CRK_IDLE: '1', CRK_TARGET: '1' },
    controlEnv: { CRK_IDLE: '0' }, // nobody plays the person's seat: no shot is made
    log: LOG,
    frames: 9000,
    pad: [],
    expect: [
      { frame: 3000, state: { 'game.shots': (n) => n >= 6 }, why: 'shots go back and forth' },
      { frame: 9000, state: { 'game.shots': (n) => n >= 20, 'game.standby_turns': (n) => n >= 10 }, why: 'the shots go on, hits and all (the round is one shot short of its count here)' },
    ],
    shots: Array.from({ length: 24 }, (_, i) => 600 + i * 350),
    async build(play) {
      let shots = -1;
      await step(play, 'the round', async () => {
        for (;;) {
          const s = await play.waitFor((x) => x['game.shots'] !== shots || x['game.rounds'] >= 1, { every: 30, limit: 3000, what: 'a shot' });
          if (s['game.rounds'] >= 1) break;
          shots = s['game.shots'];
          if (shots % 4 === 0) await play.mark(`shots ${shots}`);
          if (s['cw.frame'] > 8600) throw new Error('the round did not end');
        }
        await play.mark('round counted');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the proof run's shots (shooting from the near side; the
// camera turns to stand behind each shooter, so board boxes hold for the near seat's turns).
export const targets = {
  helpCard: { box: [380, 190, 1160, 720] },
  board: { box: [260, 20, 1400, 1060] },
  hole: { box: [900, 425, 110, 90] },
  ring15: { box: [790, 395, 340, 220] },
  scores: { box: [16, 16, 404, 256] },
  banner: { box: [660, 14, 580, 106] },
  prompt: { box: [420, 955, 1080, 120] },
  meter: { box: [1430, 860, 450, 80] },
  result: { box: [700, 165, 520, 90] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'This is a classic flicking game: shoot your discs toward the middle of a round board.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'Your goal is to end each round with more points on the board than the other side.', ring: 'helpCard' },
    { text: 'Each round, the discs are split evenly. With two players, each side shoots twelve.' },
    { text: 'Two players shoot against each other, or four play as two teams, with partners sitting opposite.' },
    { text: 'This card shows the rules, and opens again from the pause menu.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 1242 }, lines: [
    { text: 'Here is the board. The outer area counts five, the middle ring ten, and inside the ring of pegs fifteen.', ring: 'board' },
    { text: 'The hole in the very middle is worth twenty, the moment a disc drops in.', ring: 'hole' },
    { text: 'Eight rubber pegs stand around the fifteen ring, and they turn shots aside.', ring: 'ring15' },
    { text: 'You shoot from the outer line, in your own quarter of the board. The camera stands behind whoever shoots.', ring: 'board' },
    { text: 'The panel shows the score of each side, what it would count right now, and the discs left to shoot.', ring: 'scores' },
  ] },
  { id: 'aim', clip: { capture: 'main', from: 2938 }, lines: [
    { text: 'On your turn, the bar at the bottom shows your controls.', ring: 'prompt' },
    { text: 'First, slide your disc along the shooting line to where you want to shoot from.', ring: 'board' },
    { text: 'Then turn your aim. The aiming line shows the first disc or peg your shot would meet.', ring: 'board' },
    { text: 'Both move faster the longer you hold them.' },
    { text: 'The board is empty, so this shot goes straight in toward the hole.', ring: 'hole' },
  ] },
  { id: 'flick', clip: { capture: 'main', from: 4158, to: 4345 }, lines: [
    { text: 'Hold the flick button to charge the power. A ring shows where the disc would stop.', ring: 'meter' },
    { text: 'Let go to shoot. It drops into the hole, for twenty!', ring: 'hole' },
    { text: 'A weak shot stops short, and a hard one rolls on into the ditch around the edge.', ring: 'board' },
    { text: 'With a finger or the mouse, you can also drag back and let go.' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 4345 }, lines: [
    { text: 'Then the computer shoots from its side of the board, and the camera turns to stand behind it.', ring: 'board' },
    { text: 'It drops one in as well! On an empty board, a shot must stop inside the fifteen ring, or it comes off.', ring: ['hole', 'banner'] },
  ] },
  { id: 'hit', clip: { capture: 'ending', from: 3380 }, lines: [
    { text: 'Once the other side has a disc on the board, every shot must hit one. Miss, and your own comes off.', ring: 'banner' },
    { text: 'Hitting one of yours that then hits theirs counts too.' },
    { text: 'Turn the aim until the aiming line meets one of theirs.', ring: 'board' },
    { text: 'A firm flick knocks it away. Anything touching the outer line or beyond it comes off after each shot.', ring: 'result' },
  ] },
  { id: 'replay', clip: { capture: 'main', from: 7130 }, lines: [
    { text: 'You can watch the last shot again, at half speed, with the replay button the prompts show.', ring: 'banner' },
  ] },
  { id: 'round', clip: { capture: 'ending', from: 8500 }, lines: [
    { text: 'When every disc is shot, the round is counted: fifteen, ten or five for each disc by ring, plus twenty for each one in the hole.', ring: 'scores' },
    { text: 'A disc on a line counts the lower ring, and discs that came off count nothing. The side with more scores the difference.', ring: 'scores' },
    { text: 'The first side to the target wins: one hundred points, fifty points, or a single round, chosen before the game.', ring: 'scores' },
    { text: 'Otherwise a new round begins, and the first shot moves one seat around.' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: 4400 }, lines: [
    { text: 'A few tips. Hiding behind a peg makes your discs hard to hit.', ring: 'ring15' },
    { text: 'A soft shot that stays near the middle is often worth more than a hard one.', ring: 'hole' },
    { text: 'And when you are ahead, clear their discs away. When you are behind, go for the hole.', ring: 'hole' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to flick. Have fun!' },
  ] },
];
