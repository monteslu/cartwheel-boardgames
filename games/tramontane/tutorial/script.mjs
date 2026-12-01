// Tramontane's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a newer
// out/tutorial/tramontane/main-built.json (a rebuild) takes their place.
const BUILT = {"main":[{"name":"scene goal","frame":2},{"name":"scene winds","frame":673},{"name":"scene table","frame":982},{"name":"scene card","frame":2872},{"name":"scene turn","frame":3881},{"name":"wind chosen","frame":4172},{"name":"boat chosen","frame":4366},{"name":"scene swap","frame":4795},{"name":"cobalt sailed","frame":4813},{"name":"scene cpu","frame":6029},{"name":"sink turn","frame":6526},{"name":"red square","frame":6685},{"name":"sunk","frame":6867},{"name":"tips","frame":6929},{"name":"final turn","frame":7702},{"name":"over","frame":7933}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/tramontane/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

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
  cpu: { dur: 8.28, at: [0.60, 4.43] },
  sink: { dur: 11.98, at: [0.60, 5.54, 7.68] },
  ending: { dur: 14.53, at: [0.60, 5.52, 10.08] },
  tips: { dur: 20.72, at: [0.60, 5.71, 10.95, 15.44] },
};
const fr = (s) => Math.round(s * 60);
const FRAMES = 9000;
/** a mark's frame in the schedule last built (out/tutorial/tramontane/main-built.json), else the fallback */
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
/** an expect entry at a mark (one that fails when the build did not reach it) */
function expectAt(name, sec, state, why) {
  const f = marksAt([[name, sec]])[0];
  return f === undefined ? { frame: FRAMES, state: { [`mark ${name}`]: (v) => v === 'reached' }, why: `${why} (the build never reached it)` } : { frame: f, state, why };
}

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

// The person's turns after the first, worked out headless with the game's own rules and search (rules.c; the Easy
// computer seeded as bk_cpu seeds it, TRAMONTANE_SEED 125; the person a careful search). Keyed by the ply: the wind
// (its card), the boat (its square) and the square as the n-th one lit, with the winds in hand before it (Crimson's
// two, Cobalt's two, the waiting one) as a check that the cart plays the same match. Off the plan the person goes on
// with playTurn().
const PLAN = {
  2: [2, 5, 1, [2, 15, 10, 11, 7]],
  4: [7, 11, 0, [7, 15, 2, 11, 10]], // sinks the Cobalt boat on square 17
  6: [10, 17, 2, [10, 15, 2, 7, 11]],
  8: [11, 3, 0, [11, 15, 2, 10, 7]],
  10: [7, 12, 2, [7, 15, 10, 11, 2]],
  12: [15, 11, 0, [2, 15, 7, 11, 10]], // sinks the Cobalt lead boat: the win
};
let offPlan = false;
/** the plan's turn: the wind, the boat and the square at frames at[0..2] (as soon as each is lit when passed) */
async function planTurn(play, s, at = [], onTarget = null) {
  const p = PLAN[s['game.ply']];
  if (!p || JSON.stringify(s['game.hands']) !== JSON.stringify(p[3])) {
    if (!offPlan) { offPlan = true; await play.mark(`OFF PLAN at ply ${s['game.ply']}: hands ${JSON.stringify(s['game.hands'])}`); }
    return playTurn(play);
  }
  const pick = async (want, when, what) => {
    const x = await play.state();
    const i = typeof want === 'function' ? want(x) : x['game.pick_code'].slice(0, x['game.picks']).indexOf(want);
    if (i < 0) throw new Error(`${what} is not lit (${JSON.stringify(x['game.pick_code'].slice(0, x['game.picks']))})`);
    await stepTo(play, i);
    return i;
  };
  await pick(100 + p[0], at[0], 'the wind');
  await pressAt(play, at[0] ?? (await play.now()) + 20);
  await pick(p[1], at[1], 'the boat');
  await pressAt(play, at[1] ?? (await play.now()) + 20);
  await pick((x) => (x['game.pick_code'][p[2]] >= 1000 ? p[2] : -1), at[2], 'the square');
  if (onTarget) await onTarget();
  const x = await play.state();
  await pressAt(play, at[2] ?? (await play.now()) + 30);
  return x['game.pick_code'][p[2]] === SINK ? 'sink' : x['game.pick_code'][p[2]] === HARBOR ? 'harbor' : 'sail';
}

export const captures = {
  // Crimson (a person on one pad) against Cobalt (an Easy computer), match seed 125, whose deal has Crimson sail first.
  // The how-to-play card opens with the match: its first page for the goal, its second for the winds, then confirm
  // shuts it. The first turn is walked through at the narration's pace (the first wind, boat and square). Then the
  // person plays the plan above: on her third turn the square that sinks a Cobalt boat glows red and she takes it, as
  // the sink scene says so; on her seventh she sails onto the Cobalt lead boat and wins.
  main: {
    app: 'tramontane',
    seed: 1,
    env: { TRAMONTANE_SEATS: 'p:c0', TRAMONTANE_SEED: '125' },
    log: LOG,
    frames: FRAMES,
    pad: [[703, 'right'], [967, 'south'], [4157, 'south'], [4351, 'south'], [4735, 'south'], [5886, 'south'], [5903, 'r'], [5915, 'r'], [5927, 'r'], [5957, 'south'], [5974, 'r'], [6014, 'south'], [6598, 'south'], [6615, 'r'], [6627, 'r'], [6639, 'r'], [6670, 'south'], [6852, 'south'], [6979, 'south'], [6996, 'r'], [7008, 'r'], [7020, 'r'], [7032, 'r'], [7062, 'south'], [7079, 'r'], [7091, 'r'], [7131, 'south'], [7268, 'south'], [7285, 'r'], [7297, 'r'], [7327, 'south'], [7372, 'south'], [7481, 'south'], [7498, 'r'], [7510, 'r'], [7522, 'r'], [7534, 'r'], [7564, 'south'], [7581, 'r'], [7593, 'r'], [7633, 'south'], [7704, 'r'], [7774, 'south'], [7791, 'r'], [7803, 'r'], [7815, 'r'], [7827, 'r'], [7841, 'south'], [7918, 'south']],
    expect: [
      expectAt('scene swap', 0, { 'game.help': 0, 'game.ply': 1, 'game.turn': 1 }, 'the card shut, Crimson has sailed and passed her wind on'),
      expectAt('scene cpu', 0, { 'game.turn': 1, 'game.ply': 3 }, 'the computer\'s clip starts on its own turn'),
      expectAt('red square', 0, { 'game.phase': PH_TARGET, 'game.pick_code': (c) => c.includes(SINK) }, 'a square that sinks a boat is lit'),
      expectAt('sunk', 0.2, { 'game.person_kinds': (k) => k[1] === 1, 'game.ply': 5 }, 'Crimson sank a Cobalt boat'),
      expectAt('over', 0.2, { 'game.result': 1, 'game.end_reason': 1, 'game.person_kinds': (k) => k[1] === 2 }, 'Crimson sank the Cobalt lead boat and won'),
      { frame: FRAMES, state: { 'game.result': 1 }, why: 'Crimson won' },
    ],
    shots: [300, 900, 1400, 2200, 3000, 3600, 3900, 4100, 4300, 4600, ...marksAt([['scene swap', 3], ['scene cpu', 1], ['scene cpu', 5],
      ['sink turn', 1.5], ['red square', 0.5], ['sunk', 0.5], ['sunk', 3], ['tips', 2], ['final turn', 2], ['over', 0.5], ['over', 8]])],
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
        await play.waitFor((x) => x['game.turn'] === 0 || x['game.result'] !== 0, { every: 2, what: 'Cobalt sailing' });
        await play.mark('cobalt sailed');
        await play.until(Math.max(await play.now(), S.swap + fr(T.swap.dur)));
      });
      // the match goes on: the plan's turns, the sink and the win at the narration's pace
      await step(play, 'play', async () => {
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || x['game.result'] !== 0 || (x['game.turn'] === 1 && x['game.ply'] === 3 && !S.cpu) || x['cw.frame'] >= FRAMES - 1200,
            { every: 2, what: 'a turn or the end', limit: FRAMES });
          if (s['game.result'] !== 0) break;
          if (s['cw.frame'] >= FRAMES - 1200) throw new Error(`the match did not end by frame ${FRAMES - 1200}`);
          if (s['game.turn'] === 1) { S.cpu = s['cw.frame']; await play.mark('scene cpu'); continue; }
          const ply = s['game.ply'], F = s['cw.frame'];
          if (ply === 4) {
            await play.until(Math.max(F, (S.cpu || 0) + fr(T.cpu.dur)));
            await play.mark('sink turn');
            const G = await play.now();
            await planTurn(play, await play.state(), [G + fr(1.2), G + fr(2.4), G + fr(T.sink.at[1] - 0.1)], () => play.mark('red square'));
            await play.waitFor((x) => x['game.ply'] === 5, { every: 2, limit: 600, what: 'the boat sunk' });
            await play.mark('sunk');
          } else if (ply === 12) {
            await play.mark('final turn');
            await planTurn(play, s, [F + fr(1.2), F + fr(2.2), F + fr(3.6)]);
          } else {
            if (ply === 6) await play.mark('tips');
            await play.wait(30);
            await planTurn(play, s);
          }
        }
        await play.mark('over');
      });
      await play.until(FRAMES);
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
  { id: 'goal', clip: { capture: 'main', from: fromMark('scene goal', 2) }, lines: [
    { text: 'There are two ways to win.', ring: 'help' },
    { text: 'Either sink the other fleet\'s lead boat, or sail your own lead boat into the other fleet\'s harbor.', ring: 'help' },
    { text: 'This card shows the rules whenever you need them.', ring: 'help' },
  ] },
  { id: 'winds', clip: { capture: 'main', from: fromMark('scene winds', 673) }, lines: [
    { text: 'Its second page is all about the winds. We\'ll see them in play.', ring: 'help' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('scene table', 982) }, lines: [
    { text: 'Here is the table. We sail the red fleet, Crimson, from the near edge. The computer sails the blue fleet, Cobalt.', ring: ['crimsonPanel', 'cobaltPanel'] },
    { text: 'Each fleet has a lead boat in the middle, the tall ship with the gold flag, and four smaller boats beside it.', ring: ['crimsonLead', 'cobaltLead'] },
    { text: 'The lead boat sails just like the small boats. It is simply the one you must protect.', ring: ['crimsonLead', 'cobaltLead'] },
    { text: 'The square a lead boat starts on is its harbor.', ring: ['crimsonHarbor', 'cobaltHarbor'] },
    { text: 'Five wind cards are in play. Each fleet holds two, and one waits at the side.', ring: ['crimsonWinds', 'cobaltWinds', 'waitingLeft'] },
    { text: 'The little flag on the first waiting wind shows which fleet sails first.', ring: 'waitingLeft' },
  ] },
  { id: 'card', clip: { capture: 'main', from: fromMark('scene card', 2872) }, lines: [
    { text: 'A wind card shows a boat in the middle, and the squares it can reach from there.', ring: 'card', zoom: { target: 'card', scale: 1.3 } },
    { text: 'Every wind has a name, like Zephyr or Squall, and its own pattern of moves.', ring: 'cardTip' },
    { text: 'Forward on a card always points toward the other fleet. Each card is drawn the way it works for the fleet holding it.', ring: 'card' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: fromMark('scene turn', 3881) }, lines: [
    { text: 'On your turn, choose one of the two wind cards in your hand. The squares it can reach glow on the chart.', ring: 'crimsonWinds' },
    { text: 'Then choose a boat to sail.', ring: 'chart' },
    { text: 'Then choose where it goes. A see through boat shows where it will land.', ring: 'chart' },
    { text: 'Your own boats block the way.', ring: 'chart' },
  ] },
  { id: 'swap', clip: { capture: 'main', from: fromMark('scene swap', 4795), to: fromMark('scene cpu', 5900) }, lines: [
    { text: 'Now the clever part. The wind you used moves to the side, and you take the wind that was waiting.', ring: ['crimsonWinds', 'waitingLeft'] },
    { text: 'So the wind you just used is the next one your rival gets. Think before you hand it over!', ring: 'cobaltWinds' },
    { text: 'The cards pass back and forth all game, so the moves each fleet can make keep changing.', ring: ['crimsonWinds', 'cobaltWinds'] },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: fromMark('scene cpu', 5900) }, lines: [
    { text: 'Now Cobalt reads the wind and sails, by the same rules.', ring: ['status', 'cobaltWinds'] },
    { text: 'While it thinks, the line at the top says it is reading the wind.', ring: 'status' },
  ] },
  { id: 'sink', clip: { capture: 'main', from: fromMark('sink turn', 6400) }, lines: [
    { text: 'Sail onto an enemy boat to sink it. A square that would sink a boat glows red.', ring: 'chart' },
    { text: 'A sunk boat is gone for good.', ring: 'chart' },
    { text: 'The boats each fleet has left are shown in its panel at the top.', ring: ['crimsonPanel', 'cobaltPanel'] },
  ] },
  { id: 'ending', clip: { capture: 'main', from: fromMark('final turn', 8400) }, lines: [
    { text: 'Here, we sail onto the computer\'s lead boat and sink it. Crimson takes the game.', ring: 'chart' },
    { text: 'The game ends the moment a lead boat sinks, or reaches the other harbor.', ring: 'result' },
    { text: 'And if the same position comes up three times, the game is a draw.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: fromMark('tips', 7000), to: fromMark('final turn', 8400, -10) }, lines: [
    { text: 'A few tips. Watch the waiting wind. It tells you what your rival will hold next.', ring: 'waitingLeft' },
    { text: 'Look at both of your rival\'s winds before you sail, and keep your lead boat out of their reach.', ring: 'cobaltWinds' },
    { text: 'Before you sail next to an enemy boat, check whether one of its winds can reach you.', ring: 'chart' },
    { text: 'And a small boat can make good bait, if losing it opens a path to the lead boat.', ring: 'chart' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to set sail. Have fun!' },
  ] },
];
