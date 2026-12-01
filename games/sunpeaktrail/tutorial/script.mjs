// Sunpeak Trail's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'sunpeaktrail',
  title: 'Sunpeak Trail',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f2b43c',
  tagline: 'Race through jungle, river and village to the sun terrace, building a stronger deck as you go.',
};

const LOG = ['sunpeaktrail.round', 'sunpeaktrail.turn', 'sunpeaktrail.mode', 'sunpeaktrail.ready', 'sunpeaktrail.help', 'sunpeaktrail.over',
  'sunpeaktrail.winner', 'sunpeaktrail.reason', 'sunpeaktrail.decisions', 'sunpeaktrail.kinds', 'sunpeaktrail.bought', 'sunpeaktrail.togo',
  'sunpeaktrail.blocks', 'sunpeaktrail.cursor'];
const P = (k) => `sunpeaktrail.${k}`;

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 9.91, at: [0.60, 3.46] },
  table: { dur: 20.58, at: [0.60, 5.36, 11.13, 14.79, 17.20] },
  cards: { dur: 10.54, at: [0.60, 7.92] },
  move: { dur: 24.91, at: [0.60, 5.44, 14.44, 19.32] },
  buy: { dur: 13.99, at: [0.60, 5.55, 9.76] }, // the pool job's pad was built with 14.23 (the reserve line was reworded after it); its presses come before 9.76 s
  endturn: { dur: 13.28, at: [0.60, 6.35] },
  cpu: { dur: 4.24, at: [0.60] },
  terrain: { dur: 24.39, at: [0.60, 9.15, 15.08, 19.80] },
  tips: { dur: 14.96, at: [0.60, 6.66, 10.26] },
};
const fr = (s) => Math.round(s * 60);

// the table's modes and targets (src/game.h) and the rules' move kinds (src/rules.h, as tests/sunpeaktrail-play.mjs)
const UI_HAND = 1, UI_DEST = 2;
const TG_CARD = 0, TG_MARKET = 1, TG_HEX = 3, TG_PLATE = 5, PL_END = 0;
const M = { MOVE: 1, ENTER: 2, CLEAR: 3, BUY: 4, ACTION: 5, GUIDE: 6, PAY: 7, TRASH: 8, END: 10 };
const targetsOf = (s) => Array.from({ length: s[P('targets')] }, (_, i) => ({ i, kind: s[P('target_kind')][i], value: s[P('target_value')][i], move: s[P('target_move')][i], on: !!s[P('target_on')][i] }));

/** a press at an exact frame: run up to it, then press (at once when that frame has passed) */
async function pressAt(play, at, button = 'south') {
  const now = await play.now();
  if (at - 4 < now) at = now + 4;
  await play.until(at - 4);
  await play.tap(button);
}
/** the person may choose now (the table's own word for it) */
const ready = (s) => s[P('ready')] === 1 && !s[P('help')] && !s[P('over')];
/** walk the cursor with the d-pad to target i, toward it on the picture: the way that points most nearly at it, then
 * the other way, the first press that lands nearer taken */
async function walkTo(play, i) {
  for (let n = 0; n < 24; n++) {
    const s = await play.state();
    const c = s[P('cursor')];
    if (c === i) return;
    const px = s[P('target_px')];
    if (c < 0) { await play.tap('right', { after: 2, settle: 8 }); continue; }
    const dist = (q) => Math.hypot(q[P('target_px')][2 * i] - q[P('target_px')][2 * q[P('cursor')]], q[P('target_px')][2 * i + 1] - q[P('target_px')][2 * q[P('cursor')] + 1]);
    const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
    const h1 = dx > 0 ? 'right' : 'left', v1 = dy > 0 ? 'down' : 'up';
    const d0 = dist(s);
    for (const way of Math.abs(dx) >= Math.abs(dy) ? [h1, v1] : [v1, h1]) {
      await play.tap(way, { after: 2, settle: 8 });
      const q = await play.state();
      if (q[P('cursor')] === i || (q[P('cursor')] >= 0 && dist(q) < d0)) break;
    }
  }
  throw new Error(`the cursor never reached target ${i}`);
}
/** one scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 120)}`); }
}
/** the target the cursor stands on if it is lit and wanted, else the first lit wanted one */
function pick(s, want) {
  const ts = targetsOf(s), c = ts[s[P('cursor')]];
  if (c && c.on && want(c)) return c.i;
  const t = ts.find((x) => x.on && want(x));
  return t ? t.i : -1;
}
/** play on as a newcomer does: take what the cursor starts on (the table's suggestion) a beat after each choice comes */
async function playOn(play, until, beat = 40, marks = {}) {
  let kinds = (await play.state())[P('kinds')];
  while ((await play.now()) < until) {
    const s = await play.waitFor((x) => ready(x) || x[P('over')] || x['cw.frame'] >= until, { every: 4, what: 'a choice or the end', limit: 12000 });
    if (s[P('over')] || s['cw.frame'] >= until) return s;
    await pressAt(play, s['cw.frame'] + beat);
    const q = await play.state();
    const k = q[P('kinds')];
    for (const [name, bit] of Object.entries(M)) if ((k & (1 << bit)) && !(kinds & (1 << bit)) && marks[name]) await play.mark(marks[name]);
    kinds = k;
    const there = q[P('togo')].findIndex((d) => d === 0);
    if (there >= 0 && !marks.reached) { marks.reached = true; await play.mark(`explorer ${there} reached the terrace`); }
  }
  return play.state();
}

export const captures = {
  // Mara (a person on one pad) against one Easy computer on the Short Trail (no setup card), match seed 11. The
  // how-to-play card opens with the match and confirm shuts it. The first turn goes at the narration's pace: a jungle
  // card (its reach lights up, a see-through explorer on the hex offered), a market card bought, then the end-turn plate.
  // After the computer's turn the person takes what the table offers, a beat after each choice comes.
  main: {
    app: 'sunpeaktrail',
    seed: 1,
    env: { SUNPEAKTRAIL_SEATS: 'p', SUNPEAKTRAIL_RIVALS: '1', SUNPEAKTRAIL_LEVEL: '0', SUNPEAKTRAIL_ROUTE: '3', SUNPEAKTRAIL_SEED: '11' },
    log: LOG,
    frames: 9000,
    pad: [[601, 'south'], [2646, 'left'], [2659, 'left'], [2728, 'south'], [3587, 'south'], [4448, 'south'], [4815, 'right'], [5053, 'south'], [5650, 'south'], [5745, 'south'], [5800, 'south'], [5883, 'south'], [6114, 'south'], [6169, 'south'], [6252, 'south'], [6347, 'south'], [6402, 'south'], [6485, 'south'], [6816, 'south'], [6871, 'south'], [6954, 'south'], [7009, 'south'], [7092, 'south'], [7187, 'south'], [7426, 'south'], [7481, 'south'], [7564, 'south'], [7619, 'south'], [7702, 'south'], [7757, 'south'], [7860, 'south'], [7915, 'south'], [7998, 'south'], [8365, 'south'], [8420, 'south'], [8503, 'south'], [8566, 'south'], [8629, 'south']],
    expect: [
      { frame: 9000, state: { 'sunpeaktrail.kinds': (k) => (k & (1 << M.MOVE)) !== 0 && (k & (1 << M.END)) !== 0, 'sunpeaktrail.decisions': (d) => d >= 6 }, why: 'Mara moved and ended turns' },
    ],
    shots: [300, 900, 1500, 2100, 2600, 3000, 3400, 3800, 4200, 4600, 5000, 5400, 5800, 6200, 6600, 7000, 7400, 7800, 8200, 8600, 8990],
    async build(play) {
      const S = {};
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => x[P('help')] === 1, { every: 2, what: 'the how-to-play card' });
        S.goal = s['cw.frame'];
        await play.mark('scene goal');
      });
      await step(play, 'table', async () => {
        S.table = S.goal + fr(T.goal.dur);
        await play.until(S.table);
        await pressAt(play, S.table + 4);
        await play.mark('scene table');
        S.cards = S.table + fr(T.table.dur);
        await play.until(S.cards); await play.mark('scene cards');
      });
      // the first turn at the narration's pace: a card, its hex
      await step(play, 'move', async () => {
        await play.waitFor((x) => ready(x) && x[P('mode')] === UI_HAND, { every: 4, what: "Mara's first turn" });
        S.move = Math.max(await play.now(), S.cards + fr(T.cards.dur));
        await play.until(S.move); await play.mark('scene move');
        await play.until(S.move + fr(T.move.at[0] + 2.4));
        const card = pick(await play.state(), (t) => t.kind === TG_CARD && t.move === 0);
        if (card < 0) throw new Error('no card to move with');
        await walkTo(play, card);
        await pressAt(play, S.move + fr(T.move.at[0] + 3.8));
        await play.mark('reach');
        const s = await play.state();
        if (s[P('mode')] !== UI_DEST) throw new Error(`the card did not show its reach (mode ${s[P('mode')]})`);
        const hex = pick(s, (t) => t.kind === TG_HEX && t.move === M.MOVE);
        if (hex < 0) throw new Error('no hex to go to');
        await walkTo(play, hex);
        await pressAt(play, S.move + fr(T.move.at[3] - 0.6));
        await play.mark('moved');
      });
      // a buy, then the end of the turn
      await step(play, 'buy', async () => {
        S.buy = Math.max(await play.now(), S.move + fr(T.move.dur));
        await play.until(S.buy); await play.mark('scene buy');
        await play.waitFor((x) => ready(x) && x[P('mode')] === UI_HAND, { every: 4, what: 'the hand again' });
        await play.until(S.buy + fr(T.buy.at[0] + 2.4));
        const m = pick(await play.state(), (t) => t.kind === TG_MARKET && t.move === M.BUY);
        if (m < 0) throw new Error('nothing in the market to buy');
        await walkTo(play, m);
        await pressAt(play, S.buy + fr(T.buy.at[1] + 2.6));
        await play.mark('bought');
      });
      await step(play, 'endturn', async () => {
        S.endturn = Math.max(await play.now(), (S.buy || 0) + fr(T.buy.dur));
        await play.until(S.endturn); await play.mark('scene endturn');
        await play.waitFor((x) => ready(x) && x[P('mode')] === UI_HAND, { every: 4, what: 'the hand again' });
        const e = pick(await play.state(), (t) => t.kind === TG_PLATE && t.value === PL_END);
        if (e < 0) throw new Error('no end-turn plate');
        await walkTo(play, e);
        await pressAt(play, S.endturn + fr(T.endturn.at[0] + 3.4));
        await play.mark('turn ended');
      });
      await step(play, 'cpu', async () => {
        S.cpu = Math.max(await play.now(), (S.endturn || 0) + fr(T.endturn.dur));
        await play.until(S.cpu); await play.mark('scene cpu');
        await play.waitFor((x) => ready(x) || x[P('over')], { every: 4, what: "Mara's second turn" });
        await play.mark('mara again');
      });
      // play on: the terrain and the tips run over the next turns
      await step(play, 'terrain', async () => {
        await play.mark('scene terrain');
        const marks = { ENTER: 'rubble', CLEAR: 'barrier', PAY: 'paid', TRASH: 'removed', ACTION: 'action', BUY: 'buy' };
        await playOn(play, (await play.now()) + fr(T.terrain.dur + 2), 40, marks);
        await play.mark('scene tips');
        await playOn(play, 8900, 40, marks);
      });
      await play.until(Math.max((await play.now()) + 1, 9000));
      await play.mark('end');
    },
  },
  // The same table played to its end with short beats: the person takes what the table offers each time (the newcomer
  // gate's way), until someone reaches the terrace and the round is played out.
  ending: {
    app: 'sunpeaktrail',
    seed: 1,
    env: { SUNPEAKTRAIL_SEATS: 'p', SUNPEAKTRAIL_RIVALS: '1', SUNPEAKTRAIL_LEVEL: '0', SUNPEAKTRAIL_ROUTE: '3', SUNPEAKTRAIL_SEED: '11', SUNPEAKTRAIL_FAST: '1' },
    log: LOG,
    frames: 9000,
    pad: [[6, 'south'], [33, 'south'], [68, 'south'], [95, 'south'], [126, 'south'], [153, 'south'], [184, 'south'], [295, 'south'], [330, 'south'], [425, 'south'], [460, 'south'], [487, 'south'], [518, 'south'], [545, 'south'], [576, 'south'], [667, 'south'], [694, 'south'], [725, 'south'], [752, 'south'], [783, 'south'], [818, 'south'], [937, 'south'], [964, 'south'], [995, 'south'], [1022, 'south'], [1053, 'south'], [1080, 'south'], [1111, 'south'], [1262, 'south'], [1289, 'south'], [1324, 'south'], [1351, 'south'], [1382, 'south'], [1409, 'south'], [1440, 'south'], [1467, 'south'], [1494, 'south'], [1585, 'south'], [1620, 'south'], [1735, 'south'], [1762, 'south'], [1793, 'south'], [1820, 'south'], [1851, 'south'], [1878, 'south'], [1913, 'south'], [1940, 'south'], [1971, 'south'], [2086, 'south'], [2121, 'south'], [2272, 'south'], [2307, 'south'], [2450, 'south'], [2477, 'south'], [2524, 'south'], [2563, 'south'], [2598, 'south'], [2717, 'south'], [2744, 'south'], [2791, 'south'], [2818, 'south'], [2849, 'south'], [2876, 'south'], [2907, 'south'], [2942, 'south'], [3097, 'south'], [3124, 'south'], [3155, 'south'], [3182, 'south'], [3213, 'south'], [3240, 'south'], [3291, 'south']],
    expect: [{ frame: 9000, state: { 'sunpeaktrail.over': 1, 'sunpeaktrail.reason': 0 }, why: 'an explorer reached the terrace and the round was played out' }],
    shots: [600, 1200, 1800, 2400, 3000, 3600, 4200, 4800, 5400, 6000, 6600, 7200, 7800, 8400, 8990],
    async build(play) {
      await step(play, 'ending', async () => {
        await play.waitFor((x) => x[P('help')] === 1, { every: 2, what: 'the how-to-play card' });
        await play.tap('south');
        const marks = { ENTER: 'rubble', CLEAR: 'barrier', PAY: 'paid', TRASH: 'removed', ACTION: 'action' };
        let s = await playOn(play, 8600, 12, marks);
        if (!s[P('over')]) throw new Error(`nobody reached the terrace by frame 8600 (to go ${s[P('togo')]})`);
        await play.mark('over');
      });
      await play.until(Math.max((await play.now()) + 1, 9000));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the pool job's shots (main 3000, 5000; ending 3600). The map
// follows the explorer to move, so the map lines ring the whole map area, never a hex.
export const targets = {
  help: { box: [122, 106, 1676, 778] },         // the how-to-play card
  map: { box: [510, 0, 910, 740] },
  explorers: { box: [18, 15, 490, 360] },       // each explorer, hexes to go, the cards in hand
  barriersMara: { box: [392, 112, 100, 50] },   // the barriers Mara keeps (shown once she has one)
  route: { box: [18, 380, 490, 347] },
  market: { box: [1425, 85, 480, 630] },
  reserve: { box: [1425, 720, 480, 335] },
  hand: { box: [300, 828, 690, 245] },
  info: { box: [180, 750, 930, 85] },           // what the cursor's choice does, and the prompts
  plates: { box: [1205, 858, 218, 184] },       // End turn, and Keep hand, end
  result: { box: [422, 240, 1076, 450] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Sunpeak Trail.' },
    { text: 'Explorers race through jungle, rivers and villages, to reach the sun terrace at the end of the trail.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'Your goal: be the first to reach the sun terrace.', ring: 'help' },
    { text: 'Hands are open, so everyone sees every card. This card sums up the rules, whenever you need them.', ring: 'help' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 616 }, lines: [
    { text: 'Here is the table. The map is in the middle, with the explorers on the landing.', ring: 'map' },
    { text: 'At the top left is each explorer, with their cards, and how many hexes they still have to go.', ring: 'explorers' },
    { text: 'Below that is the whole route, from the landing to the terrace.', ring: 'route' },
    { text: 'The market on the right sells new cards.', ring: 'market' },
    { text: 'And your hand of four cards is along the bottom.', ring: 'hand' },
  ] },
  { id: 'cards', clip: { capture: 'main', from: 1832 }, lines: [
    { text: 'Everyone starts with the same eight cards: three jungle cards, four coin cards, and one paddle card for the water.', ring: 'hand' },
    { text: 'The number on a card is its strength.', ring: 'hand' },
  ] },
  { id: 'move', clip: { capture: 'main', from: 2464 }, lines: [
    { text: 'On your turn, play cards from your hand in any order. To move, choose a card.', ring: 'hand' },
    { text: 'Every hex has a terrain and a strength. A card crosses hexes of its own terrain, as long as their strengths add up to no more than its own.', ring: 'map' },
    { text: 'The hexes it can reach light up, and a see through explorer shows where you will land.', ring: 'map' },
    { text: 'Cards never add together for one hex, and strength a card leaves over is lost.', ring: 'info' },
  ] },
  { id: 'buy', clip: { capture: 'main', from: 3959 }, lines: [
    { text: 'You may also buy one card a turn from the market, paid with the cards in your hand.', ring: 'market' },
    { text: 'A coin card pays its coins. Any other card pays half a coin.', ring: 'hand' },
    { text: 'The reserve below opens up once a market stack is sold out.', ring: 'reserve' },
  ] },
  { id: 'endturn', clip: { capture: 'main', from: 4813 }, lines: [
    { text: 'When you are done, end your turn. The cards you played are discarded, and you draw back up to four.', ring: 'plates' },
    { text: 'When your draw pile runs out, your discards are shuffled into a new one, so the cards you buy come back to help you.', ring: 'hand' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 5068, to: 5600, fit: true }, lines: [
    { text: 'Then the computer takes its turn, by the same rules.', ring: 'explorers' },
  ] },
  { id: 'terrain', clip: { capture: 'main', from: 5610 }, lines: [
    { text: 'Jungle needs jungle cards, water needs paddling, and a village needs coins. A wild card picks one terrain for its whole move.', ring: 'map' },
    { text: 'Rubble makes you discard cards to climb it. A camp makes you remove cards from your deck for good.', ring: 'map' },
    { text: 'Removing weak cards is a good thing: your strong cards come around more often.', ring: 'hand' },
    { text: 'Mountains and rocks stop you, and two explorers never share a hex.', ring: 'map' },
  ] },
  { id: 'barriers', clip: { capture: 'ending', from: 1250 }, lines: [
    { text: 'Barriers close the borders between map pieces. Pay one card of that terrain and strength to open one, and keep it.', ring: 'map' },
    { text: 'Finish a move next to a cave, and you take a find: a bonus card you can use once.', ring: 'map' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 3200 }, lines: [
    { text: 'When an explorer reaches the terrace, the round is played out, so everyone has the same number of turns.', ring: 'explorers' },
    { text: 'Of those who made it, the one who opened the most barriers wins.', ring: 'result' },
    { text: 'Here, Mara reaches the terrace first, with two barriers, and wins the race!', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 7202 }, lines: [
    { text: 'A few tips. Buy stronger cards early. A jungle three goes much farther than a jungle one.', ring: 'market' },
    { text: 'Look at the whole route, and buy the cards its terrain needs.', ring: 'route' },
    { text: 'And point at anything, or move the cursor onto it, to read what it does.', ring: 'info' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to take the trail. Have fun!' },
  ] },
];
