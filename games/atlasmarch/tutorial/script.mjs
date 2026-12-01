// Atlas March's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

export const meta = {
  game: 'atlasmarch',
  title: 'Atlas March',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#c9a45a',
  tagline: 'Raise armies, roll the dice and march across a map of the real world.',
};

const LOG = ['am.phase', 'am.round', 'am.turn', 'am.stage', 'am.decisions', 'am.cpu_moves', 'am.pending', 'am.took', 'am.ntargets',
  'am.regions', 'am.troops', 'am.cards', 'am.sets', 'am.last_kind', 'am.winner'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.31, at: [0.60, 4.52] },
  setup: { dur: 21.73, at: [0.60, 9.21, 16.59] },
  troops: { dur: 12.36, at: [0.60, 7.92] },
  attack: { dur: 14.11, at: [0.60, 7.16] },
  dice: { dur: 16.12, at: [0.60, 8.75] },
  occupy: { dur: 5.89, at: [0.60] },
  stop: { dur: 3.56, at: [0.60] },
  fortify: { dur: 11.51, at: [0.60, 3.55] },
  rival: { dur: 3.52, at: [0.60] },
  cards: { dur: 19.76, at: [0.60, 4.16, 12.39] },
  win: { dur: 6.20, at: [0.60] },
  tips: { dur: 10.65, at: [0.60, 5.82] },
};
const fr = (s) => Math.round(s * 60);

// The frames the build marked (out/tutorial/atlasmarch/main-built.json, the pool job of 2026-12-01): the clips start on
// them and the expect entries and shots follow them. (Cobalt is drawn to begin round one and takes half of Crimson's
// regions before her first turn; the video cuts from the setup to her turn.)
const M = { 'scene goal': 14, 'scene table': 753, 'scene setup': 1053, 'setup done': 2873, 'scene troops': 3029, 'scene attack': 3771, 'scene dice': 4618, 'scene occupy': 5585, 'scene stop': 5938, 'scene fortify': 6081, 'scene rival': 6649, 'scene tips': 6793, end: 9400 };

// The ending capture's marks (the pool job of 2026-12-01): a newer out/tutorial/atlasmarch/ending-built.json (a rebuild)
// takes their place.
const E_BUILT = { trade: 3906, over: 6016, end: 6316 };
function endingMark(name) {
  try {
    const m = JSON.parse(readFileSync(new URL('../../../out/tutorial/atlasmarch/ending-built.json', import.meta.url), 'utf8')).marks.find((x) => x.name === name);
    if (m) return m.frame;
  } catch { /* not built here */ }
  return E_BUILT[name];
}
const E = { trade: endingMark('trade'), over: endingMark('over'), end: endingMark('end') };
const KIND_TRADE = 4; // rules.h AM_MV_TRADE: am.pad_kinds counts a person's moves by kind

// the table's targets (tests/atlasmarch-moves.mjs): a step target's am.tkind is 20 + its part; a plaque's am.targ its job
const PH = { setup: 2, trade: 4, place: 5, attack: 6, occupy: 8, fortify: 10, over: 11 };
const STEP = { from: 22, to: 23 };
const BR = { stop: 5, end: 6, roll1: 13, roll2: 14, roll3: 15, blitz: 16 };
const BTN0 = 54;
const mine = (s) => s['am.turn'] === 0 && s['am.ntargets'] > 0 && s['am.help'] === 0 && s['am.winner'] < 0;
const lit = (s, kind) => s['am.tkind'].map((x, i) => (x === kind ? i : -1)).filter((i) => i >= 0);
const plaque = (s, role) => { for (let i = BTN0; i < s['am.tkind'].length; i++) if (s['am.tkind'][i] && s['am.targ'][i] === role) return i; return -1; };
const roll = (s) => [BR.roll3, BR.roll2, BR.roll1].map((r) => plaque(s, r)).find((i) => i >= 0) ?? -1;
/** the attack with the best odds: from the biggest lit army, into its weakest lit neighbour */
const bestFrom = (s) => lit(s, STEP.from).sort((a, b) => s['am.tr'][b] - s['am.tr'][a])[0] ?? -1;
const weakestTo = (s) => lit(s, STEP.to).sort((a, b) => s['am.tr'][a] - s['am.tr'][b])[0] ?? -1;

const WAYS = [['right'], ['down'], ['left'], ['up']];
/** walk the cursor with the d-pad to target i, the way nearest its direction on the screen first */
async function walkTo(play, i) {
  for (let n = 0; n < 40; n++) {
    const s = await play.state(), c = s['am.cursor'], px = s['am.tpx'];
    if (c === i) return;
    if (c < 0) { await play.tap('right', { after: 2, len: 3, settle: 5 }); continue; }
    const ang = Math.atan2(px[2 * i + 1] - px[2 * c + 1], px[2 * i] - px[2 * c]);
    const order = WAYS.map((w, j) => ({ w, d: Math.abs(((ang - (j * Math.PI) / 2 + 3 * Math.PI) % (2 * Math.PI)) - Math.PI) })).sort((p, q) => p.d - q.d);
    let moved = false;
    for (const { w, d } of order) {
      if (d > Math.PI / 2 + 0.01) break;
      await play.tap(w[0], { after: 2, len: 3, settle: 5 });
      if ((await play.state())['am.cursor'] !== c) { moved = true; break; }
    }
    if (!moved) throw new Error(`build: the cursor cannot walk from ${c} to ${i}`);
  }
  throw new Error(`build: the cursor never reached target ${i}`);
}
/** walk to a target, then confirm at a frame (or at once) */
async function choose(play, i, at) {
  if (i < 0) throw new Error('build: no such target lit');
  await walkTo(play, i);
  if (at) await play.tapAt(at, 'south');
  else await play.tap('south', { after: 2, len: 3, settle: 8 });
}
/** confirm what the cursor offers (the table's suggestion) */
const confirm = (play, at) => (at ? play.tapAt(at, 'south') : play.tap('south', { after: 2, len: 3, settle: 8 }));
/** one scene's steps: a step that cannot be reached marks MISSED and the build carries on */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String((e && e.message) || e).slice(0, 160)}`); }
}

export const captures = {
  // One person (Crimson) on one pad against a Normal computer player (Cobalt) and the gray neutral army, conquer the
  // world; the computer plays without pauses (ATLASMARCH_FAST: also no how-to-play card). The person waits on each
  // choice while the narration explains it and confirms at the line's moment: three starting troops (two of her own
  // and a neutral one), then the rest of the setup quickly; her first turn: troops set down, an attack (her biggest army
  // into its weakest neighbour, the most dice), rolled again until the region falls, troops moved in, stop, the card,
  // and the one move; then Cobalt's turn, then her second turn played on the table's suggestions.
  main: {
    app: 'atlasmarch',
    seed: 1,
    env: { ATLASMARCH_SEATS: 'p,c1', ATLASMARCH_SEED: '4', ATLASMARCH_FAST: '1', ATLASMARCH_ONCE: '1' },
    log: LOG,
    frames: 9600,
    pad: [[1690, 'south'], [1786, 'south'], [2144, 'south'], [2359, 'south'], [2372, 'south'], [2385, 'south'], [2398, 'south'], [2411, 'south'], [2424, 'south'], [2437, 'south'], [2450, 'south'], [2463, 'south'], [2482, 'south'], [2495, 'south'], [2508, 'south'], [2527, 'south'], [2540, 'south'], [2553, 'south'], [2572, 'south'], [2585, 'south'], [2598, 'south'], [2617, 'south'], [2630, 'south'], [2643, 'south'], [2662, 'south'], [2675, 'south'], [2688, 'south'], [2701, 'south'], [2714, 'south'], [2727, 'south'], [2746, 'south'], [2759, 'south'], [2772, 'south'], [2791, 'south'], [2804, 'south'], [2817, 'south'], [2836, 'south'], [2849, 'south'], [2862, 'south'], [3612, 'south'], [3720, 'south'], [4011, 'south'], [4131, 'south'], [4477, 'south'], [5205, 'right'], [5215, 'right'], [5225, 'right'], [5359, 'south'], [5777, 'south'], [5940, 'down'], [5950, 'down'], [6070, 'south'], [6438, 'south'], [6534, 'south'], [6630, 'south'], [6795, 'south'], [6828, 'south'], [6861, 'south'], [6894, 'south'], [6927, 'south'], [6960, 'south'], [6993, 'south'], [7026, 'south'], [7059, 'south'], [7092, 'south'], [7125, 'south'], [7158, 'down'], [7168, 'south'], [7201, 'south'], [7234, 'south'], [7267, 'south'], [7340, 'south'], [7373, 'south'], [7406, 'down'], [7416, 'south'], [7449, 'south'], [7482, 'south'], [7515, 'south']],
    expect: [
      { frame: M['scene goal'] + 20, state: { 'am.phase': PH.setup, 'am.turn': 0 }, why: 'the setup: Crimson to set a starting troop' },
      { frame: M['scene troops'], state: { 'am.phase': (p) => p === PH.place || p === PH.trade, 'am.turn': 0 }, why: 'the setup is done; Crimson\'s first turn' },
      { frame: M['scene attack'] + 30, state: { 'am.phase': PH.attack, 'am.pending': 0 }, why: 'her troops are all set down' },
      { frame: M['scene occupy'] + 10, state: { 'am.phase': PH.occupy }, why: 'she took a region' },
      { frame: M['scene fortify'] + 10, state: { 'am.phase': PH.fortify, 'am.cards': (c) => c[0] === 1 }, why: 'she stopped and drew a card' },
      { frame: M['scene rival'] + 30, state: { 'am.turn': 1 }, why: 'Cobalt\'s turn' },
      { frame: 9600, state: { 'am.round': (r) => r >= 1 }, why: 'play goes on into the next round' },
    ],
    shots: [...new Set([M['scene goal'] + 60, M['scene table'] + 60, M['scene setup'] + fr(T.setup.at[1] + 3), M['setup done'],
      M['scene troops'] + fr(T.troops.at[1] + 2.5), M['scene troops'] + fr(T.troops.at[1] + 5), M['scene attack'] + fr(T.attack.at[0] + 5),
      M['scene attack'] + fr(T.attack.at[1] + 4), M['scene dice'] + 60, M['scene dice'] + fr(T.dice.at[1] + 4), M['scene occupy'] + 30,
      M['scene stop'] + 90, M['scene fortify'] + 60, M['scene fortify'] + fr(T.fortify.at[1] + 5), M['scene rival'] + 120,
      M['scene tips'] + 60, M['scene tips'] + 600].filter((f) => f > 0 && f <= 9600))].sort((a, b) => a - b),
    async build(play) {
      // the setup opens: Crimson's first starting troop waits on the goal and the table
      let G = 0;
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => mine(x) && x['am.phase'] === PH.setup, { every: 2, what: 'the setup' });
        G = s['cw.frame'];
        await play.mark('scene goal');
        await play.until(G + fr(T.goal.dur));
        await play.mark('scene table');
        await play.until(G + fr(T.goal.dur) + 300); // the table's clip holds on its frame
      });
      // three troops set down on the lines (two of hers, one neutral), then the rest of the setup quickly
      await step(play, 'setup', async () => {
        const S = await play.now();
        await play.mark('scene setup');
        for (const t of [T.setup.at[1] + 1.4, T.setup.at[1] + 3.0, T.setup.at[2] + 1.6]) {
          await play.waitFor((x) => mine(x) && x['am.phase'] === PH.setup, { every: 2, limit: 900, what: 'a setup choice' });
          await confirm(play, S + fr(t));
        }
        await play.until(S + fr(T.setup.dur));
        for (let n = 0; n < 400; n++) {
          const s = await play.waitFor((x) => mine(x) || x['am.phase'] > PH.setup, { every: 3, limit: 3000, what: 'the setup going on' });
          if (s['am.phase'] > PH.setup) break;
          await confirm(play);
        }
        await play.mark('setup done');
      });
      // her first turn: troops set down
      await step(play, 'troops', async () => {
        const s = await play.waitFor((x) => mine(x) && (x['am.phase'] === PH.place || x['am.phase'] === PH.trade), { every: 3, limit: 3000, what: 'Crimson\'s first turn' });
        const P = s['cw.frame'];
        await play.mark('scene troops');
        await confirm(play, P + fr(T.troops.at[1] + 1.8));
        await play.wait(10);
        await confirm(play, P + fr(T.troops.at[1] + 3.6));
        await play.until(P + fr(T.troops.dur));
        for (let n = 0; n < 30; n++) {
          const x = await play.waitFor((y) => mine(y), { every: 3, limit: 600, what: 'the troops set down' });
          if (x['am.phase'] !== PH.place && x['am.phase'] !== PH.trade) break;
          await confirm(play);
        }
      });
      // the attack: from her biggest army into its weakest neighbour, the most dice
      let A = 0;
      await step(play, 'attack', async () => {
        const s = await play.waitFor((x) => mine(x) && x['am.phase'] === PH.attack, { every: 3, limit: 600, what: 'the attack' });
        A = s['cw.frame'];
        await play.mark('scene attack');
        await play.until(A + fr(T.attack.at[0] + 2.0));
        await choose(play, bestFrom(await play.state()), A + fr(T.attack.at[0] + 3.4));
        await play.wait(8);
        await choose(play, weakestTo(await play.state()), A + fr(T.attack.at[0] + 5.4));
        await play.wait(8);
        await play.until(A + fr(T.attack.at[1] + 2.2));
        await choose(play, roll(await play.state()), A + fr(T.attack.at[1] + 4.6));
      });
      // the dice; then roll till it falls (or the attack goes on with another army until a region falls)
      await step(play, 'dice', async () => {
        const D = A + fr(T.attack.dur);
        await play.until(D);
        await play.mark('scene dice');
        await play.until(D + fr(T.dice.at[1] + 1.0));
        for (let n = 0; n < 16; n++) {
          const s = await play.waitFor((x) => mine(x), { every: 3, limit: 600, what: 'the battle' });
          if (s['am.phase'] === PH.occupy) break;
          if (s['am.phase'] !== PH.attack) throw new Error(`build: the attack ended without a region taken (phase ${s['am.phase']})`);
          const st = s['am.stage'];
          if (st === 2) await choose(play, plaque(s, BR.blitz) >= 0 ? plaque(s, BR.blitz) : roll(s), n === 0 ? D + fr(T.dice.at[1] + 3.6) : 0);
          else if (st === 1) await choose(play, weakestTo(s));
          else await choose(play, bestFrom(s));
          await play.wait(30);
        }
      });
      // troops moved in, then stop
      await step(play, 'occupy', async () => {
        const s = await play.waitFor((x) => mine(x) && x['am.phase'] === PH.occupy, { every: 3, limit: 900, what: 'a region taken' });
        const O = Math.max(s['cw.frame'], A + fr(T.attack.dur + T.dice.dur));
        await play.until(O);
        await play.mark('scene occupy');
        await confirm(play, O + fr(T.occupy.at[0] + 2.6));
        await play.until(O + fr(T.occupy.dur));
        await play.mark('scene stop');
        const x = await play.waitFor((y) => mine(y) && y['am.phase'] === PH.attack, { every: 3, limit: 600, what: 'the attack phase again' });
        let st = x;
        for (let n = 0; n < 3 && st['am.stage'] > 0; n++) { await play.tap('east', { after: 2, len: 3, settle: 8 }); st = await play.state(); }
        await choose(play, plaque(await play.state(), BR.stop), O + fr(T.occupy.dur + T.stop.at[0] + 1.6));
      });
      // the card drawn, and the one move (or the end of the turn): the table's suggestion
      await step(play, 'fortify', async () => {
        const s = await play.waitFor((x) => mine(x) && x['am.phase'] === PH.fortify, { every: 3, limit: 900, what: 'the move at the end' });
        const F = s['cw.frame'];
        await play.mark('scene fortify');
        for (const t of [T.fortify.at[1] + 2.4, T.fortify.at[1] + 4.0, T.fortify.at[1] + 5.6]) {
          const x = await play.state();
          if (!(mine(x) && x['am.phase'] === PH.fortify)) break;
          await confirm(play, F + fr(t));
          await play.wait(8);
        }
        const y = await play.state();
        if (mine(y) && y['am.phase'] === PH.fortify) await choose(play, plaque(y, BR.end));
      });
      // Cobalt's turn, then Crimson's second turn on the table's suggestions (a few attacks, then stop)
      await step(play, 'rival', async () => {
        await play.waitFor((x) => x['am.turn'] === 1, { every: 3, limit: 600, what: 'Cobalt\'s turn' });
        await play.mark('scene rival');
      });
      await step(play, 'tips', async () => {
        await play.waitFor((x) => mine(x), { every: 4, limit: 3000, what: 'Crimson\'s second turn' });
        await play.mark('scene tips');
        let attacks = 0;
        while ((await play.now()) < 9300) {
          const s = await play.waitFor((x) => mine(x) || (x['cw.frame'] >= 9300), { every: 4, limit: 3000, what: 'a choice' });
          if (s['cw.frame'] >= 9300) break;
          if (s['am.phase'] === PH.attack && s['am.stage'] === 0 && (attacks >= 5 || !lit(s, STEP.from).length)) await choose(play, plaque(s, BR.stop));
          else { if (s['am.phase'] === PH.attack) attacks++; await confirm(play); }
          await play.wait(20);
        }
      });
      await play.until(Math.max(await play.now(), 9400));
      await play.mark('end');
    },
  },
  // The war to its end, with an Easy computer player (Cobalt) and no pauses (ATLASMARCH_FAST). Crimson plays the
  // table's suggestion at every choice, except that she attacks only from an army two or more troops bigger than the
  // one it attacks, and rolls till it falls; else she stops. A headless run of the cart's own match (the deal and dice
  // seed, Cobalt's search as the cart makes it) with that player finds seed 26: Crimson trades a set of cards on her
  // fifth turn and wins the war on her sixth. Her trade is paced to the cards scene's lines. Marks: the trade, the end.
  ending: {
    app: 'atlasmarch',
    seed: 1,
    env: { ATLASMARCH_SEATS: 'p,c0', ATLASMARCH_SEED: '26', ATLASMARCH_FAST: '1', ATLASMARCH_ONCE: '1' },
    log: LOG,
    frames: Math.min(20000, E.end + 60),
    pad: [[6, 'south'], [19, 'south'], [32, 'south'], [45, 'south'], [58, 'south'], [71, 'south'], [84, 'south'], [97, 'south'], [110, 'south'], [123, 'south'], [136, 'south'], [149, 'south'], [162, 'south'], [175, 'south'], [188, 'south'], [201, 'south'], [214, 'south'], [227, 'south'], [240, 'south'], [253, 'south'], [266, 'south'], [279, 'south'], [292, 'south'], [305, 'south'], [318, 'south'], [331, 'south'], [344, 'south'], [357, 'south'], [370, 'south'], [383, 'south'], [396, 'south'], [409, 'south'], [422, 'south'], [435, 'south'], [448, 'south'], [461, 'south'], [474, 'south'], [487, 'south'], [500, 'south'], [513, 'south'], [526, 'south'], [539, 'south'], [552, 'south'], [565, 'right'], [575, 'right'], [585, 'right'], [595, 'south'], [608, 'south'], [621, 'south'], [634, 'south'], [647, 'right'], [657, 'right'], [667, 'right'], [677, 'south'], [690, 'south'], [703, 'south'], [716, 'south'], [729, 'right'], [739, 'right'], [749, 'right'], [759, 'south'], [772, 'south'], [785, 'south'], [798, 'south'], [811, 'right'], [821, 'right'], [831, 'right'], [841, 'south'], [854, 'south'], [867, 'south'], [880, 'east'], [893, 'down'], [903, 'south'], [916, 'south'], [929, 'south'], [942, 'south'], [1174, 'south'], [1187, 'south'], [1200, 'south'], [1213, 'south'], [1226, 'right'], [1236, 'right'], [1246, 'right'], [1256, 'south'], [1269, 'south'], [1282, 'south'], [1295, 'south'], [1308, 'right'], [1318, 'right'], [1328, 'right'], [1338, 'south'], [1351, 'south'], [1364, 'south'], [1377, 'south'], [1390, 'right'], [1400, 'right'], [1410, 'right'], [1420, 'south'], [1433, 'south'], [1446, 'south'], [1459, 'south'], [1472, 'right'], [1482, 'right'], [1492, 'right'], [1502, 'south'], [1515, 'south'], [1528, 'south'], [1541, 'south'], [1554, 'right'], [1564, 'right'], [1574, 'right'], [1584, 'south'], [1597, 'south'], [1610, 'south'], [1623, 'south'], [1636, 'right'], [1646, 'right'], [1656, 'right'], [1666, 'south'], [1679, 'south'], [1692, 'south'], [1705, 'south'], [1718, 'right'], [1728, 'right'], [1738, 'right'], [1748, 'south'], [1761, 'south'], [1774, 'south'], [1787, 'south'], [1800, 'right'], [1810, 'right'], [1820, 'right'], [1830, 'south'], [1843, 'south'], [1856, 'south'], [1869, 'south'], [1882, 'right'], [1892, 'right'], [1902, 'right'], [1912, 'south'], [1925, 'south'], [1938, 'south'], [1951, 'south'], [1964, 'right'], [1974, 'right'], [1984, 'right'], [1994, 'south'], [2007, 'south'], [2020, 'south'], [2033, 'south'], [2046, 'right'], [2056, 'right'], [2066, 'right'], [2076, 'south'], [2089, 'south'], [2102, 'south'], [2115, 'east'], [2128, 'down'], [2138, 'down'], [2148, 'south'], [2161, 'south'], [2174, 'south'], [2187, 'south'], [2326, 'south'], [2339, 'south'], [2352, 'south'], [2365, 'south'], [2378, 'right'], [2388, 'right'], [2398, 'right'], [2408, 'south'], [2421, 'south'], [2434, 'south'], [2447, 'south'], [2460, 'right'], [2470, 'right'], [2480, 'right'], [2490, 'south'], [2503, 'south'], [2516, 'south'], [2529, 'south'], [2542, 'right'], [2552, 'right'], [2562, 'right'], [2572, 'south'], [2585, 'south'], [2598, 'south'], [2611, 'south'], [2624, 'right'], [2634, 'right'], [2644, 'right'], [2654, 'south'], [2667, 'south'], [2680, 'south'], [2693, 'south'], [2706, 'right'], [2716, 'right'], [2726, 'right'], [2736, 'south'], [2749, 'south'], [2762, 'south'], [2775, 'south'], [2788, 'right'], [2798, 'right'], [2808, 'right'], [2818, 'south'], [2831, 'south'], [2844, 'south'], [2857, 'south'], [2870, 'right'], [2880, 'right'], [2890, 'right'], [2900, 'south'], [2913, 'south'], [2926, 'south'], [2939, 'east'], [2952, 'down'], [2962, 'south'], [2975, 'south'], [2988, 'south'], [3001, 'south'], [3038, 'south'], [3051, 'south'], [3064, 'south'], [3077, 'south'], [3090, 'right'], [3100, 'right'], [3110, 'right'], [3120, 'south'], [3133, 'south'], [3146, 'south'], [3159, 'south'], [3172, 'right'], [3182, 'right'], [3192, 'right'], [3202, 'south'], [3215, 'south'], [3228, 'south'], [3241, 'south'], [3254, 'right'], [3264, 'right'], [3274, 'right'], [3284, 'south'], [3297, 'south'], [3310, 'south'], [3323, 'south'], [3336, 'right'], [3346, 'right'], [3356, 'right'], [3366, 'south'], [3379, 'south'], [3392, 'south'], [3405, 'south'], [3418, 'right'], [3428, 'right'], [3438, 'right'], [3448, 'south'], [3461, 'south'], [3474, 'south'], [3487, 'south'], [3500, 'right'], [3510, 'right'], [3520, 'right'], [3530, 'south'], [3543, 'south'], [3556, 'south'], [3569, 'south'], [3582, 'right'], [3592, 'right'], [3602, 'right'], [3612, 'south'], [3625, 'south'], [3638, 'south'], [3651, 'south'], [3664, 'right'], [3674, 'right'], [3684, 'right'], [3694, 'south'], [3707, 'south'], [3720, 'south'], [3733, 'south'], [3746, 'right'], [3756, 'right'], [3766, 'right'], [3776, 'south'], [3789, 'south'], [3802, 'south'], [3815, 'south'], [3828, 'south'], [3841, 'south'], [4228, 'south'], [4300, 'south'], [4372, 'south'], [4468, 'south'], [4793, 'south'], [4812, 'south'], [4825, 'south'], [4838, 'south'], [4851, 'south'], [4864, 'right'], [4874, 'right'], [4884, 'right'], [4894, 'south'], [4907, 'south'], [4920, 'south'], [4933, 'south'], [4946, 'right'], [4956, 'right'], [4966, 'right'], [4976, 'south'], [4989, 'south'], [5002, 'south'], [5015, 'south'], [5028, 'right'], [5038, 'right'], [5048, 'right'], [5058, 'south'], [5071, 'south'], [5084, 'south'], [5097, 'south'], [5110, 'right'], [5120, 'right'], [5130, 'right'], [5140, 'south'], [5153, 'south'], [5166, 'south'], [5179, 'south'], [5192, 'right'], [5202, 'right'], [5212, 'right'], [5222, 'south'], [5235, 'south'], [5248, 'south'], [5261, 'south'], [5274, 'south'], [5287, 'south'], [5336, 'south'], [5349, 'south'], [5362, 'south'], [5375, 'south'], [5388, 'right'], [5398, 'right'], [5408, 'right'], [5418, 'south'], [5431, 'south'], [5444, 'south'], [5457, 'south'], [5470, 'right'], [5480, 'right'], [5490, 'right'], [5500, 'south'], [5513, 'south'], [5526, 'south'], [5539, 'south'], [5552, 'right'], [5562, 'right'], [5572, 'right'], [5582, 'south'], [5595, 'south'], [5608, 'south'], [5621, 'south'], [5634, 'right'], [5644, 'right'], [5654, 'right'], [5664, 'south'], [5677, 'south'], [5690, 'south'], [5703, 'south'], [5716, 'right'], [5726, 'right'], [5736, 'right'], [5746, 'south'], [5759, 'south'], [5772, 'south'], [5785, 'south'], [5798, 'right'], [5808, 'right'], [5818, 'right'], [5828, 'south'], [5841, 'south'], [5854, 'south'], [5867, 'south'], [5880, 'right'], [5890, 'right'], [5900, 'right'], [5910, 'south'], [5923, 'south'], [5936, 'south'], [5949, 'south'], [5962, 'right'], [5972, 'right'], [5982, 'right'], [5992, 'south'], [6005, 'south']],
    expect: [
      { frame: E.trade + fr(T.cards.at[2] + 4), state: { 'am.pad_kinds': (v) => v[KIND_TRADE] >= 1 }, why: 'Crimson traded a set of cards from the pad' },
      { frame: E.over + 30, state: { 'am.phase': PH.over, 'am.winner': 0 }, why: 'Crimson won the war' },
    ],
    shots: [...new Set([E.trade + fr(1), E.trade + fr(T.cards.at[1] + 2.6), E.trade + fr(T.cards.at[1] + 6), E.trade + fr(T.cards.at[2] + 3.5),
      E.over - fr(2.5), E.over - 30, E.over + 60, E.over + 240].filter((f) => f > 0 && f <= E.end + 60))].sort((a, b) => a - b),
    async build(play) {
      let attacks = 0, from = -1, traded = false, stop = false, last = '', same = 0;
      // (every field reads 0 until the match is dealt: wait for the setup before reading the winner)
      await play.waitFor((x) => mine(x) && x['am.phase'] === PH.setup, { every: 2, limit: 2000, what: 'the setup' });
      await step(play, 'game', async () => {
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || x['am.phase'] === PH.over, { every: 3, limit: 6000, what: 'a choice' });
          if (s['am.phase'] === PH.over) return;
          if (s['cw.frame'] > 19000) throw new Error('build: the war is still on at frame 19000');
          const ph = s['am.phase'], st = s['am.stage'];
          const key = `${s['am.decisions']}:${s['am.steps']}:${ph}:${st}`;
          same = key === last ? same + 1 : 0;
          last = key;
          if (same > 4) throw new Error(`build: nothing moves at ${key}`);
          if (ph !== PH.attack) stop = false;
          if (ph === PH.place || ph === PH.trade) attacks = 0;
          if (ph === PH.trade && !traded) {
            // the set picked card by card on the cards scene's second line, the trade at its end, a bonus region after
            traded = true;
            const F = s['cw.frame'];
            await play.mark('trade');
            for (const t of [T.cards.at[1] + 1.2, T.cards.at[1] + 2.4, T.cards.at[1] + 3.6, T.cards.at[1] + 5.2, T.cards.at[2] + 2.4]) {
              const x = await play.state();
              if (!(mine(x) && x['am.phase'] === PH.trade)) break;
              await confirm(play, F + fr(t));
              await play.wait(6);
            }
            continue;
          }
          if (ph === PH.attack && st === 0) {
            const c = s['am.cursor'];
            if (!stop && attacks < 20 && c >= 0 && s['am.tkind'][c] === STEP.from) { from = s['am.targ'][c]; await confirm(play); }
            else await choose(play, plaque(s, BR.stop));
          } else if (ph === PH.attack && st === 1) {
            const c = s['am.cursor'], to = c >= 0 ? s['am.targ'][c] : -1;
            if (c >= 0 && s['am.tkind'][c] === STEP.to && s['am.tr'][from] - s['am.tr'][to] >= 2) await confirm(play);
            else { stop = true; await play.tap('east', { after: 2, len: 3, settle: 8 }); }
          } else if (ph === PH.attack && st === 2) {
            attacks++;
            await choose(play, plaque(s, BR.blitz));
          } else await confirm(play);
        }
      });
      const s = await play.state();
      if (s['am.phase'] === PH.over && s['am.winner'] === 0) await play.mark('over');
      else await play.mark(`MISSED over: winner ${s['am.winner']}`);
      await play.until((await play.now()) + 300);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera stays on the whole map, and the HUD sits on fixed parts of the
// canvas (hud.c panel_rect for two players, the band at the foot). Measured from the game's own screenshots (three
// players there): re-measure before the final recording.
export const targets = {
  map: { box: [80, 150, 1770, 760] },
  crimsonPanel: { box: [22, 8, 932, 152] },
  cobaltPanel: { box: [966, 8, 932, 152] },
  crimsonIncome: { box: [760, 56, 192, 52] },
  crimsonCards: { box: [36, 100, 340, 54] },
  hand: { box: [100, 660, 240, 120] },          // the hand of the player to move, in the Pacific west of South America
  plaques: { box: [760, 846, 820, 58] },
  dice: { box: [700, 730, 320, 140] },
  lanes: { box: [500, 220, 390, 150] },         // dashed sea lanes over the North Atlantic
  northAmerica: { box: [174, 498, 232, 46] },
  asia: { box: [1600, 430, 114, 48] },
  continents: { box: [170, 380, 1640, 380] },
  phaseLine: { box: [250, 956, 884, 46] },
  event: { box: [1340, 990, 560, 62] },
  round: { box: [1640, 956, 272, 44] },
};

const from = (name, back = 0) => Math.max(1, M[name] - back);

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Atlas March.' },
    { text: 'Raise armies, roll the dice, and march across a map of the real world.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: from('scene goal') }, lines: [
    { text: 'The goal is to conquer the world: put every rival out of the game.', ring: 'map' },
    { text: 'With three or four players, you can play capitals instead, the shorter game: hold your own capital and take every rival\'s.' },
  ] },
  { id: 'table', clip: { capture: 'main', from: from('scene table'), to: M['scene table'] + 240 }, lines: [
    { text: 'The map has forty two regions across six continents. The number on each army is how many troops stand there.',
      ring: [{ target: 'map', for: 3.0 }, { target: 'continents', at: 3.2 }] },
    { text: 'Here you play Crimson, against a computer player, Cobalt.', ring: [{ target: 'crimsonPanel', for: 2.0 }, { target: 'cobaltPanel', at: 2.2 }] },
    { text: 'Each panel shows regions, troops, the new troops each turn, and the cards held. Every hand is face up.', ring: 'crimsonPanel', caption: 'bottom-right' },
    { text: 'Regions touch along their borders, and the dashed lines join regions across the sea.', ring: 'lanes' },
    { text: 'The line at the bottom always says what to do next.', ring: 'phaseLine', caption: 'top' },
  ] },
  { id: 'setup', clip: { capture: 'main', from: from('scene setup') }, lines: [
    { text: 'First, the regions are dealt out at random. With two players, a neutral army holds a third of them. It never attacks and never grows.', ring: 'map' },
    { text: 'Then everyone sets starting troops down, one at a time. The cursor starts on a good spot, so you can just confirm.', ring: 'phaseLine', caption: 'top' },
    { text: 'Each round, you also set one neutral troop, where it gets in your rival\'s way.', ring: 'phaseLine', caption: 'top' },
  ] },
  { id: 'troops', clip: { capture: 'main', from: from('scene troops') }, lines: [
    { text: 'Each turn starts with new troops: a third of your regions, at least three, plus a bonus for each continent you hold whole.',
      ring: [{ target: 'crimsonIncome', for: 4.0 }, { target: 'northAmerica', at: 4.4 }, { target: 'asia', at: 4.4 }] },
    { text: 'Pick one of your lit regions, then how many troops to set down there.', ring: { target: 'plaques', at: 2.4 }, caption: 'top' },
  ] },
  { id: 'attack', clip: { capture: 'main', from: from('scene attack') }, lines: [
    { text: 'Now attack. Pick one of your regions with two or more troops. Next, pick a rival\'s region beside it.', ring: 'map' },
    { text: 'Roll up to three dice, always fewer than your troops there. The defender rolls two, or one with a lone troop.', ring: 'plaques', caption: 'top' },
  ] },
  { id: 'dice', clip: { capture: 'main', from: from('scene dice') }, lines: [
    { text: 'Highest die against highest, then next against next. The lower die loses a troop each time, and the defender wins ties.', ring: 'dice' },
    { text: 'Roll again, or pick till it falls, and the dice keep rolling until you take the region or run out of attackers.', ring: 'plaques', caption: 'top' },
  ] },
  { id: 'occupy', clip: { capture: 'main', from: from('scene occupy') }, lines: [
    { text: 'You took it! Now move troops in: at least as many as the dice you just rolled.', ring: 'plaques', caption: 'top' },
  ] },
  { id: 'stop', clip: { capture: 'main', from: from('scene stop') }, lines: [
    { text: 'Attack as often as you like, then stop.', ring: 'plaques', caption: 'top' },
  ] },
  { id: 'fortify', clip: { capture: 'main', from: from('scene fortify') }, lines: [
    { text: 'You took a region this turn, so you draw a card.', ring: 'hand' },
    { text: 'Last, one move: troops from one region to another of yours, joined through your own regions. Or just end the turn.', ring: 'map' },
  ] },
  { id: 'rival', clip: { capture: 'main', from: from('scene rival') }, lines: [
    { text: 'Then your rival takes a turn the same way.', ring: 'cobaltPanel' },
  ] },
  { id: 'cards', clip: { capture: 'ending', from: Math.max(1, E.trade - 20) }, lines: [
    { text: 'Cards show one of three pictures, and two of them are wild.', ring: 'crimsonCards' },
    { text: 'Trade a set of three, all one picture, one of each, or two and a wild, for more troops: four, then six, eight, ten, and climbing.', ring: 'crimsonCards' },
    { text: 'Hold five cards, and you must trade. A traded card showing a region you hold puts two extra troops there.' },
  ] },
  { id: 'win', clip: { capture: 'ending', from: Math.max(1, E.over - fr(2.5)) }, lines: [
    { text: 'Take your rival\'s last region, and you win. The last army standing wins the war.', ring: 'map' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: from('scene tips', -120) }, lines: [
    { text: 'A few tips. Hold whole continents for their bonus, and guard the borders they share.', ring: 'continents' },
    { text: 'Attack with big armies against small ones, and don\'t spread your troops too thin.', ring: 'map' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to march. Have fun!' },
  ] },
];
