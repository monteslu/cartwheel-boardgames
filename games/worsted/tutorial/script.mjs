// Worsted's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a
// newer out/tutorial/worsted/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"ending":[{"name":"scene round","frame":140},{"name":"scene sell","frame":985},{"name":"era banner","frame":2520},{"name":"scene era","frame":2538},{"name":"scene tips","frame":3753},{"name":"scene results","frame":4491},{"name":"end","frame":5025}],"main":[{"name":"scene goal","frame":4},{"name":"scene table","frame":1410},{"name":"scene build","frame":3212},{"name":"card","frame":3712},{"name":"scene link","frame":4846},{"name":"scene actions","frame":5709},{"name":"end","frame":6680}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/worsted/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'worsted',
  title: 'Worsted',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  gameVolume: 1.1, gameDucked: 0.4, // the game's sounds are soft clicks and short chimes: lifted so they are heard under the voice, still ducked about 9 dB
  accent: '#c0504a',
  tagline: 'Build mills and pits across the West Riding, join them by canal and railway, and sell to the world.',
};

const LOG = ['wo.help', 'wo.era', 'wo.round', 'wo.phase', 'wo.turn', 'wo.acts', 'wo.decisions', 'wo.pad_kinds', 'wo.vp', 'wo.money',
  'wo.income', 'wo.tiles', 'wo.flipped', 'wo.links', 'wo.winner', 'wo.games_done'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 23.43, at: [0.60, 7.03, 12.08] },
  table: { dur: 30.03, at: [0.60, 7.15, 13.71, 17.02, 23.39] },
  build: { dur: 27.24, at: [0.60, 8.55, 16.21, 19.31] },
  link: { dur: 14.38, at: [0.60, 4.78, 10.33] },
  actions: { dur: 15.34, at: [0.60, 6.73] },
  sell: { dur: 20.28, at: [0.60, 6.69, 14.23] },
  round: { dur: 6.98, at: [0.60] },
  era: { dur: 16.95, at: [0.60, 9.07] },
  results: { dur: 7.90, at: [0.60, 4.21] },
  tips: { dur: 15.91, at: [0.60, 5.76, 10.92] },
};
const fr = (s) => Math.round(s * 60);

// the kinds of move a lit target stands for (wo.tkind; rules.h WO_MV_*) and the phases (WO_PH_*)
const K = { build: 1, link: 2, sell: 3, develop: 4, loan: 5, scout: 6, pass: 7, card: 8, stop: 9, freedev: 10, market: 11 };
const PH = { setup: 0, act: 1, card: 2, dev2: 3, net2: 4, sell2: 5, bonus: 6, sellm: 7, draw: 8, over: 9 };

const GAME = 'worsted';
/** a mark of the schedule last built (out/tutorial/worsted/<capture>-built.json), or undefined */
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

/** the person (Scarlet, seat 0) has a choice to make: the card is shut, a target lit under the cursor */
const ready = (s) => s['wo.turn'] === 0 && !s['wo.help'] && s['wo.ntargets'] > 0 && s['wo.cursor'] >= 0 && s['wo.winner'] < 0;
const kindAt = (s) => s['wo.tkind'][s['wo.cursor']];
/** the best rated lit target of a kind (-1: none) */
function best(s, kind) {
  let b = -1;
  for (let t = 0; t < s['wo.tkind'].length; t++) if (s['wo.tkind'][t] === kind && (b < 0 || s['wo.tval'][t] > s['wo.tval'][b])) b = t;
  return b;
}
/** a press at an absolute frame (as soon as it can when that frame has passed) */
const pressAt = (play, at, button = 'south') => play.tapAt(at, button, { settle: 8 });
/** walk the cursor with the d-pad to target t, one press every `gap` frames, toward it on the picture */
async function walkTo(play, t, gap = 10) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 40; n++) {
    const c = s['wo.cursor'];
    if (c === t) return s;
    const px = s['wo.tpx'], dx = px[2 * t] - px[2 * c], dy = px[2 * t + 1] - px[2 * c + 1];
    const h = dx > 0 ? 'right' : 'left', v = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h, v, v === 'down' ? 'up' : 'down', h === 'right' ? 'left' : 'right'] : [v, h, h === 'right' ? 'left' : 'right', v === 'down' ? 'up' : 'down'];
    const b = order.find((x) => !tried.has(`${c}:${x}`));
    if (!b) break;
    tried.add(`${c}:${b}`);
    await play.tap(b, { after: gap, len: 3, settle: 6 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${t} (at ${s['wo.cursor']})`);
}
/** wait for the person's next choice (the card to pay with, a market, ...) and confirm what the cursor offers at `at` */
async function confirmNext(play, at, what) {
  await play.waitFor(ready, { every: 2, limit: 600, what });
  await pressAt(play, at);
}
/** a scene's steps: a failure marks MISSED and the build carries on */
async function step(play, id, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${id}: ${String(e && e.message || e).slice(0, 160)}`); }
}

/**
 * The person's play: whenever it is their choice, confirm what the cursor offers (the table's suggestion) after `gap`
 * frames, except where a scene wants the moment: `scenes` is a list of { id, when(s, done), run(s) } tried in order at
 * each of the person's choices (a scene runs once). `events(s)` sees every state polled. Stops when stop(s) holds.
 */
async function playOn(play, { scenes, events = async () => {}, stop, limit, gap = 12 }) {
  const done = new Set();
  for (;;) {
    const s = await play.state();
    await events(s, done);
    if (stop(s, done)) return;
    if (s['cw.frame'] > limit) throw new Error(`build: frame ${s['cw.frame']} passed the limit ${limit} (scenes done: ${[...done]})`);
    if (!ready(s)) { await play.wait(6); continue; }
    const sc = scenes.find((x) => !done.has(x.id) && x.when(s, done));
    if (sc) {
      done.add(sc.id);
      await step(play, sc.id, () => sc.run(s));
      continue;
    }
    await play.tap('south', { after: gap, settle: 6 });
  }
}

export const captures = {
  // A person (Scarlet) on one pad against an Easy computer (Indigo), seed 11, at the computer's own pace, so the
  // how-to-play card opens first. The person confirms what the cursor offers (the table's suggestion), and waits on the
  // moments the narration explains: the table at their first choice, their first build (walked to from round 2 when the suggestion is something else) and the card that pays for it,
  // their first canal (walked to when the suggestion is something else, from round 2), then the other actions.
  main: {
    app: 'worsted',
    seed: 1,
    env: { WORSTED_SEATS: 'p,c0', WORSTED_SEED: '11' },
    log: LOG,
    frames: 9000,
    pad: [[1374, 'south'], [3701, 'south'], [4305, 'south'], [5086, 'south'], [5223, 'south'], [6671, 'south']],
    expect: [
      { frame: 9000, state: { 'wo.pad_kinds': (v) => v[K.build] >= 1 && v[K.card] >= 2 }, why: 'a build, paid with a card, from the pad' },
      { frame: 9000, state: { 'wo.pad_kinds': (v) => v[K.link] >= 1 }, why: 'a canal laid from the pad' },
      { frame: 9000, state: { 'wo.help': 0, 'wo.links': (v) => v[0] >= 1 }, why: 'the card closed; Scarlet has a link on the board' },
    ],
    shots: shotsAt('main', 9000, [['scene goal', 3], ['scene goal', 16], ['scene table', 2], ['scene table', 13], ['scene table', 24],
      ['scene build', 3], ['scene build', 10], ['card', 1], ['scene build', 22], ['scene link', 3], ['scene link', 9],
      ['scene actions', 3], ['scene actions', 10]]),
    async build(play) {
      let G = 0;
      await step(play, 'goal', async () => {
        await play.waitFor((s) => s['wo.help'] === 1, { every: 2, what: 'the how-to-play card' });
        G = await play.now();
        await play.mark('scene goal');
        await pressAt(play, G + fr(T.goal.dur - 0.6));
      });
      await step(play, 'play', () => playOn(play, {
        limit: 8600,
        stop: (s, done) => done.has('actions') && s['cw.frame'] > (done.end || 0),
        scenes: [
          { id: 'table', when: () => true, async run() {
            const A = Math.max(await play.now(), G + fr(T.goal.dur));
            await play.until(A);
            await play.mark('scene table');
            await play.until(A + fr(T.table.dur));
          } },
          { id: 'build', when: (s) => s['wo.phase'] === PH.act && (kindAt(s) === K.build || (s['wo.round'] >= 2 && best(s, K.build) >= 0)), async run(s) {
            const A = await play.now();
            await play.mark('scene build');
            if (kindAt(s) !== K.build) { await play.until(A + fr(T.build.at[0] + 2.0)); await walkTo(play, best(s, K.build)); }
            await pressAt(play, A + fr(T.build.at[1] - 0.4));
            await play.mark('card');
            await confirmNext(play, A + fr(T.build.at[2] + 2.0), 'the card to pay with');
            await play.until(A + fr(T.build.dur));
          } },
          { id: 'link', when: (s) => s['wo.phase'] === PH.act && (kindAt(s) === K.link || (s['wo.round'] >= 2 && best(s, K.link) >= 0)), async run(s) {
            const A = await play.now();
            await play.mark('scene link');
            await play.until(A + fr(T.link.at[0] + 1.5));
            await walkTo(play, kindAt(s) === K.link ? s['wo.cursor'] : best(s, K.link));
            await pressAt(play, A + fr(T.link.at[0] + 3.4));
            await confirmNext(play, A + fr(T.link.at[1] + 1.5), 'the card to pay with');
            await play.until(A + fr(T.link.dur));
          } },
          { id: 'actions', when: (s, done) => done.has('build') && done.has('link') && s['wo.phase'] === PH.act, async run() {
            const A = await play.now();
            await play.mark('scene actions');
            await play.until(A + fr(T.actions.dur) + 30);
          } },
        ],
        events: async (s, done) => { if (done.has('actions') && !done.end) done.end = s['cw.frame']; },
      }));
      await play.mark('end');
    },
  },
  // The same table played to its end at the game's quick test pace (WORSTED_FAST: no how-to-play card, the computer
  // without pauses): the person confirms the suggestion every 12 frames, and waits on the moments the narration
  // explains: their first sale (walked to in the railway era if the suggestion never was one), the start of round 3,
  // the railway era's first choice after its banner, a railway, and the final count.
  ending: {
    app: 'worsted',
    seed: 1,
    env: { WORSTED_SEATS: 'p,c0', WORSTED_SEED: '11', WORSTED_FAST: '1' },
    log: LOG,
    frames: 9000,
    pad: [[20, 'south'], [41, 'south'], [62, 'south'], [83, 'south'], [104, 'south'], [125, 'south'], [571, 'south'], [592, 'south'], [613, 'south'], [634, 'south'], [655, 'south'], [676, 'south'], [709, 'south'], [730, 'south'], [751, 'south'], [772, 'south'], [805, 'south'], [826, 'south'], [847, 'south'], [868, 'south'], [907, 'south'], [928, 'south'], [949, 'south'], [970, 'south'], [1356, 'south'], [1839, 'south'], [1909, 'south'], [2214, 'south'], [2235, 'south'], [2262, 'south'], [2283, 'south'], [2304, 'south'], [2325, 'south'], [2358, 'south'], [2379, 'south'], [2400, 'south'], [2421, 'south'], [2448, 'south'], [2469, 'south'], [2490, 'south'], [2511, 'south'], [3549, 'south'], [3570, 'south'], [3591, 'south'], [3612, 'south'], [3633, 'south'], [3654, 'south'], [3675, 'south'], [3696, 'south'], [3717, 'south'], [3738, 'south'], [3765, 'south'], [3786, 'south'], [3807, 'south'], [3828, 'south'], [3861, 'south'], [3882, 'south'], [3903, 'south'], [3924, 'south'], [3957, 'south'], [3978, 'south'], [3999, 'south'], [4020, 'south'], [4059, 'south'], [4080, 'south'], [4101, 'south'], [4122, 'south'], [4149, 'south'], [4170, 'south'], [4191, 'south'], [4212, 'south'], [4239, 'south'], [4260, 'south'], [4281, 'south'], [4302, 'south'], [4329, 'south'], [4350, 'south'], [4371, 'south'], [4392, 'south'], [4419, 'south'], [4440, 'south'], [4461, 'south'], [4482, 'south']],
    expect: [
      { frame: 9000, state: { 'wo.games_done': 1, 'wo.winner': (v) => v >= 0, 'wo.era': 1 }, why: 'both eras played; the final count' },
      { frame: 9000, state: { 'wo.pad_kinds': (v) => v[K.sell] + v[K.market] >= 1 }, why: 'Scarlet sold from the pad' },
    ],
    shots: shotsAt('ending', 9000, [['scene sell', 3], ['scene sell', 8], ['scene sell', 15], ['scene round', 4], ['era banner', 1],
      ['scene era', 6], ['scene era', 14], ['scene tips', 4], ['scene results', 1], ['scene results', 6]]),
    async build(play) {
      let eraAt = -1;
      await step(play, 'play', () => playOn(play, {
        limit: 8200,
        stop: (s) => s['wo.winner'] >= 0 && s['wo.games_done'] >= 1,
        events: async (s) => { if (s['wo.era'] === 1 && eraAt < 0) { eraAt = s['cw.frame']; await play.mark('era banner'); } },
        scenes: [
          { id: 'sell', when: (s) => kindAt(s) === K.sell || (s['wo.era'] === 1 && s['wo.phase'] === PH.act && best(s, K.sell) >= 0), async run(s) {
            const A = await play.now();
            await play.mark('scene sell');
            await play.until(A + fr(T.sell.at[0] + 1.5));
            await walkTo(play, kindAt(s) === K.sell ? s['wo.cursor'] : best(s, K.sell));
            await pressAt(play, A + fr(T.sell.at[1] - 0.5));
            // the market it goes to, the card, a second sale or stop: what the cursor offers, a beat apart
            for (let i = 0, at = A + fr(T.sell.at[2]); i < 4 && (await play.now()) < A + fr(T.sell.dur) - 40; i++, at += 70) {
              const x = await play.waitFor((y) => ready(y) || y['wo.turn'] !== 0, { every: 2, limit: 600, what: 'the sale\'s next choice' });
              if (x['wo.turn'] !== 0 || x['wo.phase'] === PH.act) break;
              await pressAt(play, at);
            }
            await play.until(A + fr(T.sell.dur));
          } },
          { id: 'round', when: (s) => s['wo.era'] === 0 && s['wo.round'] >= 3 && s['wo.phase'] === PH.act, async run() {
            const A = await play.now();
            await play.mark('scene round');
            await play.until(A + fr(T.round.dur));
          } },
          { id: 'era', when: (s) => s['wo.era'] === 1 && eraAt >= 0, async run() {
            await play.mark('scene era');
            await play.until(eraAt + fr(T.era.dur));
          } },
          { id: 'tips', when: (s) => s['wo.era'] === 1 && s['wo.round'] >= 3, async run() {
            await play.mark('scene tips');
            await play.tap('south', { after: 12, settle: 6 });
          } },
        ],
      }));
      await step(play, 'results', async () => {
        await play.waitFor((s) => s['wo.winner'] >= 0 && s['wo.games_done'] >= 1, { every: 4, limit: 600, what: 'the final count' });
        const E = await play.now();
        await play.mark('scene results');
        await play.until(Math.min(9000 - 2, E + fr(T.results.dur) + 60));
      });
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame (two players; the camera never moves), measured on this capture's own
// frames (main 184, 2850; ending 4551). Another pass is polishing the HUD's icons: measure them again on the final
// build's frames.
export const targets = {
  helpEras: { box: [236, 158, 1440, 84] },        // two eras; two actions, each paid with a card
  helpActions: { box: [236, 270, 1440, 350] },    // build, network, sell, develop, loan, scout
  helpScore: { box: [236, 648, 1440, 82] },       // income, the era's scoring
  helpInds: { box: [256, 758, 1300, 136] },       // the six industries and what flips them
  board: { box: [338, 98, 1204, 676] },
  panelMe: { box: [10, 8, 366, 446] },
  panelRival: { box: [10, 460, 366, 448] },
  panels: { box: [10, 8, 366, 900] },
  hand: { box: [606, 812, 1084, 112] },
  prices: { box: [1452, 98, 312, 174] },
  tiles: { box: [1486, 266, 350, 170] },
  plaques: { box: [1536, 476, 320, 112] },
  foot: { box: [696, 944, 1124, 132] },
  era: { box: [834, 2, 618, 48] },
  results: { box: [500, 216, 1152, 380] },
};

// Clips: game frames of the captures, from the marks of the schedule last built (out/tutorial/worsted/<capture>-built.json).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Worsted.' },
    { text: 'Build mills and works across the West Riding of Yorkshire, join the towns by canal and then by railway, and sell your goods to the world.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 2) }, lines: [
    { text: 'The game has two eras: first canals, then railways. The most points after the railway era wins.', ring: 'helpEras' },
    { text: 'Each turn you take two actions, and you pay for each one with a card from your hand.', ring: 'helpEras' },
    { text: 'There are six industries. Mills, works, and also potteries flip when you sell their goods. Collieries, ironworks, and breweries flip when their coal, iron or beer is used up.', ring: 'helpInds' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 1500) }, lines: [
    { text: 'Here is the board: real towns, with spaces for industries, and the canals and railways between them.', ring: 'board' },
    { text: 'Each player\'s panel shows their money, their income, and the cards in their hand. Every hand is face up.', ring: 'panels', caption: 'top-right' },
    { text: 'Your own cards also line the bottom of the table.', ring: 'hand' },
    { text: 'On the right are the market\'s coal and iron, and your own tiles, waiting to be built, lowest level first.', ring: [{ target: 'prices', for: 3.0 }, { target: 'tiles', at: 3.2 }] },
    { text: 'The words at the bottom say what the cursor\'s choice will do. In the first round, you get just one action.', ring: 'foot', caption: 'top' },
  ] },
  { id: 'build', clip: { capture: 'main', from: fromMark('main', 'scene build', 3000) }, lines: [
    { text: 'To build, pick a lit space. A town card builds in that town. An industry card builds that industry anywhere in your network.', ring: 'board' },
    { text: 'You pay money, plus coal or iron for the bigger tiles. Coal comes from a colliery joined to yours, or from the market.', ring: [{ target: 'foot', for: 3.0 }, { target: 'prices', at: 3.4 }], caption: 'top' },
    { text: 'Then pay for the action with a card from your hand.', ring: 'hand' },
    { text: 'A new colliery or ironworks comes with its cubes. Anyone may use them, and when the last one is gone, the tile flips.', ring: 'board' },
  ] },
  { id: 'link', clip: { capture: 'main', from: fromMark('main', 'scene link', 4500) }, lines: [
    { text: 'A network action lays a canal next to your network, for three money.', ring: 'board' },
    { text: 'Your network is every town where you have a tile or a link. It decides where you can build.', ring: 'board' },
    { text: 'In the canal era, you can have just one tile in each town.', ring: 'board' },
  ] },
  { id: 'actions', clip: { capture: 'main', from: fromMark('main', 'scene actions', 6000) }, lines: [
    { text: 'There are other actions. Develop takes tiles off your board for an iron each, to reach better levels.', ring: 'tiles' },
    { text: 'A loan gives you thirty money, but drops your income three levels. Scout trades three cards for two wild ones. Or you can pass.', ring: 'plaques' },
  ] },
  { id: 'sell', clip: { capture: 'ending', from: fromMark('ending', 'scene sell', 1200) }, lines: [
    { text: 'To sell, pick a mill, works or pottery that\'s joined to an outside market that buys its goods.', ring: 'board' },
    { text: 'Selling needs beer from a brewery, yours or another player\'s joined to it, or the market\'s own barrel, which pays a bonus.', ring: 'board' },
    { text: 'Once a tile has flipped, it raises your income, and it scores its points at the end of the era.', ring: 'panelMe', caption: 'top-right' },
  ] },
  { id: 'round', clip: { capture: 'ending', from: fromMark('ending', 'scene round', 2000) }, lines: [
    { text: 'After each round, everyone takes their income, and whoever spent the least goes first next round.', ring: 'panels', caption: 'top-right' },
  ] },
  { id: 'era', clip: { capture: 'ending', from: fromMark('ending', 'era banner', 3500, -20) }, lines: [
    { text: 'When the cards run out, the era ends. Each link scores the link points of the places at its ends, and each flipped tile scores its points.', ring: 'board' },
    { text: 'Then the canals and the level one tiles leave the board, and the railway era begins. A railway costs five and a coal.', ring: 'era' },
  ] },
  { id: 'results', clip: { capture: 'ending', from: fromMark('ending', 'scene results', 5000) }, lines: [
    { text: 'After the railway era is scored, the most points wins!', ring: 'results' },
    { text: 'A tie goes to the higher income, then to more money.', ring: 'results' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: fromMark('ending', 'scene tips', 4000), to: fromMark('ending', 'scene results', 4491, -30), fit: true }, lines: [
    { text: 'A few tips. Build in towns that others will link to, so your links score more.', ring: 'board' },
    { text: 'Watch your income. It pays you every round, and every tile that flips raises it.', ring: 'panelMe', caption: 'top-right' },
    { text: 'And sell while a market still has its barrel. Its bonus can be worth a lot.', ring: 'board' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to build the West Riding. Have fun!' },
  ] },
];
