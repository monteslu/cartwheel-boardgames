// Crokinole's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a newer
// out/tutorial/crokinole/main-built.json (a rebuild) takes their place.
const BUILT = {"main":[{"name":"card at 2 (nominal 2)","frame":2},{"name":"scene goal","frame":2},{"name":"scene table","frame":1242},{"name":"scene aim","frame":2938},{"name":"aimed: pos 120 aim 0","frame":3567},{"name":"scene flick","frame":4158},{"name":"flicked","frame":4469},{"name":"cpu turn","frame":4543},{"name":"cpu shot landed","frame":4787},{"name":"hit turn","frame":5989},{"name":"hit aimed","frame":6699},{"name":"hit flight","frame":6945},{"name":"hit landed","frame":6977},{"name":"replay turn","frame":7211},{"name":"replay","frame":7256},{"name":"replay over","frame":7316},{"name":"tips","frame":9497},{"name":"round card","frame":10756},{"name":"end","frame":11316}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/crokinole/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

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
  'game.score', 'round.points', 'game.twenties', 'game.fouls', 'seat.fouls', 'game.pad_shots', 'game.cpu_shots', 'game.standby_turns',
  'game.replays', 'board.discs', 'board.opposing', 'aim.pos', 'aim.aim', 'aim.meter', 'aim.charging', 'ghost.opp',
  'match.finished'];
// the match's phases (game.h GP_*): aiming, a shot in flight, its result, the round's count card, the match over
const GP = { aim: 0, flight: 1, result: 2, round: 3, over: 4 };
const mine = (s) => s['game.phase'] === GP.aim && s['game.turn'] === 0 && !s['game.overlay'] && !s['aim.cpu'];
const theirs = (s) => s['game.phase'] === GP.aim && s['game.turn'] === 1;

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 20.66, at: [0.6, 5.32, 10.49, 16.34] },
  table: { dur: 28.27, at: [0.6, 7.18, 11.58, 16.21, 22.32] },
  aim: { dur: 20.33, at: [0.6, 4.06, 8.51, 13.55, 16.14] },
  flick: { dur: 17.99, at: [0.6, 5.41, 8.84, 13.71] },
  cpu: { dur: 12.83, at: [0.6, 5.73] },
  hit: { dur: 20.22, at: [0.6, 6.91, 9.97, 13.27] },
  replay: { dur: 6.05, at: [0.6] },
  round: { dur: 28.17, at: [0.6, 8.97, 16.23, 23.32] },
  tips: { dur: 14.45, at: [0.6, 4.59, 9.19] },
};
const fr = (s) => Math.round(s * 60);
// where the first scenes of the capture start (cart frames after the how-to-play card opens, G): each starts where the
// one before it ends, so those clips run on without a jump; the later scenes start at the build's marks
const G0 = 2; // the card opens a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'aim', 'flick'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

/** a mark's frame in the schedule last built (out/tutorial/crokinole/main-built.json), else the fallback */
function fromMark(name, fallback, after = 0) {
  try {
    const m = JSON.parse(builtText('main')).marks.find((x) => x.name === name);
    if (m) return m.frame + after;
  } catch { /* not built here yet */ }
  return fallback;
}
/** frames after marks: [mark name, seconds after it] (a mark the build did not reach gives nothing) */
function marksAt(list) {
  let marks;
  try { marks = JSON.parse(builtText('main')).marks; } catch { return []; }
  const out = [];
  for (const [name, sec] of list) {
    const m = marks.find((x) => x.name === name);
    if (m) out.push(Math.min(FRAMES, m.frame + fr(sec)));
  }
  return [...new Set(out)].sort((a, b) => a - b);
}
/** an expect entry at a mark (none when the build did not reach it, so the missing mark fails the check below) */
function expectAt(name, sec, state, why) {
  const f = marksAt([[name, sec]])[0];
  return f === undefined ? { frame: FRAMES, state: { [`mark ${name}`]: (v) => v === 'reached' }, why: `${why} (the build never reached it)` } : { frame: f, state, why };
}

const FRAMES = 11400;

// The person's shots in this match, worked out headless with the game's own rules and CPU code (crk.c, crk_cpu.c,
// the Normal computer's search as game.c runs it, CRK_SEED 37): from the middle of the line, straight in at 72 drops
// into the hole; with a disc of theirs on the board, a place and aim whose aiming line meets that disc first, and the
// power that knocks it off. Keyed by the shot's number in the round, with the round's count before it (as a check that
// the cart plays the same match): [place on the line, aim, power, points before].
const POS = 120; // the middle of the shooting line
const S = (pre) => [POS, 0, 72, pre];
const PLAN = {
  1: S([0, 0]), 3: S([20, 20]), 5: S([40, 40]),
  7: [173, 66, 132, [60, 55]], // the hit: their disc in the fifteen ring knocked off (and the shooter drops in)
  9: S([80, 60]), 11: [120, -26, 132, [100, 75]], 13: S([120, 80]), 15: S([140, 100]), 17: S([160, 120]), 19: S([180, 140]),
  21: S([200, 160]), 23: S([220, 180]),
};
const POWER_HIT = 120; // a firm flick, for a hit when the match has gone another way than the plan

/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
const myTurn = (play, what, limit = 4000) => play.waitFor(mine, { every: 2, limit, what });
/** hold a button `len` frames from frame f (a press already late goes now) */
const holdAt = (play, f, button, len) => play.tapAt(f, button, { len, settle: 4 });
/** the steps a press held h ticks moves (game.c hold_total: one at once, then from tick 12 faster, up to cap a tick) */
function holdTotal(h, cap) {
  let s = 0;
  for (let k = 1; k <= h; k++) s += k === 1 ? 1 : k < 12 ? 0 : Math.min(cap, 1 + Math.floor((k - 12) / 5));
  return s;
}
/** move a debug field (aim.pos or aim.aim) to `want` with holds, then single presses (each moves one step) */
async function steer(play, field, want, up, down, cap) {
  for (let i = 0; i < 40; i++) {
    const s = await play.state();
    const diff = want - s[field];
    if (!diff) return;
    const d = Math.abs(diff), b = diff > 0 ? up : down;
    let h = 1;
    while (holdTotal(h + 1, cap) <= d) h++;
    await play.tap(b, { after: 4, len: h >= 12 ? h : 3, settle: 4 });
  }
  throw new Error(`${field} never reached ${want}`);
}
/** the person's aim scan when the match left the plan: aim one way in steps until the aiming line meets a disc of
 *  theirs first (ghost.opp), then the other way; true when it does */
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
    for (let k = 0; k < n; k++) await play.tap(back, { after: 4, len: 24, settle: 6 });
  }
  return false;
}
/** one of the person's shots: the plan's aim and power (or, off the plan, straight in on an open board and a scanned
 *  hit otherwise); the aim turned from frame aimAt, the flick held from flickAt */
async function shoot(play, s, { aimAt = 0, flickAt = 0, aimed = null } = {}) {
  const n = s['game.shots'] + 1, p = PLAN[n];
  if (aimAt) await play.until(aimAt);
  let power;
  if (p && JSON.stringify(s['round.points'].slice(0, 2)) === JSON.stringify(p[3])) {
    await steer(play, 'aim.pos', p[0], 'right', 'left', 3);
    await steer(play, 'aim.aim', p[1], 'l', 'r', 6);
    power = p[2];
  } else {
    await play.mark(`OFF PLAN shot ${n}: points ${JSON.stringify(s['round.points'].slice(0, 2))}`);
    await steer(play, 'aim.pos', POS, 'right', 'left', 3);
    if (s['board.opposing']) { await aimAtOpponent(play); power = POWER_HIT; } else { await steer(play, 'aim.aim', 0, 'l', 'r', 6); power = 72; }
  }
  if (aimed) await play.mark(aimed);
  await holdAt(play, Math.max((await play.now()) + 6, flickAt), 'south', power);
  return n;
}

export const captures = {
  // A person (Maple) on one pad against a Normal computer (Ebony), to a hundred points: the whole first round, to its
  // count. The how-to-play card is up as the match begins and the person closes it after the goal. Then, timed to the
  // narration: the disc slides along the shooting line and back, the aim turns and comes back, and the flick is
  // charged to 72 straight in (into the hole for twenty). The computer shoots on its own turns. On the person's first
  // turn with a disc of theirs on the board, the aim turns onto it and a firm flick knocks it off; on the next, the
  // replay of the computer's shot; then the round is played out to its count.
  main: {
    app: 'crokinole',
    seed: 1,
    env: { CRK_SEATS: 'p,c1', CRK_SEED: '37', CRK_IDLE: '0' },
    log: LOG,
    frames: FRAMES,
    pad: [[1212, 'south'], [3200, 'right', 40], [3278, 'left', 40], [3461, 'l', 30], [3533, 'r', 30], [4393, 'south', 72], [5313, 'south', 72], [5649, 'south', 72], [6609, 'right', 33], [6650, 'right'], [6661, 'l', 34], [6809, 'south', 132], [7251, 'north'], [7320, 'left', 33], [7361, 'left'], [7372, 'r', 34], [7679, 'south', 72], [8023, 'r', 24], [8055, 'r'], [8068, 'south', 132], [8476, 'l', 24], [8508, 'l'], [8521, 'south', 72], [8857, 'south', 72], [9177, 'south', 72], [9736, 'south', 72], [10092, 'south', 72], [10432, 'south', 72]],
    expect: [
      { frame: at('goal', 3), state: { 'game.overlay': 1 }, why: 'the how-to-play card is up as the match begins' },
      { frame: at('flick', T.flick.at[1] - 0.6), state: { 'aim.charging': 1, 'game.pad_shots': 0 }, why: 'the flick charging' },
      expectAt('cpu turn', 0, { 'game.turn': 1, 'game.pad_shots': 1, 'game.twenties': 1, 'round.points': (p) => p[0] === 20 }, 'the first shot dropped into the hole: twenty'),
      expectAt('cpu shot landed', 0, { 'game.cpu_shots': 1, 'game.twenties': 2, 'round.points': (p) => p[1] === 20 }, 'the computer dropped one in too, on its own turn'),
      expectAt('hit turn', 0, { 'game.turn': 0, 'board.opposing': 1, 'game.standby_turns': 0, 'round.points': (p) => p[1] === 55 }, 'a disc of theirs on the board on the person\'s turn'),
      expectAt('hit aimed', 0, { 'ghost.opp': 1 }, 'the aiming line meets their disc first'),
      expectAt('hit landed', 0, { 'game.pad_shots': 4, 'seat.fouls': (f) => f[0] === 0, 'round.points': (p) => p[0] === 80 && p[1] === 40 }, 'the person\'s firm flick knocked their disc off (no foul)'),
      expectAt('replay', 0.3, { 'game.replays': 1, 'game.phase': GP.flight, 'game.shots': 8 }, 'the last shot replayed (in flight again, no new shot)'),
      expectAt('round card', 0.5, { 'game.phase': GP.round, 'game.rounds': 1, 'game.standby_turns': 0, 'game.pad_shots': 12, 'game.cpu_shots': 12, 'game.score': (s) => s[0] > s[1] }, 'every disc shot, the round counted, the person ahead'),
    ],
    shots: [at('goal', 3), at('table', 2), at('table', T.table.at[1] + 2), at('table', T.table.at[3] + 2), at('table', T.table.at[4] + 2),
        at('aim', T.aim.at[1] + 1.2), at('aim', T.aim.at[2] + 1.0), at('aim', T.aim.at[2] + 2.0), at('flick', T.flick.at[0] + 4.0),
        at('flick', T.flick.at[1] + 0.8), ...marksAt([['cpu turn', 2], ['cpu turn', 6], ['cpu shot landed', 0.3], ['hit turn', 1],
          ['hit turn', T.hit.at[2] + 1.5], ['hit turn', T.hit.at[3] + 1], ['hit landed', 0.2], ['hit landed', 1.5], ['replay', 0.8], ['tips', 2], ['tips', T.tips.at[1] + 1.5],
          ['round card', 0.5], ['round card', 8]])],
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
        await steer(play, 'aim.pos', POS, 'right', 'left', 3);
        await steer(play, 'aim.aim', 0, 'l', 'r', 6);
        const s = await play.state();
        await play.mark(`aimed: pos ${s['aim.pos']} aim ${s['aim.aim']}`);
      });
      await play.until(F('flick')); await play.mark('scene flick');
      await step(play, 'flick', async () => {
        // charged through the end of the first line, let go as the second begins
        await holdAt(play, F('flick', T.flick.at[1] - 1.5), 'south', 72);
        await play.mark('flicked');
      });
      // the computer's own turn
      let cpuTurn = await play.now();
      await step(play, 'cpu', async () => {
        await play.waitFor(theirs, { every: 2, limit: 900, what: 'the computer\'s turn' });
        await play.mark('cpu turn');
        cpuTurn = await play.now();
        await play.waitFor((x) => x['game.cpu_shots'] >= 1 && x['game.phase'] === GP.result, { every: 2, limit: 1200, what: 'the computer\'s shot landed' });
        await play.mark('cpu shot landed');
      });
      // the person's shots go on (straight in while the board is open) until a disc of theirs stays on the board
      let s;
      for (;;) {
        s = await myTurn(play, 'the person\'s turn');
        if (s['board.opposing'] || s['game.shots'] >= 12) break;
        await shoot(play, s, { flickAt: Math.max(cpuTurn + fr(T.cpu.dur), (await play.now()) + 20) });
      }
      await play.mark('hit turn');
      const Fh = s['cw.frame'];
      await step(play, 'hit', async () => {
        if (!s['board.opposing']) throw new Error('no disc of theirs on the board');
        await shoot(play, s, { aimAt: Fh + fr(T.hit.at[2] + 0.3), flickAt: Fh + fr(T.hit.at[3] + 0.4), aimed: 'hit aimed' });
      });
      await play.waitFor((x) => x['game.phase'] !== GP.aim || x['aim.charging'], { every: 1, limit: 600, what: 'the hit under way' });
      await play.mark('hit flight');
      await play.waitFor((x) => x['game.phase'] === GP.result, { every: 2, limit: 1200, what: 'the hit landed' });
      await play.mark('hit landed');
      // the replay of the computer's next shot, on the person's next turn, then the round played out
      await step(play, 'replay', async () => {
        s = await myTurn(play, 'the turn after the hit');
        await play.mark('replay turn');
        await play.tap('north', { after: 40, settle: 2 });
        await play.mark('replay');
        await play.waitFor(mine, { every: 4, limit: 900, what: 'the replay over' });
        await play.mark('replay over');
        s = await play.state();
        await shoot(play, s, { flickAt: (await play.now()) + fr(T.replay.dur) });
      });
      for (;;) {
        s = await play.waitFor((x) => mine(x) || x['game.phase'] >= GP.round, { every: 4, limit: 3000, what: 'the person\'s turn or the count' });
        if (s['game.phase'] >= GP.round) break;
        if (s['game.shots'] + 1 === 19) {
          // the tips scene: a soft shot that drops in, as its second line begins
          await play.mark('tips');
          await shoot(play, s, { flickAt: (await play.now()) + fr(T.tips.at[1] - 0.6) });
        } else await shoot(play, s, { flickAt: (await play.now()) + 20 });
      }
      await play.mark('round card');
      await play.until(Math.min(FRAMES, (await play.now()) + 560));
      await play.mark('end');
      await play.until(FRAMES);
    },
  },
};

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
  { id: 'table', clip: { capture: 'main', from: at('table') }, lines: [
    { text: 'Here is the board. The outer area counts five, the middle ring ten, and inside the ring of pegs fifteen.', ring: 'board' },
    { text: 'The hole in the very middle is worth twenty, the moment a disc drops in.', ring: 'hole' },
    { text: 'Eight rubber pegs stand around the fifteen ring, and they turn shots aside.', ring: 'ring15' },
    { text: 'You shoot from the outer line, in your own quarter of the board. The camera stands behind whoever shoots.', ring: 'board' },
    { text: 'The panel shows the score of each side, what it would count right now, and the discs left to shoot.', ring: 'scores' },
  ] },
  { id: 'aim', clip: { capture: 'main', from: at('aim') }, lines: [
    { text: 'On your turn, the bar at the bottom shows your controls.', ring: 'prompt', caption: 'top' },
    { text: 'First, slide your disc along the shooting line to where you want to shoot from.', ring: 'board' },
    { text: 'Then turn your aim. The aiming line shows the first disc or peg your shot would meet.', ring: 'board' },
    { text: 'Both move faster the longer you hold them.' },
    { text: 'The board is empty, so this shot goes straight in toward the hole.', ring: 'hole' },
  ] },
  { id: 'flick', clip: { capture: 'main', from: at('flick'), to: fromMark('cpu turn', 5600) }, lines: [
    { text: 'Hold the flick button to charge the power. A ring shows where the disc would stop.', ring: { target: 'meter', at: 3.6 } },
    { text: 'Let go to shoot. It drops into the hole, for twenty!', ring: 'hole' },
    { text: 'A weak shot stops short, and a hard one rolls on into the ditch around the edge.', ring: 'board' },
    { text: 'With a finger or the mouse, you can also drag back and let go.' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: fromMark('cpu turn', 5600) }, lines: [
    { text: 'Then the computer shoots from its side of the board, and the camera turns to stand behind it.', ring: 'board' },
    { text: 'It drops one in as well! On an empty board, a shot must stop inside the fifteen ring, or it comes off.', ring: ['hole', 'banner'] },
  ] },
  { id: 'hit', clip: { capture: 'main', from: fromMark('hit turn', 7000) }, lines: [
    { text: 'Once the other side has a disc on the board, every shot must hit one. Miss, and your own comes off.', ring: 'banner' },
    { text: 'Hitting one of yours that then hits theirs counts too.' },
    { text: 'Turn the aim until the aiming line meets one of theirs.', ring: 'board' },
    { text: 'A firm flick knocks it away. Anything touching the outer line or beyond it comes off after each shot.', ring: { target: 'result', at: 3.0, for: 1.5 } },
  ] },
  { id: 'replay', clip: { capture: 'main', from: fromMark('replay turn', 8600) }, lines: [
    { text: 'You can watch the last shot again, at half speed, with the replay button the prompts show.', ring: 'banner' },
  ] },
  { id: 'round', clip: { capture: 'main', from: fromMark('round card', 13000, -60), to: fromMark('round card', 13600, 540) }, lines: [
    { text: 'When every disc is shot, the round is counted: fifteen, ten or five for each disc by ring, plus twenty for each one in the hole.', ring: 'scores' },
    { text: 'A disc on a line counts the lower ring, and discs that came off count nothing. The side with more scores the difference.', ring: 'scores' },
    { text: 'The first side to the target wins: one hundred points, fifty points, or a single round, chosen before the game.', ring: 'scores' },
    { text: 'Otherwise a new round begins, and the first shot moves one seat around.' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: fromMark('tips', 11500) }, lines: [
    { text: 'A few tips. Hiding behind a peg makes your discs hard to hit.', ring: 'ring15' },
    { text: 'A soft shot that stays near the middle is often worth more than a hard one.', ring: 'hole' },
    { text: 'And when you are ahead, clear their discs away. When you are behind, go for the hole.', ring: 'hole' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to flick. Have fun!' },
  ] },
];
