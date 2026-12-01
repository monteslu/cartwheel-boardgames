// Atlas March's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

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
  tips: { dur: 10.65, at: [0.60, 5.82] },
};
const fr = (s) => Math.round(s * 60);

// The frames the build marked (out/tutorial/atlasmarch/main-built.json, the pool job of 2026-12-01): the clips start on
// them and the expect entries and shots follow them. (Cobalt is drawn to begin round one and takes half of Crimson's
// regions before her first turn; the video cuts from the setup to her turn.)
const M = { 'scene goal': 14, 'scene table': 753, 'scene setup': 1053, 'setup done': 2873, 'scene troops': 3029, 'scene attack': 3771, 'scene dice': 4618, 'scene occupy': 5585, 'scene stop': 5938, 'scene fortify': 6081, 'scene rival': 6649, 'scene tips': 6793, end: 9400 };

// the table's targets (tests/atlasmarch-moves.mjs): a step target's am.tkind is 20 + its part; a plaque's am.targ its job
const PH = { setup: 2, trade: 4, place: 5, attack: 6, occupy: 8, fortify: 10 };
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
  hand: { box: [100, 660, 440, 200] },          // the hand of the player to move, in the South Pacific
  plaques: { box: [690, 842, 980, 64] },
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
    { text: 'Pick one of your lit regions, then how many troops to set down there.', ring: { target: 'plaques', at: 2.4 } },
  ] },
  { id: 'attack', clip: { capture: 'main', from: from('scene attack') }, lines: [
    { text: 'Now attack. Pick one of your regions with two or more troops. Next, pick a rival\'s region beside it.', ring: 'map' },
    { text: 'Roll up to three dice, always fewer than your troops there. The defender rolls two, or one with a lone troop.', ring: 'plaques' },
  ] },
  { id: 'dice', clip: { capture: 'main', from: from('scene dice') }, lines: [
    { text: 'Highest die against highest, then next against next. The lower die loses a troop each time, and the defender wins ties.', ring: 'dice' },
    { text: 'Roll again, or pick till it falls, and the dice keep rolling until you take the region or run out of attackers.', ring: 'plaques' },
  ] },
  { id: 'occupy', clip: { capture: 'main', from: from('scene occupy') }, lines: [
    { text: 'You took it! Now move troops in: at least as many as the dice you just rolled.', ring: 'plaques' },
  ] },
  { id: 'stop', clip: { capture: 'main', from: from('scene stop') }, lines: [
    { text: 'Attack as often as you like, then stop.', ring: 'plaques' },
  ] },
  { id: 'fortify', clip: { capture: 'main', from: from('scene fortify') }, lines: [
    { text: 'You took a region this turn, so you draw a card.', ring: 'hand' },
    { text: 'Last, one move: troops from one region to another of yours, joined through your own regions. Or just end the turn.', ring: 'map' },
  ] },
  { id: 'rival', clip: { capture: 'main', from: from('scene rival') }, lines: [
    { text: 'Then your rival takes a turn the same way.', ring: 'cobaltPanel' },
  ] },
  { id: 'cards', clip: { capture: 'main', from: from('scene rival', -240), to: M['scene rival'] + 420 }, lines: [
    { text: 'Cards show one of three pictures, and two of them are wild.', ring: 'crimsonCards' },
    { text: 'Trade a set of three, all one picture, one of each, or two and a wild, for more troops: four, then six, eight, ten, and climbing.', ring: 'crimsonCards' },
    { text: 'Hold five cards, and you must trade. A traded card showing a region you hold puts two extra troops there.' },
    { text: 'Put a player out of the game, and you take all their cards.' },
  ] },
  { id: 'win', clip: { capture: 'main', from: from('scene tips') , to: M['scene tips'] + 120 }, lines: [
    { text: 'The last army standing wins. And a war still on after one hundred rounds goes to the player with the most regions.', ring: { target: 'round', at: 2.4 } },
  ] },
  { id: 'tips', clip: { capture: 'main', from: from('scene tips', -120) }, lines: [
    { text: 'A few tips. Hold whole continents for their bonus, and guard the borders they share.', ring: 'continents' },
    { text: 'Attack with big armies against small ones, and don\'t spread your troops too thin.', ring: 'map' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to march. Have fun!' },
  ] },
];
