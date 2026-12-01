// First Hearth's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'firsthearth',
  title: 'First Hearth',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e0a45a',
  tagline: 'Hunt, gather, grow and build: lead a village at the dawn of time.',
};

const P = 'firsthearth.';
const LOG = ['round', 'phase', 'turn', 'decisions', 'cpu_moves', 'mode', 'targets', 'cursor', 'help', 'score', 'over', 'winner'].map((k) => P + k);
// the places on the board (rules.h TR_S_*): the gathering places, the village places, the four card spots, the building piles
const SITE = { hunt: 0, forest: 1, clay: 2, quarry: 3, river: 4, hearth: 5, garden: 6, tools: 7, card0: 8, card1: 9, card2: 10, card3: 11, build0: 12, build1: 13 };
// the phases (rules.h TR_PH_*)
const PH = { place: 1, resolve: 2, feed: 3, over: 4 };
const mineNow = (s) => s[P + 'turn'] === 0 && !s[P + 'help'] && !s[P + 'over'] && s[P + 'targets'] > 0;
const personMoves = (s) => s[P + 'decisions'] - s[P + 'cpu_moves'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.71, at: [0.6, 6.85] },
  table: { dur: 26.57, at: [0.6, 9.11, 14.18, 19.83] },
  send: { dur: 19.55, at: [0.6, 7.59, 11.21, 16.72] },
  cpu: { dur: 4.66, at: [0.6] },
  village: { dur: 23.48, at: [0.6, 4.83, 11.77, 18.5] },
  card: { dur: 8.4, at: [0.6, 5.16] },
};
const fr = (s) => Math.round(s * 60);
// where each scene of the main capture starts (cart frames after the how-to-play card opens, G): each starts where the
// one before it ends, so the clips run on without a jump
const G0 = 6; // the card opens a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'send', 'cpu', 'village', 'card'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
  AT.rest = f;
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

const points = (s) => Array.from({ length: s[P + 'targets'] }, (_, i) => [s[P + 'target_px'][2 * i], s[P + 'target_px'][2 * i + 1]]);
/** walk the cursor with the d-pad to a target, one press at a time, toward it on the picture */
async function walkTo(play, target) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 30; n++) {
    const cur = s[P + 'cursor'];
    if (cur === target) return;
    const t = points(s), dx = t[target][0] - t[cur][0], dy = t[target][1] - t[cur][1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[0];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 7 });
    s = await play.state();
  }
  throw new Error(`the cursor never reached target ${target} (at ${s[P + 'cursor']})`);
}
/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/** the person's turn: the seat to move is the person's, and the table has finished showing what came before (it shows
 *  no busy flag, so: the last decision at least `quiet` frames back) */
async function myTurn(play, what, since) {
  const s = await play.waitFor((x) => mineNow(x) && x[P + 'decisions'] > since.decisions, { every: 2, limit: 4000, what });
  if (s['cw.frame'] < since.frame + 60) await play.until(since.frame + 60);
  return play.state();
}
/** confirm at frame `f`; a press the table did not take yet (still showing a step) is pressed again a little later */
async function confirm(play, f, changed) {
  await play.tapAt(f, 'south');
  for (let n = 0; n < 12; n++) {
    await play.wait(4);
    if (changed(await play.state())) return;
    await play.tap('south', { after: 16, settle: 2 });
  }
  throw new Error(`a confirm at ${f} was never taken`);
}
/** the target on a place: the nearest to where that place's target stood at the first choice (all places open then) */
function siteTarget(s, sitePx, site) {
  let best = -1, bd = 1e9;
  points(s).forEach((p, i) => { const d = Math.hypot(p[0] - sitePx[site][0], p[1] - sitePx[site][1]); if (d < bd) bd = d, best = i; });
  return bd <= 6 ? best : -1;
}

export const captures = {
  // A person (Ochre) on one pad against a Normal computer (River), round 1 and the start of round 2. The how-to-play card
  // is open as the match begins and the person closes it after the goal. Then, each choice waited on while the
  // narration explains it: two kin to the forest (the count chips stepped from three to two), two kin to the hearth
  // (else the garden or the tool bench, when the computer took the hearth), the last kin to the cheapest lore card (else
  // the next open card, a building, or the hunting grounds). Home again, the person takes the card; the rest of the
  // round plays out (the computer's kin, the feeding) and round 2 begins.
  main: {
    app: 'firsthearth',
    seed: 1,
    env: { FIRSTHEARTH_SEATS: 'p,c1', FIRSTHEARTH_SEED: '4' },
    log: LOG,
    frames: 9000,
    pad: [[735, 'south'], [2846, 'left'], [2858, 'left'], [2870, 'left'], [3056, 'south'], [3190, 'left'], [3470, 'south'], [3874, 'left'], [3886, 'left'], [3898, 'down'], [4192, 'south'], [5627, 'south'], [5849, 'south']],
    expect: [
      { frame: at('goal', 3), state: { [P + 'help']: 1, [P + 'decisions']: 0 }, why: 'the how-to-play card is open as the match begins' },
      { frame: at('send', T.send.at[3]), state: { [P + 'mode']: 1, [P + 'decisions']: 0 }, why: 'the forest chosen, the count chips up' },
      { frame: at('cpu', 0.5), state: { [P + 'decisions']: (d) => d >= 1, [P + 'mode']: 0 }, why: 'two kin sent to the forest' },
      { frame: at('card'), state: { [P + 'decisions']: (d) => d >= 3, [P + 'cpu_moves']: (c) => c >= 1 }, why: 'the village place taken' },
      { frame: at('rest'), state: { [P + 'decisions']: (d) => d >= 5 }, why: 'the last kin on a card' },
      { frame: 9000, state: { [P + 'round']: 2, [P + 'over']: 0, [P + 'decisions']: (d) => d >= 7, [P + 'score']: (p) => p[0] >= 2 }, why: 'round 1 played out (the card bought), round 2 begun' },
    ],
    shots: [at('goal', 3), at('table', 2), at('table', T.table.at[1] + 2), at('table', T.table.at[2] + 2), at('table', T.table.at[3] + 2),
      at('send', T.send.at[1] + 1), at('send', T.send.at[2] + 2), at('send', T.send.at[3] + 1), at('send', T.send.dur - 0.5), at('cpu', 3),
      at('village', 2), at('village', T.village.at[2] + 1), at('card', 2), at('card', T.card.at[1] + 2),
      ...Array.from({ length: 9 }, (_, i) => at('rest', 6 + 6 * i)), 8999],
    async build(play) {
      const s0 = await play.waitFor((s) => s[P + 'help'] === 1, { every: 1, what: 'the how-to-play card' });
      const G = s0['cw.frame'];
      await play.mark(`card at ${G} (nominal ${G0})`);
      const F = (id, s = 0) => G + AT[id] + fr(s);
      let last = { decisions: -1, frame: 0 };
      const done = async () => { const s = await play.state(); last = { decisions: s[P + 'decisions'], frame: s['cw.frame'] }; };
      let sitePx = null;
      // the goal over the how-to-play card; the card closes at the scene's end
      await play.mark('scene goal');
      await step(play, 'goal', async () => {
        await confirm(play, F('goal', T.goal.dur - 0.5), (s) => s[P + 'help'] === 0);
      });
      await play.until(F('table')); await play.mark('scene table');
      // the first choice: every place is open, so target k is place k; the cursor walks to the forest, the chips step
      // from three kin to two
      await play.until(F('send')); await play.mark('scene send');
      await step(play, 'send', async () => {
        const s = await myTurn(play, 'the first choice', last);
        if (s[P + 'targets'] < 14) throw new Error(`the first choice has ${s[P + 'targets']} places, want 14`);
        sitePx = points(s);
        await play.until(F('send', T.send.at[1] + 0.5));
        await walkTo(play, SITE.forest);
        await confirm(play, F('send', T.send.at[2] + 0.4), (x) => x[P + 'mode'] === 1);
        await play.until(F('send', T.send.at[2] + 2.6));
        const c = await play.state();
        if (c[P + 'targets'] < 2) throw new Error(`only ${c[P + 'targets']} count chips`);
        await walkTo(play, 1); // the chip for two kin
        const d = c[P + 'decisions'];
        await confirm(play, F('send', T.send.at[3] + 1.8), (x) => x[P + 'decisions'] > d);
        await done(); await play.mark('forest');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // the second choice: two kin to the hearth (else the garden, else the tool bench)
      await play.until(F('village')); await play.mark('scene village');
      await step(play, 'village', async () => {
        const s = await myTurn(play, 'the second choice', last);
        if (!sitePx) throw new Error('no places known');
        const site = [SITE.hearth, SITE.garden, SITE.tools].find((k) => siteTarget(s, sitePx, k) >= 0);
        if (site === undefined) throw new Error('no village place open');
        await play.until(F('village', 1.0));
        await walkTo(play, siteTarget(s, sitePx, site));
        const d = s[P + 'decisions'];
        await confirm(play, F('village', T.village.at[1] + 1.5), (x) => x[P + 'decisions'] > d);
        await done(); await play.mark(`village place ${site}`);
      });
      // the third choice: the last kin to the cheapest card (else another card, a building, the hunting grounds)
      await play.until(F('card')); await play.mark('scene card');
      await step(play, 'card', async () => {
        const s = await myTurn(play, 'the third choice', last);
        const site = [SITE.card0, SITE.card1, SITE.build0, SITE.build1, SITE.hunt].find((k) => siteTarget(s, sitePx, k) >= 0);
        if (site === undefined) throw new Error('no card or building open');
        await play.until(F('card', 0.8));
        await walkTo(play, siteTarget(s, sitePx, site));
        const d = s[P + 'decisions'];
        await confirm(play, F('card', T.card.at[1] + 1.6), (x) => x[P + 'decisions'] > d || x[P + 'mode'] === 1);
        const x = await play.state();
        if (x[P + 'mode'] === 1) await confirm(play, x['cw.frame'] + 20, (y) => y[P + 'decisions'] > d); // the hunting grounds: how many
        await done(); await play.mark(`card place ${site}`);
      });
      // the rest of the round: the person confirms each choice the table offers (a kin left over, the card to take,
      // feeding), a little after it comes up; the computer plays its own
      await play.until(F('rest')); await play.mark('scene rest');
      await step(play, 'rest', async () => {
        let phase = -1;
        for (let n = 0; n < 40; n++) {
          const s = await play.waitFor((x) => x[P + 'round'] >= 2 || (mineNow(x) && (x[P + 'decisions'] > last.decisions || x['cw.frame'] > last.frame + 150)), { every: 2, limit: 3000, what: 'a choice or round 2' });
          if (s[P + 'phase'] !== phase) { phase = s[P + 'phase']; await play.mark(`phase ${phase}`); }
          if (s[P + 'round'] >= 2) break;
          await play.until(Math.max(s['cw.frame'], last.frame + 60) + 50);
          const d = s[P + 'decisions'];
          try {
            await confirm(play, (await play.now()) + 6, (x) => x[P + 'decisions'] > d || x[P + 'mode'] === 1 || x[P + 'round'] >= 2);
            const x = await play.state();
            if (x[P + 'mode'] === 1) await confirm(play, x['cw.frame'] + 20, (y) => y[P + 'decisions'] > d);
            await play.mark(`person choice, phase ${phase}`);
          } catch (e) { await play.mark('no choice was waiting'); }
          await done();
        }
        await play.mark('round 2');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
  // The same table played to its end at the game's short self-playing beats: the person confirms what the cursor offers
  // (the game's suggestion), a press every 20 frames, until the game ends and the final scores show.
  ending: {
    app: 'firsthearth',
    seed: 1,
    env: { FIRSTHEARTH_SEATS: 'p,c1', FIRSTHEARTH_SEED: '4', FIRSTHEARTH_FAST: '1' },
    log: LOG,
    frames: 8000,
    pad: [[10, 'south'], [30, 'south'], [50, 'south'], [70, 'south'], [90, 'south'], [110, 'south'], [130, 'south'], [150, 'south'], [170, 'south'], [190, 'south'], [210, 'south'], [230, 'south'], [250, 'south'], [270, 'south'], [290, 'south'], [310, 'south'], [330, 'south'], [350, 'south'], [370, 'south'], [390, 'south'], [410, 'south'], [430, 'south'], [450, 'south'], [470, 'south'], [490, 'south'], [510, 'south'], [530, 'south'], [550, 'south'], [570, 'south'], [590, 'south'], [610, 'south'], [630, 'south'], [650, 'south'], [670, 'south'], [690, 'south'], [710, 'south'], [730, 'south'], [750, 'south'], [770, 'south'], [790, 'south'], [810, 'south'], [830, 'south'], [850, 'south'], [870, 'south'], [890, 'south'], [910, 'south'], [930, 'south'], [950, 'south'], [970, 'south'], [990, 'south'], [1010, 'south'], [1030, 'south'], [1050, 'south'], [1070, 'south'], [1090, 'south'], [1110, 'south'], [1130, 'south'], [1150, 'south'], [1170, 'south'], [1190, 'south'], [1210, 'south'], [1230, 'south'], [1250, 'south'], [1270, 'south'], [1290, 'south'], [1310, 'south'], [1330, 'south'], [1350, 'south'], [1370, 'south'], [1390, 'south'], [1410, 'south'], [1430, 'south'], [1450, 'south'], [1470, 'south'], [1490, 'south'], [1510, 'south'], [1530, 'south'], [1550, 'south'], [1570, 'south'], [1590, 'south'], [1610, 'south'], [1630, 'south'], [1650, 'south'], [1670, 'south'], [1690, 'south'], [1710, 'south'], [1730, 'south'], [1750, 'south'], [1770, 'south'], [1790, 'south'], [1810, 'south'], [1830, 'south'], [1850, 'south'], [1870, 'south'], [1890, 'south'], [1910, 'south'], [1930, 'south'], [1950, 'south'], [1970, 'south'], [1990, 'south'], [2010, 'south'], [2030, 'south'], [2050, 'south'], [2070, 'south'], [2090, 'south'], [2110, 'south'], [2130, 'south'], [2150, 'south'], [2170, 'south'], [2190, 'south'], [2210, 'south'], [2230, 'south'], [2250, 'south'], [2270, 'south'], [2290, 'south'], [2310, 'south'], [2330, 'south'], [2350, 'south'], [2370, 'south'], [2390, 'south'], [2410, 'south'], [2430, 'south'], [2450, 'south'], [2470, 'south'], [2490, 'south'], [2510, 'south'], [2530, 'south'], [2550, 'south'], [2570, 'south'], [2590, 'south'], [2610, 'south'], [2630, 'south'], [2650, 'south'], [2670, 'south'], [2690, 'south'], [2710, 'south'], [2730, 'south'], [2750, 'south'], [2770, 'south'], [2790, 'south'], [2810, 'south'], [2830, 'south'], [2850, 'south'], [2870, 'south'], [2890, 'south'], [2910, 'south'], [2930, 'south'], [2950, 'south'], [2970, 'south'], [2990, 'south'], [3010, 'south'], [3030, 'south'], [3050, 'south'], [3070, 'south'], [3090, 'south'], [3110, 'south'], [3130, 'south'], [3150, 'south'], [3170, 'south'], [3190, 'south'], [3210, 'south'], [3230, 'south'], [3250, 'south'], [3270, 'south'], [3290, 'south'], [3310, 'south'], [3330, 'south'], [3350, 'south'], [3370, 'south'], [3390, 'south'], [3410, 'south'], [3430, 'south'], [3450, 'south'], [3470, 'south'], [3490, 'south'], [3510, 'south'], [3530, 'south'], [3550, 'south'], [3570, 'south'], [3590, 'south'], [3610, 'south'], [3630, 'south'], [3650, 'south'], [3670, 'south'], [3690, 'south'], [3710, 'south'], [3730, 'south'], [3750, 'south'], [3770, 'south'], [3790, 'south'], [3810, 'south'], [3830, 'south'], [3850, 'south'], [3870, 'south'], [3890, 'south'], [3910, 'south'], [3930, 'south'], [3950, 'south'], [3970, 'south'], [3990, 'south'], [4010, 'south'], [4030, 'south'], [4050, 'south'], [4070, 'south'], [4090, 'south'], [4110, 'south'], [4130, 'south'], [4150, 'south'], [4170, 'south'], [4190, 'south'], [4210, 'south'], [4230, 'south'], [4250, 'south'], [4270, 'south'], [4290, 'south'], [4310, 'south'], [4330, 'south'], [4350, 'south'], [4370, 'south'], [4390, 'south'], [4410, 'south'], [4430, 'south'], [4450, 'south'], [4470, 'south'], [4490, 'south'], [4510, 'south'], [4530, 'south'], [4550, 'south'], [4570, 'south'], [4590, 'south'], [4610, 'south'], [4630, 'south'], [4650, 'south'], [4670, 'south'], [4690, 'south'], [4710, 'south'], [4730, 'south'], [4750, 'south'], [4770, 'south'], [4790, 'south'], [4810, 'south'], [4830, 'south'], [4850, 'south'], [4870, 'south'], [4890, 'south'], [4910, 'south'], [4930, 'south'], [4950, 'south'], [4970, 'south'], [4990, 'south'], [5010, 'south'], [5030, 'south'], [5050, 'south'], [5070, 'south'], [5090, 'south'], [5110, 'south'], [5130, 'south'], [5150, 'south'], [5170, 'south'], [5190, 'south'], [5210, 'south'], [5230, 'south'], [5250, 'south'], [5270, 'south'], [5290, 'south'], [5310, 'south'], [5330, 'south'], [5350, 'south'], [5370, 'south'], [5390, 'south'], [5410, 'south'], [5430, 'south'], [5450, 'south'], [5470, 'south'], [5490, 'south'], [5510, 'south'], [5530, 'south'], [5550, 'south'], [5570, 'south'], [5590, 'south'], [5610, 'south'], [5630, 'south'], [5650, 'south'], [5670, 'south'], [5690, 'south'], [5710, 'south'], [5730, 'south'], [5750, 'south'], [5770, 'south'], [5790, 'south'], [5810, 'south'], [5830, 'south'], [5850, 'south'], [5870, 'south'], [5890, 'south'], [5910, 'south'], [5930, 'south'], [5950, 'south']],
    expect: [
      { frame: 2000, state: { [P + 'round']: (r) => r >= 3 }, why: 'the rounds go on' },
      { frame: 8000, state: { [P + 'over']: 1, [P + 'winner']: (w) => w >= 0 }, why: 'the game is over, the final scores show' },
    ],
    shots: Array.from({ length: 24 }, (_, i) => 1000 + i * 300),
    async build(play) {
      let round = 0;
      await step(play, 'to the end', async () => {
        for (;;) {
          const s = await play.state(), f = s['cw.frame'];
          if (s[P + 'round'] !== round) { round = s[P + 'round']; await play.mark(`round ${round}`); }
          if (s[P + 'over']) break;
          if (f > 7700) throw new Error('the game did not end');
          await play.tapAt(f + 8, 'south', { settle: 9 });
        }
        await play.mark('over');
      });
      await play.until(8000);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the proof run's shots (two seats). The camera never moves.
// options and rollLine were only seen small (the buy menu and the roll line): check them before the final recording.
export const targets = {
  helpCard: { box: [150, 225, 1650, 630] },
  board: { box: [270, 115, 1380, 510] },
  gather: { box: [400, 120, 1130, 200] },
  village: { box: [380, 310, 1120, 180] },
  hunt: { box: [400, 310, 350, 170] },
  forest: { box: [400, 130, 320, 180] },
  hearth: { box: [765, 330, 180, 150] },
  garden: { box: [985, 330, 175, 150] },
  toolBench: { box: [1200, 330, 290, 150] },
  cards: { box: [340, 475, 580, 145] },
  buildings: { box: [995, 490, 630, 125] },
  infoLine: { box: [255, 635, 1410, 56] },
  options: { box: [480, 520, 960, 210] },
  rollLine: { box: [520, 115, 880, 64] },
  panels: { box: [495, 12, 925, 100] },
  myPanel: { box: [495, 12, 455, 100] },
  cpuPanel: { box: [970, 15, 450, 96] },
  myMat: { box: [80, 705, 510, 345] },
  prompt: { box: [570, 995, 800, 56] },
  result: { box: [390, 345, 1140, 350] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Lead a village at the dawn of time. Hunt, gather, grow and build, round after round.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'Your goal is the most points when the game ends. Buildings, lore cards and goods left over all score.', ring: 'helpCard' },
    { text: 'This card opens as the game begins, and again from the pause menu whenever you need it.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 765 }, lines: [
    { text: 'Here is the board. Across the top are places to gather: the forest for wood, the clay bank, the quarry for stone, and the river for gold.', ring: 'gather' },
    { text: 'Below them are the hunting grounds for food, the hearth, the garden and the tool bench.', ring: 'village' },
    { text: 'Along the front are four cards of lore, each priced in goods, and the buildings beside them.', ring: [{ target: 'cards', for: 3.4 }, { target: 'buildings', at: 3.6 }] },
    { text: 'The panels at the top count each village\'s kin, food, field and tools. Your goods sit on your mat.', ring: [{ target: 'myPanel', for: 3.6 }, { target: 'myMat', at: 3.8 }] },
  ] },
  { id: 'send', clip: { capture: 'main', from: 2359 }, lines: [
    { text: 'Each round has three parts. First, send your kin out. Take turns sending one or more kin to one place.', ring: 'board' },
    { text: 'The line in the middle says what the place under the cursor gives.', ring: 'infoLine' },
    { text: 'At a gathering place, you also choose how many kin to send. More kin roll more dice.', ring: 'forest' },
    { text: 'Here, two of your kin go to the forest.', ring: 'forest' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 3532 }, lines: [
    { text: 'Then the computer sends some of its kin, and it\'s your turn again.', ring: 'cpuPanel' },
  ] },
  { id: 'village', clip: { capture: 'main', from: 3812 }, lines: [
    { text: 'The hearth takes exactly two kin, and a new kin joins your village.', ring: 'hearth' },
    { text: 'The garden gives one more food every round. The tool bench gives a tool, which adds to a roll once a round.', ring: [{ target: 'garden', for: 2.6 }, { target: 'toolBench', at: 2.8 }] },
    { text: 'With two villages, each place takes only one of them, except the hunting grounds, which have room for everyone.', ring: 'board' },
    { text: 'And only two of the hearth, the garden and the tool bench can be used in a round.', ring: ['hearth', 'garden', 'toolBench'] },
  ] },
  { id: 'card', clip: { capture: 'main', from: 5221 }, lines: [
    { text: 'A card or a building takes one kin. You pay for it when your kin come home.', ring: ['cards', 'buildings'] },
    { text: 'The last kin goes to the cheapest lore card.', ring: 'cards' },
  ] },
  { id: 'home', clip: { capture: 'main', from: 5650, to: 5860, speed: 0.5 }, lines: [
    { text: 'Second, bring your kin home. At each gathering place, roll a die for every kin there.', ring: 'rollLine' },
    { text: 'Every three pips at the forest make one wood. Clay needs four, stone five, gold six, and food needs only two, at the hunting grounds.', ring: 'gather' },
    { text: 'Then pay for each card or building your kin visited, or let it go.', ring: 'options' },
  ] },
  { id: 'feed', clip: { capture: 'main', from: 5866, to: 6300, speed: 0.5 }, lines: [
    { text: 'Third, feed your village. Your field gives its food first, then each kin eats one.', ring: 'myPanel' },
    { text: 'If you are short, pay with goods, or go hungry and lose ten points.' },
    { text: 'Then the cheapest card goes to the fire, new cards come in, and the next village starts the round.', ring: 'cards' },
  ] },
  { id: 'lore', clip: { capture: 'ending', from: 4540 }, lines: [
    { text: 'Lore cards often give something right away. At the end, each set of different marks on them scores its size times itself.', ring: 'cards' },
    { text: 'Other cards show workers, who score for your field, your tools, your buildings or your kin.', ring: 'panels' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 5940 }, lines: [
    { text: 'The game ends after a round in which a building pile runs out, when the cards can\'t be refilled, or after round fourteen, as here.' },
    { text: 'Then each good left scores a point, the cards add their scores, and the most points wins.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: 1200 }, lines: [
    { text: 'A couple of tips. Grow your village early: more kin means more choices every round.', ring: 'hearth' },
    { text: 'And keep food coming in, from the hunt or the garden, so you never go hungry.', ring: ['hunt', 'garden'] },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to lead your village. Have fun!' },
  ] },
];
