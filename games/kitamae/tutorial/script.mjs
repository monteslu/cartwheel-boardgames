// Kitamae's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a
// newer out/tutorial/kitamae/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"main":[{"name":"scene goal","frame":4},{"name":"scene table","frame":943},{"name":"scene builder","frame":2701},{"name":"scene steward","frame":4108},{"name":"end","frame":5394}],"rest":[{"name":"scene ending","frame":2},{"name":"scene magistrate","frame":221},{"name":"scene merchant","frame":1420},{"name":"scene broker","frame":2191},{"name":"scene tips","frame":3230},{"name":"scene results","frame":4850},{"name":"end","frame":5565}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/kitamae/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'kitamae',
  title: 'Kitamae',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#d4553f',
  heardAs: { kitamae: ['ketomy'] }, // the game's name, said as Kita Mae, that the recognizer spells another way
  tagline: 'Send porters and boats along the old roads and coasts, build trading houses, and play the cards that score.',
};

const LOG = ['ki.help', 'ki.turns', 'ki.turn', 'ki.phase', 'ki.decisions', 'ki.pad_kinds', 'ki.score', 'ki.money', 'ki.houses',
  'ki.hand_n', 'ki.winner', 'ki.games_done', 'ki.end_by'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 15.65, at: [0.60, 4.51, 8.80] },
  table: { dur: 29.30, at: [0.60, 8.34, 15.59, 19.94, 24.54] },
  builder: { dur: 23.45, at: [0.60, 5.84, 11.96, 19.17] },
  steward: { dur: 19.39, at: [0.60, 8.02, 12.28] },
  merchant: { dur: 12.85, at: [0.60, 7.12] },
  broker: { dur: 10.96, at: [0.60, 7.58] },
  magistrate: { dur: 19.99, at: [0.60, 7.41, 9.66] },
  ending: { dur: 10.42, at: [0.60] },
  results: { dur: 10.91, at: [0.60, 7.94] },
  tips: { dur: 13.61, at: [0.60, 5.83, 9.89] },
};
const fr = (s) => Math.round(s * 60);

// the kinds of move a lit target stands for (ki.tkind; rules.h KI_MV_*), the phases (KI_PH_*) and the card types
// (ki.ttype: a hand card's or a market card's type; rules.h KI_C_*)
const K = { play: 1, lift: 2, drop: 3, buildnow: 4, build: 5, done: 6, prod: 7, coins: 8, buy: 9, sell: 10, copy: 11, card: 12, hire: 13 };
const PH = { setup: 0, play: 1, move: 2, drop: 3, build: 4, steward: 5, trade: 6, envoy: 7, buycard: 8, hire: 9, settler: 10, over: 11 };
const C = { builder: 0, steward: 1, merchant: 2, envoy: 3, broker: 4, agent: 5, magistrate: 6, settler: 7 };

const GAME = 'kitamae';
/** a mark of the schedule last built (out/tutorial/kitamae/<capture>-built.json), or undefined */
function markOf(capture, name) {
  try { return JSON.parse(builtText(capture)).marks.find((x) => x.name === name); } catch { return undefined; }
}
/** a clip's first frame: that mark (plus `after` frames), else the fallback */
const fromMark = (capture, name, fallback, after = 0) => { const m = markOf(capture, name); return m ? Math.max(0, m.frame + after) : fallback; };
/** the ending clip: the mark where the end is called (a build before 2026-12-01 marked it at frame 2, before the match:
 * then the last turns before the final count) */
function endingFrom() {
  const m = markOf('rest', 'scene ending');
  return m && m.frame > 60 ? m.frame : fromMark('rest', 'scene results', 4500, -480);
}
/** shots at the narrated moments, from the built marks: [mark name, seconds after it] (none before a build) */
function shotsAt(capture, frames, list) {
  const out = [];
  for (const [name, sec] of list) { const m = markOf(capture, name); if (m) out.push(Math.min(frames, m.frame + fr(sec))); }
  return [...new Set(out)].sort((a, b) => a - b);
}

/** the person (Vermilion, seat 0) has a choice to make: the card is shut, a target lit under the cursor */
const ready = (s) => s['ki.turn'] === 0 && !s['ki.help'] && s['ki.ntargets'] > 0 && s['ki.cursor'] >= 0 && s['ki.winner'] < 0 && !s['ki.games_done'];
/** the lit hand card of a type (-1: none) */
const cardOf = (s, type) => s['ki.tkind'].findIndex((k, t) => k === K.play && s['ki.ttype'][t] === type);
/** a press at an absolute frame (as soon as it can when that frame has passed) */
const pressAt = (play, at, button = 'south') => play.tapAt(at, button, { settle: 8 });
/** walk the cursor with the d-pad to target t, one press every `gap` frames, toward it on the picture */
async function walkTo(play, t, gap = 10) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 40; n++) {
    const c = s['ki.cursor'];
    if (c === t) return s;
    const px = s['ki.tpx'], dx = px[2 * t] - px[2 * c], dy = px[2 * t + 1] - px[2 * c + 1];
    const h = dx > 0 ? 'right' : 'left', v = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h, v, v === 'down' ? 'up' : 'down', h === 'right' ? 'left' : 'right'] : [v, h, h === 'right' ? 'left' : 'right', v === 'down' ? 'up' : 'down'];
    const b = order.find((x) => !tried.has(`${c}:${x}`));
    if (!b) break;
    tried.add(`${c}:${b}`);
    await play.tap(b, { after: gap, len: 3, settle: 6 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${t} (at ${s['ki.cursor']})`);
}
/** a scene's steps: a failure marks MISSED and the build carries on */
async function step(play, id, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${id}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/**
 * Play a card the narration names at frame `at` (walking to it when the cursor is elsewhere), then confirm what the
 * cursor offers for the rest of the turn, the first at `then` and the others `beat` frames apart, until the turn passes.
 */
async function playCard(play, type, at, then, beat) {
  const s = await play.state();
  const t = cardOf(s, type);
  if (t < 0) throw new Error(`build: no card of type ${type} lit (${s['ki.ttype'].filter((x, i) => s['ki.tkind'][i] === K.play)})`);
  await walkTo(play, t);
  await pressAt(play, at);
  for (let i = 0, f = then; i < 14; i++, f += beat) {
    const x = await play.waitFor((y) => ready(y) || y['ki.turn'] !== 0 || y['ki.games_done'], { every: 2, limit: 900, what: 'the turn\'s next choice' });
    if (x['ki.turn'] !== 0 || x['ki.games_done'] || x['ki.phase'] === PH.play) return;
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
const playPhase = (s) => s['ki.phase'] === PH.play;

export const captures = {
  // A person (Vermilion) on one pad against an Easy computer (Indigo), seed 11, at the computer's own pace, so the
  // how-to-play card opens first. The table at the person's first choice, then their first two turns, each card played
  // as the narration names it (the cursor walks to it) and the rest of the turn on what the cursor offers, a beat apart:
  // a Builder (move a traveller, build a house) and a Steward (a province makes goods).
  main: {
    app: 'kitamae',
    seed: 1,
    env: { KITAMAE_SEATS: 'p,c0', KITAMAE_SEED: '11' },
    log: LOG,
    frames: 8400,
    pad: [[907, 'south'], [2807, 'up'], [2893, 'south'], [3051, 'south'], [3131, 'south'], [3211, 'south'], [4214, 'up'], [4233, 'right'], [4288, 'south'], [4474, 'south'], [5283, 'south'], [5304, 'south'], [5325, 'south']],
    expect: [
      { frame: 8400, state: { 'ki.help': 0, 'ki.pad_kinds': (v) => v[K.play] >= 2 && v[K.build] >= 1 }, why: 'the card closed; two cards played and a house built from the pad' },
      { frame: 8400, state: { 'ki.houses': (v) => v[0] >= 1 }, why: 'Vermilion has a house' },
    ],
    shots: shotsAt('main', 8400, [['scene goal', 3], ['scene goal', 10], ['scene table', 2], ['scene table', 10], ['scene table', 16],
      ['scene table', 22], ['scene builder', 4], ['scene builder', 9], ['scene builder', 15], ['scene builder', 21], ['scene steward', 4],
      ['scene steward', 11]]),
    async build(play) {
      let G = 0;
      await step(play, 'goal', async () => {
        await play.waitFor((s) => s['ki.help'] === 1, { every: 2, what: 'the how-to-play card' });
        G = await play.now();
        await play.mark('scene goal');
        await pressAt(play, G + fr(T.goal.dur - 0.6));
      });
      await step(play, 'play', () => playOn(play, {
        limit: 8000,
        stop: (s, done) => done.has('steward') && s['ki.turn'] !== 0,
        scenes: [
          { id: 'table', when: playPhase, async run() {
            const A = Math.max(await play.now(), G + fr(T.goal.dur));
            await play.until(A);
            await play.mark('scene table');
            await play.until(A + fr(T.table.dur));
          } },
          { id: 'builder', when: playPhase, async run() {
            const A = await play.now();
            await play.mark('scene builder');
            await play.until(A + fr(T.builder.at[0] + 1.0));
            await playCard(play, C.builder, A + fr(T.builder.at[0] + 2.6), A + fr(T.builder.at[1]), 80);
            await play.until(A + fr(T.builder.dur));
          } },
          { id: 'steward', when: playPhase, async run() {
            const A = await play.now();
            await play.mark('scene steward');
            await play.until(A + fr(T.steward.at[0] + 1.0));
            await playCard(play, C.steward, A + fr(T.steward.at[0] + 2.4), A + fr(T.steward.at[0] + 5.5), 90);
            await play.until(A + fr(T.steward.dur));
          } },
        ],
      }));
      await play.until(Math.min(8400 - 2, (await play.now()) + 60));
      await play.mark('end');
    },
  },
  // The same table played to its end at the game's quick test pace (KITAMAE_FAST: no how-to-play card, the computer
  // without pauses): the person confirms what the cursor offers every 12 frames, and waits on the moments the narration
  // explains: their first Merchant, Broker and Magistrate (each the first time it is lit at the person's card choice,
  // from their third turn on), a stretch of play for the tips, the last turns and the final count.
  rest: {
    app: 'kitamae',
    seed: 1,
    env: { KITAMAE_SEATS: 'p,c0', KITAMAE_SEED: '11', KITAMAE_FAST: '1' },
    log: LOG,
    frames: 9000,
    pad: [[20, 'south'], [41, 'south'], [62, 'south'], [95, 'south'], [116, 'south'], [137, 'south'], [158, 'south'], [179, 'south'], [200, 'south'], [327, 'left'], [401, 'south'], [1526, 'right'], [1545, 'right'], [1564, 'right'], [1583, 'up'], [1602, 'right'], [1615, 'south'], [1720, 'south'], [1780, 'south'], [1840, 'south'], [2371, 'south'], [2491, 'south'], [2551, 'south'], [2861, 'south'], [2882, 'south'], [2903, 'south'], [2924, 'south'], [2951, 'south'], [2972, 'south'], [2993, 'south'], [3014, 'south'], [3035, 'south'], [3056, 'south'], [3077, 'south'], [3098, 'south'], [3119, 'south'], [3158, 'south'], [3179, 'south'], [3200, 'south'], [3221, 'south'], [3242, 'south'], [3263, 'south'], [3284, 'south'], [3311, 'south'], [3332, 'south'], [3359, 'south'], [3380, 'south'], [3401, 'south'], [3422, 'south'], [3455, 'south'], [3476, 'south'], [3497, 'south'], [3518, 'south'], [3539, 'south'], [3560, 'south'], [3581, 'south'], [3602, 'south'], [3653, 'south'], [3674, 'south'], [3695, 'south'], [3716, 'south'], [3737, 'south'], [3758, 'south'], [3779, 'south'], [3800, 'south'], [3827, 'south'], [3848, 'south'], [3869, 'south'], [3890, 'south'], [3911, 'south'], [3932, 'south'], [3953, 'south'], [3974, 'south'], [4007, 'south'], [4028, 'south'], [4049, 'south'], [4070, 'south'], [4091, 'south'], [4112, 'south'], [4145, 'south'], [4166, 'south'], [4187, 'south'], [4208, 'south'], [4235, 'south'], [4256, 'south'], [4283, 'south'], [4310, 'south'], [4331, 'south'], [4352, 'south'], [4373, 'south'], [4394, 'south'], [4415, 'south'], [4436, 'south'], [4457, 'south'], [4478, 'south'], [4499, 'south'], [4520, 'south'], [4541, 'south'], [4562, 'south'], [4589, 'south'], [4610, 'south'], [4649, 'south'], [4682, 'south'], [4703, 'south'], [4724, 'south'], [4751, 'south'], [4772, 'south'], [4793, 'south'], [4814, 'south'], [4841, 'south']],
    expect: [
      { frame: 9000, state: { 'ki.games_done': 1, 'ki.winner': (v) => v >= 0 }, why: 'the game ended; the final count' },
      { frame: 9000, state: { 'ki.pad_kinds': (v) => v[K.play] >= 8 && v[K.card] >= 1 }, why: 'cards played and a market card bought from the pad' },
    ],
    shots: shotsAt('rest', 9000, [['scene merchant', 3], ['scene merchant', 8], ['scene broker', 3], ['scene broker', 9], ['scene magistrate', 3],
      ['scene magistrate', 9], ['scene magistrate', 15], ['scene tips', 3], ['scene ending', 3], ['scene results', 2], ['scene results', 9]]),
    async build(play) {
      const mine = (s) => playPhase(s) && s['ki.pad_kinds'][K.play] >= 2;
      const scene = (id, type, t) => ({ id, when: (s) => mine(s) && cardOf(s, type) >= 0, async run() {
        const A = await play.now();
        await play.mark(`scene ${id}`);
        await play.until(A + fr(t.at[0] + 1.0));
        await playCard(play, type, A + fr(t.at[0] + 2.4), A + fr(t.at[0] + 4.4), 60);
        await play.until(A + fr(t.dur));
      } });
      await step(play, 'play', () => playOn(play, {
        limit: 8400,
        stop: (s) => s['ki.games_done'] >= 1,
        scenes: [
          scene('merchant', C.merchant, T.merchant),
          scene('broker', C.broker, T.broker),
          scene('magistrate', C.magistrate, T.magistrate),
          { id: 'tips', when: (s) => s['ki.turns'] >= 24, async run() {
            await play.mark('scene tips');
            await play.tap('south', { after: 12, settle: 6 });
          } },
        ],
        // the end is called (a fifteenth house or the market's last card): the last turns begin
        events: async (s, done) => { if (s['ki.turns'] > 0 && s['ki.end_by'] >= 0 && !done.has('ending')) { done.add('ending'); await play.mark('scene ending'); } },
      }));
      await step(play, 'results', async () => {
        await play.waitFor((s) => s['ki.games_done'] >= 1, { every: 4, limit: 600, what: 'the final count' });
        const E = await play.now();
        await play.mark('scene results');
        await play.until(Math.min(9000 - 2, E + fr(T.results.dur) + 60));
      });
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame (two players; the camera never moves), measured on this capture's frames
// (main 184, 1543) and art/shot-4.jpg (the final count).
export const targets = {
  helpTurn: { box: [276, 180, 1360, 118] },       // play one card; Builders
  helpCosts: { box: [276, 318, 1360, 84] },       // houses cost; Stewards, Merchants, Brokers
  helpPile: { box: [276, 418, 1360, 84] },        // Magistrate, Settlers
  helpEnd: { box: [276, 516, 1360, 84] },         // the end
  helpScore: { box: [276, 614, 1360, 120] },      // patrons
  board: { box: [214, 80, 1492, 800] },
  osaka: { box: [930, 330, 140, 110] },
  panelMe: { box: [12, 8, 234, 534] },
  goodsMe: { box: [20, 266, 222, 84] },
  panelRival: { box: [1674, 8, 236, 534] },
  hand: { box: [1258, 640, 420, 204] },
  discards: { box: [714, 706, 548, 150] },
  market: { box: [298, 108, 606, 142] },
  foot: { box: [560, 942, 1360, 136] },
  round: { box: [12, 942, 420, 136] },
  results: { box: [268, 238, 1384, 380] },
};

// Clips: game frames of the captures, from the marks of the schedule last built (out/tutorial/kitamae/<capture>-built.json).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Kitamae.', say: 'Welcome! Let\'s learn how to play Kita Mae.' },
    { text: 'Send porters and boats across old Japan, build trading houses in real towns, and gather the cards that score.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 2) }, lines: [
    { text: 'Each turn, you play one card from your hand, and do what it says.', ring: 'helpTurn' },
    { text: 'You build trading houses in the towns, paid for with coins and goods.', ring: 'helpCosts' },
    { text: 'At the end, every card you own scores for its patron, shown on its top band. The most points wins.', ring: 'helpScore' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 1000) }, lines: [
    { text: 'Here is the map: real towns, joined by roads on land and by lanes at sea. The city of Osaka sits in the middle.', ring: [{ target: 'board', for: 4.0 }, { target: 'osaka', at: 4.4 }] },
    { text: 'Your panel shows your coins, your houses, your storehouse of goods, and your cards. The computer\'s panel is on the right.', ring: [{ target: 'panelMe', for: 4.6 }, { target: 'panelRival', at: 4.8 }] },
    { text: 'Your hand lies in the sea at the bottom right. Every hand is face up.', ring: 'hand' },
    { text: 'Played cards go to your pile here, and new cards wait in the market at the top.', ring: [{ target: 'discards', for: 2.6 }, { target: 'market', at: 2.8 }] },
    { text: 'The goods, cheapest first, are timber, rice, iron, sake and silk.', ring: 'goodsMe' },
  ] },
  { id: 'builder', clip: { capture: 'main', from: fromMark('main', 'scene builder', 3000) }, lines: [
    { text: 'A Builder moves your travelers. Porters walk the roads, and boats sail the sea lanes.', ring: 'hand' },
    { text: 'You get as many steps as you have travelers out. Each road or lane holds just one traveler.', ring: 'board' },
    { text: 'Then build a house in a town next to where you stand. It costs coins and goods: timber, and the town\'s own good.', ring: 'board' },
    { text: 'The more houses a town already has, the more coins it costs.', ring: 'panelMe' },
  ] },
  { id: 'steward', clip: { capture: 'main', from: fromMark('main', 'scene steward', 5000) }, lines: [
    { text: 'A Steward makes goods. Pick a province whose seal is up. Every house there makes its good for its owner, and you take one more.', ring: 'board' },
    { text: 'Or take coins for every seal that is down, and turn them all back up.', ring: 'panelMe' },
    { text: 'The chief holds a special seal. With it, a Steward takes two goods instead of one, then the seal moves on.', ring: 'panelMe' },
  ] },
  { id: 'merchant', clip: { capture: 'rest', from: fromMark('rest', 'scene merchant', 600) }, lines: [
    { text: 'A Merchant gives you three coins, then lets you buy and sell up to two kinds of goods at the market\'s prices.', ring: 'panelMe' },
    { text: 'Timber is worth three coins, rice is worth four, and so on up to silk, at seven.', ring: 'goodsMe' },
  ] },
  { id: 'broker', clip: { capture: 'rest', from: fromMark('rest', 'scene broker', 1200) }, lines: [
    { text: 'A Broker buys up to two new cards from the market. Each costs its goods, plus the extra good under its slot.', ring: 'market' },
    { text: 'An Agent buys one card, without the extra.', ring: 'market' },
  ] },
  { id: 'magistrate', clip: { capture: 'rest', from: fromMark('rest', 'scene magistrate', 1800) }, lines: [
    { text: 'Played cards pile up. A Magistrate takes them all back into your hand, with a coin for each card past three.', ring: ['discards', 'hand'] },
    { text: 'Then you may hire one more traveler.', ring: 'board' },
    { text: 'A Settler hires travelers too, and an Envoy copies the top card of another player\'s pile. Your storehouse holds twelve things, and what doesn\'t fit is lost.', ring: 'panelMe' },
  ] },
  { id: 'ending', clip: { capture: 'rest', from: endingFrom() }, lines: [
    { text: 'The game ends when someone builds their fifteenth house, or buys the market\'s last card. They take seven bonus points, and everyone else gets one more turn.', ring: ['panelMe', 'market'] },
  ] },
  { id: 'results', clip: { capture: 'rest', from: fromMark('rest', 'scene results', 5000) }, lines: [
    { text: 'Then every card scores for its patron: coin, town, province, trade, road and craft. The most points wins!', ring: 'results' },
    { text: 'A tie goes to whoever has more coins.', ring: 'results' },
  ] },
  { id: 'tips', clip: { capture: 'rest', from: fromMark('rest', 'scene tips', 3000) }, lines: [
    { text: 'A few tips. Spread your houses over many provinces, and make many kinds of goods.', ring: 'board' },
    { text: 'Keep your travelers spread out, so a Builder can reach new towns quickly.', ring: 'board' },
    { text: 'And buy the cards whose patrons match what you\'re building.', ring: 'market' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to trade along the coasts. Have fun!' },
  ] },
];
