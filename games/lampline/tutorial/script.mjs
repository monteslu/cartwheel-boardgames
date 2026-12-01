// Lampline's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a
// newer out/tutorial/lampline/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"late":[{"name":"scene tips","frame":4914},{"name":"end","frame":5479}],"main":[{"name":"scene goal","frame":2},{"name":"scene tickets","frame":993},{"name":"scene table","frame":1991},{"name":"scene draw","frame":3435},{"name":"scene claim","frame":5154},{"name":"scene more","frame":7100},{"name":"end","frame":8228}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/lampline/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'lampline',
  title: 'Lampline',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  gameVolume: 1.1, gameDucked: 0.35, // the game's sounds are quiet, sparse clicks: lifted so they are heard under the voice (still 10 dB ducked)
  accent: '#f2b84b',
  heardAs: { ferries: ['fairies'] }, // said right; the recognizer spells the same sound another way
  tagline: 'Lay trains between real cities, with every hand and every ticket face up.',
};

const LOG = ['lampline.help', 'lampline.turns', 'lampline.seat', 'lampline.phase', 'lampline.mode', 'lampline.decisions', 'lampline.pad_kinds',
  'lampline.score', 'lampline.trains', 'lampline.routes', 'lampline.tickets', 'lampline.over', 'lampline.games_done'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 16.51, at: [0.60, 5.90, 12.46] },
  tickets: { dur: 16.64, at: [0.60, 9.20, 13.36] },
  table: { dur: 24.07, at: [0.60, 5.64, 10.93, 18.78] },
  draw: { dur: 21.35, at: [0.60, 4.65, 9.79, 14.27] },
  claim: { dur: 32.44, at: [0.60, 9.46, 14.38, 21.29, 28.32] },
  more: { dur: 16.84, at: [0.60, 5.83, 11.97] },
  late: { dur: 23.00, at: [0.60, 5.42, 18.19] },
  tips: { dur: 16.43, at: [0.60, 5.24, 8.61, 12.30] },
};
const fr = (s) => Math.round(s * 60);

// the kinds of target the table lights (lampline.target_kind; game.h TG_*) and the rules' phases (rules.h LL_PH_*)
const TG = { route: 1, market: 2, deck: 3, tickets: 4, stand: 5, city: 6, pay: 7, back: 8, keep: 9, ret: 10, tunnelPay: 11, tunnelDrop: 12, pass: 13 };
const PH = { keep0: 0, turn: 1, draw2: 2, keep: 3, tunnel: 4, over: 5, pay: 6 };
const F = (k) => `lampline.${k}`;

const GAME = 'lampline';
/** a mark of the schedule last built (out/tutorial/lampline/<capture>-built.json), or undefined */
function markOf(capture, name) {
  try { return JSON.parse(builtText(capture)).marks.find((x) => x.name === name); } catch { return undefined; }
}
/** a clip's first frame: that mark (plus `after` frames), else the fallback */
const fromMark = (capture, name, fallback, after = 0) => { const m = markOf(capture, name); return m ? Math.max(0, m.frame + after) : fallback; };
/** shots at the narrated moments, from the built marks: [mark name, seconds after it] (none before a build) */
function shotsAt(capture, frames, list) {
  const out = [];
  for (const [name, sec] of list) { const m = markOf(capture, name); if (m) out.push(Math.min(frames, m.frame + fr(sec))); }
  return [...new Set(out)].sort((a, b) => a - b);
}

/** the person (Player 1, seat 0) has a choice to make: the card shut, the table still, a target under the cursor */
const ready = (s) => s[F('seat')] === 0 && !s[F('help')] && !s[F('busy')] && s[F('targets')] > 0 && s[F('cursor')] >= 0 && !s[F('over')] && !s[F('games_done')];
const kindAt = (s) => s[F('target_kind')][s[F('cursor')]];
/** the first lit target of a kind (-1: none) */
const first = (s, kind) => { for (let t = 0; t < s[F('targets')]; t++) if (s[F('target_kind')][t] === kind) return t; return -1; };
/** a press at an absolute frame (as soon as it can when that frame has passed) */
const pressAt = (play, at, button = 'south') => play.tapAt(at, button, { settle: 8 });
/** walk the cursor with the d-pad to target t, one press every `gap` frames, toward it on the picture */
async function walkTo(play, t, gap = 10) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 40; n++) {
    const c = s[F('cursor')];
    if (c === t) return s;
    const px = s[F('target_px')], dx = px[2 * t] - px[2 * c], dy = px[2 * t + 1] - px[2 * c + 1];
    const h = dx > 0 ? 'right' : 'left', v = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h, v, v === 'down' ? 'up' : 'down', h === 'right' ? 'left' : 'right'] : [v, h, h === 'right' ? 'left' : 'right', v === 'down' ? 'up' : 'down'];
    const b = order.find((x) => !tried.has(`${c}:${x}`));
    if (!b) break;
    tried.add(`${c}:${b}`);
    await play.tap(b, { after: gap, len: 3, settle: 6 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${t} (at ${s[F('cursor')]})`);
}
/** a scene's steps: a failure marks MISSED and the build carries on */
async function step(play, id, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${id}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/** confirm what the cursor offers for the rest of the person's turn, the first at `at`, the others `beat` frames apart */
async function finishTurn(play, at, beat) {
  for (let i = 0, f = at; i < 10; i++, f += beat) {
    const x = await play.waitFor((y) => ready(y) || y[F('seat')] !== 0 || y[F('over')], { every: 2, limit: 900, what: 'the turn\'s next choice' });
    if (x[F('seat')] !== 0 || x[F('over')]) return;
    if (x[F('phase')] === PH.turn && i > 0) return; // a new turn of the person's (the rival moved in between)
    await pressAt(play, f);
  }
}

/**
 * The person's play: whenever it is their choice, confirm what the cursor offers (the table's suggestion) after `gap`
 * frames, except where a scene wants the moment: `scenes` is a list of { id, when(s, done), run(s) } tried in order at
 * each of the person's choices (a scene runs once). `events(s)` sees every state polled. Stops when stop(s, done) holds.
 */
async function playOn(play, { scenes, stop, limit, gap = 12, events = async () => {} }) {
  const done = new Set();
  for (;;) {
    const s = await play.state();
    await events(s, done);
    if (stop(s, done)) return;
    if (s['cw.frame'] > limit) throw new Error(`build: frame ${s['cw.frame']} passed the limit ${limit} (scenes done: ${[...done]})`);
    if (!ready(s)) { await play.wait(4); continue; }
    const sc = scenes.find((x) => !done.has(x.id) && x.when(s, done));
    if (sc) {
      done.add(sc.id);
      await step(play, sc.id, () => sc.run(s));
      continue;
    }
    await play.tap('south', { after: gap, settle: 6 });
  }
}
const mainTurn = (s) => s[F('phase')] === PH.turn;

export const captures = {
  // A person (Player 1) on one pad against one Normal computer company, on Europe (no setup card), seed 11, with the
  // game's short beats (LAMPLINE_FAST: the how-to-play card still opens first). The tickets kept at the start, the
  // table at the first turn, the person's first draw of cards, their first claim (the suggestion, or from their sixth
  // turn a lit route walked to), and a turn more while the other moves are explained. Otherwise the person confirms
  // what the cursor offers.
  main: {
    app: 'lampline',
    seed: 1,
    env: { LAMPLINE_SEATS: 'p', LAMPLINE_RIVALS: '1', LAMPLINE_MAP: '0', LAMPLINE_SEED: '11', LAMPLINE_FAST: '1' },
    log: LOG,
    frames: 9000,
    pad: [[957, 'south'], [1605, 'south'], [1675, 'south'], [1745, 'south'], [1815, 'south'], [3615, 'south'], [3774, 'south'], [4728, 'south'], [4757, 'south'], [4822, 'south'], [4851, 'south'], [4896, 'south'], [4925, 'south'], [4986, 'south'], [5015, 'south'], [5076, 'south'], [5105, 'south'], [5320, 'left'], [5339, 'down'], [5358, 'down'], [5377, 'left'], [5396, 'left'], [5430, 'south'], [8122, 'south'], [8151, 'south']],
    expect: [
      { frame: 9000, state: { [F('help')]: 0, [F('pad_kinds')]: (v) => v[TG.market] + v[TG.deck] >= 2 }, why: 'the card closed; cards drawn from the pad' },
      { frame: 9000, state: { [F('routes')]: (v) => v[0] >= 1 }, why: 'Player 1 claimed a route' },
    ],
    shots: shotsAt('main', 9000, [['scene goal', 3], ['scene goal', 10], ['scene tickets', 3], ['scene tickets', 12], ['scene table', 2],
      ['scene table', 8], ['scene table', 14], ['scene table', 20], ['scene draw', 4], ['scene draw', 9], ['scene claim', 4], ['scene claim', 11],
      ['scene claim', 17], ['scene more', 4], ['scene more', 11]]),
    async build(play) {
      let G = 0, turns = 0;
      await step(play, 'goal', async () => {
        await play.waitFor((s) => s[F('help')] === 1, { every: 2, what: 'the how-to-play card' });
        G = await play.now();
        await play.mark('scene goal');
        await pressAt(play, G + fr(T.goal.dur - 0.6));
      });
      await step(play, 'play', () => playOn(play, {
        limit: 8600,
        stop: (s, done) => done.has('more') && s[F('seat')] !== 0,
        scenes: [
          { id: 'tickets', when: (s) => s[F('phase')] === PH.keep0, async run() {
            const A = Math.max(await play.now(), G + fr(T.goal.dur));
            await play.until(A);
            await play.mark('scene tickets');
            await finishTurn(play, A + fr(T.tickets.at[1] + 1.0), 70);
            await play.until(A + fr(T.tickets.dur));
          } },
          { id: 'table', when: mainTurn, async run() {
            const A = await play.now();
            await play.mark('scene table');
            await play.until(A + fr(T.table.dur));
          } },
          { id: 'draw', when: (s) => mainTurn(s) && [TG.market, TG.deck].includes(kindAt(s)), async run() {
            const A = await play.now();
            await play.mark('scene draw');
            await finishTurn(play, A + fr(T.draw.at[0] + 2.4), fr(T.draw.at[1] + 1.0) - fr(T.draw.at[0] + 2.4));
            await play.until(A + fr(T.draw.dur));
          } },
          { id: 'claim', when: (s) => mainTurn(s) && (kindAt(s) === TG.route || (++turns >= 6 && first(s, TG.route) >= 0)), async run(s) {
            const A = await play.now();
            await play.mark('scene claim');
            await play.until(A + fr(T.claim.at[0] + 2.0));
            if (kindAt(s) !== TG.route) await walkTo(play, first(s, TG.route));
            await finishTurn(play, A + fr(T.claim.at[0] + 4.0), 70);
            await play.until(A + fr(T.claim.dur));
          } },
          { id: 'more', when: (s, done) => mainTurn(s) && done.has('claim'), async run() {
            const A = await play.now();
            await play.mark('scene more');
            await play.until(A + fr(T.more.dur));
          } },
        ],
      }));
      await play.until(Math.min(9000 - 2, (await play.now()) + 60));
      await play.mark('end');
    },
  },
  // The same table played on briskly (the person confirms the suggestion as soon as the table is still) to the end:
  // a stretch for the tips, the moment a company is down to two trains (the last round), and the final count held.
  // (The proving run, 2026-12-01, saw the game end near frame 5480.)
  late: {
    app: 'lampline',
    seed: 1,
    env: { LAMPLINE_SEATS: 'p', LAMPLINE_RIVALS: '1', LAMPLINE_MAP: '0', LAMPLINE_SEED: '11', LAMPLINE_FAST: '1' },
    log: LOG,
    frames: 8400,
    pad: [[8, 'south'], [21, 'south'], [34, 'south'], [47, 'south'], [60, 'south'], [141, 'south'], [162, 'south'], [219, 'south'], [240, 'south'], [297, 'south'], [318, 'south'], [355, 'south'], [376, 'south'], [429, 'south'], [450, 'south'], [503, 'south'], [524, 'south'], [577, 'south'], [598, 'south'], [707, 'south'], [776, 'south'], [841, 'south'], [862, 'south'], [915, 'south'], [936, 'south'], [997, 'south'], [1066, 'south'], [1087, 'south'], [1168, 'south'], [1189, 'south'], [1242, 'south'], [1307, 'south'], [1328, 'south'], [1381, 'south'], [1402, 'south'], [1439, 'south'], [1460, 'south'], [1525, 'south'], [1590, 'south'], [1611, 'south'], [1664, 'south'], [1701, 'south'], [1782, 'south'], [1803, 'south'], [1880, 'south'], [1893, 'south'], [1966, 'south'], [2039, 'south'], [2060, 'south'], [2141, 'south'], [2154, 'south'], [2227, 'south'], [2248, 'south'], [2329, 'south'], [2342, 'south'], [2403, 'south'], [2464, 'south'], [2485, 'south'], [2538, 'south'], [2559, 'south'], [2612, 'south'], [2633, 'south'], [2690, 'south'], [2711, 'south'], [2792, 'south'], [2813, 'south'], [2894, 'south'], [2915, 'south'], [2996, 'south'], [3017, 'south'], [3098, 'south'], [3119, 'south'], [3200, 'south'], [3221, 'south'], [3302, 'south'], [3323, 'south'], [3404, 'south'], [3425, 'south'], [3506, 'south'], [3527, 'south'], [3608, 'south'], [3629, 'south'], [3710, 'south'], [3731, 'south'], [3812, 'south'], [3833, 'south'], [3914, 'south'], [3935, 'south'], [4016, 'south'], [4037, 'south'], [4118, 'south'], [4139, 'south'], [4220, 'south'], [4241, 'south'], [4322, 'south'], [4343, 'south'], [4412, 'south'], [4429, 'south'], [4494, 'south'], [4507, 'south'], [4576, 'south'], [4589, 'south'], [4646, 'south'], [4667, 'south'], [4716, 'south'], [4733, 'south'], [4774, 'south'], [4811, 'south'], [4824, 'south'], [4837, 'south'], [4918, 'south'], [4931, 'south'], [4944, 'south'], [4985, 'south'], [5022, 'south'], [5035, 'south'], [5048, 'south'], [5145, 'south'], [5158, 'south'], [5215, 'south'], [5228, 'south'], [5301, 'south'], [5314, 'south'], [5371, 'south'], [5392, 'south']],
    expect: [
      { frame: 8400, state: { [F('routes')]: (v) => v[0] >= 2, [F('turns')]: (v) => v >= 12 }, why: 'the game well under way: routes claimed from the pad' },
      { frame: 8400, state: { [F('games_done')]: 1 }, why: 'the game ended: the final count' },
    ],
    shots: shotsAt('late', 8400, [['scene tips', 3], ['scene tips', 9], ['scene late', 3], ['scene late', 12], ['scene results', 2], ['scene results', 12]]),
    async build(play) {
      await step(play, 'goal', async () => {
        await play.waitFor((s) => s[F('help')] === 1, { every: 2, what: 'the how-to-play card' });
        await play.tap('south', { after: 6, settle: 6 });
      });
      await step(play, 'play', () => playOn(play, {
        limit: 8000,
        gap: 4,
        stop: (s) => s[F('games_done')] >= 1,
        // a company down to two trains: everyone's last turn (a mark only: no press moves)
        events: async (s, done) => {
          if (!done.has('late') && s[F('turns')] > 0 && Math.min(...s[F('trains')].slice(0, 2)) <= 2) { done.add('late'); await play.mark('scene late'); }
        },
        scenes: [
          { id: 'tips', when: (s) => s['cw.frame'] >= 4800 && mainTurn(s), async run() {
            await play.mark('scene tips');
            await play.tap('south', { after: 4, settle: 6 });
          } },
        ],
      }));
      await step(play, 'results', async () => {
        await play.waitFor((s) => s[F('games_done')] >= 1, { every: 4, limit: 600, what: 'the final count' });
        await play.mark('scene results');
        await play.until(Math.min(8400 - 2, (await play.now()) + fr(T.late.dur) + 60));
      });
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame (the camera never moves), measured on this capture's frames (main 182,
// 2111). The final count's box is an estimate from a small screenshot (late 5454): measure it on the rebuilt frames.
export const targets = {
  helpTurn: { box: [128, 176, 1364, 288] },       // one thing a turn: draw, claim, tickets, station
  helpScore: { box: [118, 468, 1374, 146] },      // points, the end
  map: { box: [168, 132, 1446, 664] },
  market: { box: [1580, 112, 160, 330] },
  deck: { box: [1644, 516, 170, 222] },
  station: { box: [1672, 730, 172, 86] },
  panels: { box: [10, 818, 1900, 258] },
  panelMe: { box: [10, 818, 950, 258] },
  banner: { box: [478, 8, 844, 134] },
  results: { box: [300, 84, 1320, 240] },
};

// Clips: game frames of the captures, from the marks of the schedule last built (out/tutorial/lampline/<capture>-built.json).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Lampline.', say: 'Welcome! Let\'s learn how to play Lamp Line.' },
    { text: 'Lay trains between real cities, and join the cities on your tickets before your rival blocks the way.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 2) }, lines: [
    { text: 'On your turn you do one thing: draw cards, claim a route, draw tickets, or build a station.', ring: 'helpTurn' },
    { text: 'Every route scores as you claim it, and tickets score at the end. Every hand and every ticket is face up.', ring: 'helpScore' },
    { text: 'Here, you play one company against one computer company.' },
  ] },
  { id: 'tickets', clip: { capture: 'main', from: fromMark('main', 'scene tickets', 1000), to: fromMark('main', 'scene tickets', 1805, 812) }, lines: [
    { text: 'First, your tickets. Each one names two cities. Join them with your trains by the end, and you score its points. Miss, and you lose them.' },
    { text: 'You\'re offered one long ticket and three short ones. Keep at least two.' },
    { text: 'Rings on the map mark the cities on your tickets.', ring: 'map' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 2000) }, lines: [
    { text: 'Here\'s the map of Europe. Colored routes join the cities, each a few cars long.', ring: 'map' },
    { text: 'The five face up cards of the market are on the right, with the deck and the tickets below.', ring: [{ target: 'market', for: 3.2 }, { target: 'deck', at: 3.4 }] },
    { text: 'Along the bottom, each company shows its trains, stations, cards and tickets. Everyone starts with forty two trains.', ring: 'panels', caption: 'top' },
    { text: 'The words at the top say what the cursor\'s choice will do. It starts on a good choice.', ring: 'banner' },
  ] },
  { id: 'draw', clip: { capture: 'main', from: fromMark('main', 'scene draw', 3000) }, lines: [
    { text: 'To draw cards, take two, each from the market or from the deck.', ring: ['market', 'deck'] },
    { text: 'The market shows what you\'ll get. The deck is a surprise, but it might hold an engine.', ring: ['market', 'deck'] },
    { text: 'An engine is wild. Take a face up engine, and that\'s your whole draw.', ring: 'market' },
    { text: 'The market refills at once. If three engines ever show together, all five cards are swapped for new ones.', ring: 'market' },
  ] },
  { id: 'claim', clip: { capture: 'main', from: fromMark('main', 'scene claim', 4000) }, lines: [
    { text: 'To claim a route, pay as many cards of its color as it has cars. A gray route takes any one color, and engines stand in for any card.', ring: 'map' },
    { text: 'Your trains go down on it, and you score at once. Longer routes score much more.', ring: 'panelMe', caption: 'top' },
    { text: 'A short route of one car scores a single point. Six cars are worth fifteen, and eight are worth twenty one.', ring: 'panelMe', caption: 'top' },
    { text: 'The glowing routes are the ones you can claim right now. Tunnels can ask for extra cards, and ferries need engines.', ring: 'map' },
    { text: 'With two companies, only one of a double route can be taken.', ring: 'map' },
  ] },
  { id: 'more', clip: { capture: 'main', from: fromMark('main', 'scene more', 5000) }, lines: [
    { text: 'You can also draw three new tickets, and keep at least one. The rest go under the pile.', ring: 'deck' },
    { text: 'Or build a station in a city. At the end, it lends you one rival route there, for your tickets.', ring: 'station' },
    { text: 'Your first station costs one card, the second two, and the third three.', ring: 'station' },
  ] },
  { id: 'late', clip: { capture: 'late', from: fromMark('late', 'scene late', 5300) }, lines: [
    { text: 'When a company is down to two trains or fewer, everyone plays one last turn.', ring: 'panels', caption: 'top' },
    { text: 'Then every ticket you joined adds its points, and each one you missed takes them away. Each station you didn\'t build is worth four more, and the longest unbroken line is worth ten. The most points wins!', ring: 'results' },
    { text: 'A tie goes to whoever joined more tickets, then to the longest line.', ring: 'results' },
  ] },
  { id: 'tips', clip: { capture: 'late', from: fromMark('late', 'scene tips', 4800), to: fromMark('late', 'scene tips', 5370, 456) }, lines: [
    { text: 'A few tips. Claim the routes your tickets need before your rival blocks them.', ring: 'map' },
    { text: 'Long routes score far more for each train than short ones.', ring: 'map' },
    { text: 'Read the open hands. They show what everyone is collecting.', ring: 'panels', caption: 'top' },
    { text: 'And take new tickets while you still have the trains to finish them.', ring: 'deck' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to lay your lines. Have fun!' },
  ] },
];
