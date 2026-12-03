// Tideholm's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

export const meta = {
  game: 'tideholm',
  title: 'Tideholm',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#3fb8c4',
  tagline: 'Settle a windswept island: hamlets, paths, towns and ships, first to ten points.',
  heardAs: { corsair: ['coarser', 'corser'], levies: ['levees'] },
};

const LOG = ['th.phase', 'th.turn', 'th.owner', 'th.turns', 'th.decisions', 'th.cpu_moves', 'th.vp', 'th.cards', 'th.ntargets',
  'th.help', 'th.trade_open', 'th.map', 'th.over', 'th.winner'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 21.34, at: [0.60, 8.32, 15.54] },
  setup: { dur: 20.88, at: [0.60, 7.55, 14.49] },
  roll: { dur: 14.59, at: [0.60, 3.08, 9.65] },
  build: { dur: 12.51, at: [0.60, 5.46] },
  chart: { dur: 3.69, at: [0.60] },
  offer: { dur: 5.30, at: [0.60] },
  trade: { dur: 7.03, at: [0.60] },
  seven: { dur: 12.66, at: [0.60, 5.65] },
  charts: { dur: 12.93, at: [0.60, 9.25] },
  town: { dur: 5.69, at: [0.60] },
};
const fr = (s) => Math.round(s * 60);

// The main capture's marks (name and cart frame, the pool job of 2026-12-01): a newer
// out/tutorial/tideholm/main-built.json (a rebuild) takes their place. A trade's clip starts where its composer opened:
// the 'trade open' mark before the 'offer' or 'bank' mark.
const BUILT = { main: [{"name":"scene goal","frame":4},{"name":"scene setup","frame":304},{"name":"setup done","frame":1583},{"name":"scene roll","frame":1583},{"name":"scene build","frame":2458},{"name":"buy","frame":3257},{"name":"trade open","frame":3376},{"name":"offer","frame":3561},{"name":"seven","frame":3664},{"name":"trade open","frame":4230},{"name":"bank","frame":4541},{"name":"play","frame":4541},{"name":"town","frame":5034},{"name":"over","frame":7187},{"name":"end","frame":7487}] };
function marksOf(capture) {
  try { return JSON.parse(readFileSync(new URL(`../../../out/tutorial/tideholm/${capture}-built.json`, import.meta.url), 'utf8')).marks; } catch { return BUILT[capture] || []; }
}
const M = (() => {
  const out = {}, marks = marksOf('main');
  for (const [i, m] of marks.entries()) {
    if (!(m.name in out)) out[m.name] = m.frame;
    if (m.name === 'offer' || m.name === 'bank') {
      const open = marks.slice(0, i).reverse().find((x) => x.name === 'trade open');
      if (open && !(`${m.name} open` in out)) out[`${m.name} open`] = open.frame;
    }
  }
  return out;
})();
const S = { 'scene sea': 4, ship: 17, sail: 427, end: 2390 };

// the table's targets: th.target_code is kind * 1000 + a (rules.h TH_MV_*, the trade table's plaques 100 and up), -1
// off, -2 a dimmed plaque; th.target is the cursor's target (the table's suggestion when a choice opens)
const MV = { HAMLET: 1, PATH: 2, TOWN: 3, ROLL: 4, END: 5, BUY: 6, PLAY: 7, BANK: 8, OFFER: 9, ACCEPT: 10, DECLINE: 11, STEAL: 14, PICK: 15, SHIP: 16, SAIL: 17, PIRATE: 18, TRADE: 100 };
const PH = { SETUP_HAMLET: 0, SETUP_PATH: 1, ROLL: 2, DISCARD: 4, CORSAIR: 5, MAIN: 8, REPLY: 9 };
const mine = (s) => s['th.turn'] === 0 && s['th.ntargets'] > 0 && s['th.help'] === 0 && !s['th.over'];
const kindAt = (s) => { const t = s['th.target']; const c = t >= 0 ? s['th.target_code'][t] : -1; return c >= 0 ? Math.floor(c / 1000) : -1; };
const confirm = (play, at) => (at ? play.tapAt(at, 'south') : play.tap('south', { after: 2, len: 3, settle: 8 }));
/** one scene's steps: a step that cannot be reached marks MISSED and the build carries on */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String((e && e.message) || e).slice(0, 160)}`); }
}
/** the person takes the table's suggestion as each choice opens, marking the first of each kind of moment the
 * narration names (before the press that makes it), until pred holds or the frame limit */
async function playOn(play, { limit, marks }) {
  const seen = new Set();
  for (;;) {
    const s = await play.waitFor((x) => mine(x) || x['th.over'] === 1 || x['cw.frame'] >= limit || marks.some(([n, p]) => !seen.has(n) && p(x)),
      { every: 3, limit: 4000, what: 'a choice' });
    for (const [n, p] of marks) if (!seen.has(n) && p(s)) { seen.add(n); await play.mark(n); }
    if (s['th.over'] === 1 || s['cw.frame'] >= limit) return s;
    if (mine(s)) await confirm(play);
  }
}
/** the same, with the first of each moment a scene narrates paced to its lines: the moment marked, then its presses at
 * the narration's times (the composer of a trade one press at a time, until an offer and a bank trade were both shown) */
async function playPaced(play, limit) {
  const once = new Set();
  const seven = (x) => x['th.phase'] === PH.CORSAIR || x['th.phase'] === PH.DISCARD;
  let S7 = -1, after = []; // after: press frames for the next choices (a chart's free paths or picks)
  for (;;) {
    const s = await play.waitFor((x) => mine(x) || x['th.over'] === 1 || x['cw.frame'] >= limit || (!once.has('seven') && seven(x)),
      { every: 3, limit: 4000, what: 'a choice' });
    if (!once.has('seven') && seven(s)) { once.add('seven'); S7 = s['cw.frame']; await play.mark('seven'); }
    if (s['th.over'] === 1 || s['cw.frame'] >= limit) return s;
    if (!mine(s)) continue;
    const k = kindAt(s), F = s['cw.frame'], ph = s['th.phase'];
    if (k === MV.TRADE && (!once.has('offer') || !once.has('bank'))) {
      const before = s['th.pad_kinds'].slice();
      await play.mark('trade open');
      let t = F + fr(0.8);
      for (let n = 0; n < 24; n++) {
        await confirm(play, t);
        t += fr(0.7);
        const x = await play.state();
        if (!(mine(x) && x['th.trade_open'] === 1)) break;
      }
      const got = (await play.state())['th.pad_kinds'];
      for (const [name, kind] of [['offer', MV.OFFER], ['bank', MV.BANK]])
        if (!once.has(name) && got[kind] > before[kind]) { once.add(name); await play.mark(name); }
      continue;
    }
    if (S7 >= 0 && !once.has('seven paced') && (ph === PH.CORSAIR || kindAt(s) === MV.STEAL)) {
      // her own seven: the corsair sailed on the scene's second line, then the card taken
      if (kindAt(s) === MV.STEAL || ph !== PH.CORSAIR) once.add('seven paced');
      await confirm(play, S7 + fr(T.seven.at[1] + (ph === PH.CORSAIR ? 1.6 : 3.6)));
      continue;
    }
    if (k === MV.BUY && !once.has('buy')) { once.add('buy'); await play.mark('buy'); await confirm(play, F + fr(T.chart.at[0] + 1.2)); continue; }
    if (k === MV.PLAY && !once.has('play')) {
      once.add('play');
      await play.mark('play');
      await confirm(play, F + fr(T.charts.at[0] + 3.0));
      after = [F + fr(T.charts.at[0] + 4.6), F + fr(T.charts.at[0] + 6.2)];
      continue;
    }
    if (k === MV.TOWN && !once.has('town')) { once.add('town'); await play.mark('town'); await confirm(play, F + fr(T.town.at[0] + 2.0)); continue; }
    if (after.length && (k === MV.PATH || k === MV.PICK)) { await confirm(play, after.shift()); continue; }
    after = [];
    await confirm(play);
  }
}

export const captures = {
  // One person (Maren, red) on one pad against two Easy computers (Tavish, Nessa) on the Classic island; the computers play
  // without pauses (TIDEHOLM_FAST, so no how-to-play card), and the cursor starts on a kind of move Maren has not made yet
  // (TIDEHOLM_NEWCOMER). The person waits while the island is explained, places her first hamlet and path on their
  // lines, rolls on its line, then takes the table's suggestion (where the cursor starts) at each choice, to the end of
  // the game. A headless run of the cart's own match with that player (the island, dice and the computers' search as
  // the cart makes them) finds seed 150: in her first three turns she draws a chart and offers a trade, rolls a seven,
  // trades with the bank and plays a chart, then plays another and builds a town; she wins 10 to 8 to 5. The first of
  // each is paced to its scene's lines (playPaced). Marks: those moments, the end.
  main: {
    app: 'tideholm',
    seed: 1,
    env: { TIDEHOLM_SEATS: 'p,c0,c0', TIDEHOLM_SEED: '150', TIDEHOLM_FAST: '1', TIDEHOLM_MAP: 'classic', TIDEHOLM_NEWCOMER: '1' },
    log: LOG,
    frames: 7560,
    pad: [[520, 'south'], [640, 'south'], [1559, 'south'], [1572, 'south'], [1751, 'south'], [3211, 'south'], [3233, 'south'], [3246, 'south'], [3365, 'south'], [3424, 'south'], [3466, 'south'], [3508, 'south'], [3550, 'south'], [3563, 'south'], [3588, 'south'], [3640, 'south'], [3653, 'south'], [4099, 'south'], [4219, 'south'], [4278, 'south'], [4320, 'south'], [4362, 'south'], [4404, 'south'], [4446, 'south'], [4488, 'south'], [4530, 'south'], [4757, 'south'], [4853, 'south'], [4949, 'south'], [4962, 'south'], [4975, 'south'], [4997, 'south'], [5010, 'south'], [5023, 'south'], [5190, 'south'], [5203, 'south'], [5216, 'south'], [5241, 'south'], [5263, 'south'], [5285, 'south'], [5298, 'south'], [5311, 'south'], [5324, 'south'], [5337, 'south'], [5392, 'south'], [5405, 'south'], [5418, 'south'], [5449, 'south'], [5462, 'south'], [5475, 'south'], [5503, 'south'], [5552, 'south'], [5580, 'south'], [5593, 'south'], [5606, 'south'], [5619, 'south'], [5632, 'south'], [5645, 'south'], [5658, 'south'], [5671, 'south'], [5684, 'south'], [5700, 'south'], [5713, 'south'], [5732, 'south'], [5745, 'south'], [5767, 'south'], [5789, 'south'], [5802, 'south'], [5815, 'south'], [5867, 'south'], [5880, 'south'], [5893, 'south'], [5921, 'south'], [5970, 'south'], [5983, 'south'], [5996, 'south'], [6009, 'south'], [6022, 'south'], [6035, 'south'], [6048, 'south'], [6061, 'south'], [6074, 'south'], [6087, 'south'], [6100, 'south'], [6113, 'south'], [6132, 'south'], [6145, 'south'], [6170, 'south'], [6249, 'south'], [6262, 'south'], [6275, 'south'], [6288, 'south'], [6301, 'south'], [6314, 'south'], [6327, 'south'], [6340, 'south'], [6353, 'south'], [6366, 'south'], [6379, 'south'], [6407, 'south'], [6420, 'south'], [6433, 'south'], [6446, 'south'], [6474, 'south'], [6523, 'south'], [6557, 'south'], [6570, 'south'], [6583, 'south'], [6596, 'south'], [6609, 'south'], [6622, 'south'], [6635, 'south'], [6648, 'south'], [6661, 'south'], [6674, 'south'], [6702, 'south'], [6727, 'south'], [6743, 'south'], [6756, 'south'], [6805, 'south'], [6863, 'south'], [6891, 'south'], [6904, 'south'], [6917, 'south'], [6930, 'south'], [6943, 'south'], [6956, 'south'], [6969, 'south'], [6982, 'south'], [6995, 'south'], [7008, 'south'], [7033, 'south'], [7046, 'south'], [7059, 'south'], [7072, 'south'], [7085, 'south'], [7098, 'south'], [7111, 'south'], [7124, 'south'], [7137, 'south'], [7150, 'south'], [7163, 'south'], [7176, 'south']],
    expect: [
      { frame: M['scene goal'] + 20, state: { 'th.phase': PH.SETUP_HAMLET, 'th.turn': 0 }, why: 'Maren places her first hamlet' },
      { frame: M['setup done'], state: { 'th.vp': (v) => v[0] === 2 }, why: 'her two hamlets are down' },
      { frame: M['scene build'] + 10, state: { 'th.phase': PH.MAIN, 'th.turn': 0 }, why: 'she rolled; building and trading' },
      { frame: M.buy + fr(T.chart.at[0] + 2), state: { 'th.pad_kinds': (v) => v[MV.BUY] >= 1 }, why: 'Maren drew a chart' },
      { frame: M.offer + 30, state: { 'th.pad_kinds': (v) => v[MV.OFFER] >= 1 }, why: 'Maren offered a trade' },
      { frame: M.bank + 30, state: { 'th.pad_kinds': (v) => v[MV.BANK] >= 1 }, why: 'Maren traded with the bank' },
      { frame: M.play + fr(T.charts.at[0] + 4), state: { 'th.pad_kinds': (v) => v[MV.PLAY] >= 1 }, why: 'Maren played a chart' },
      { frame: M.town + fr(T.town.at[0] + 3), state: { 'th.pad_kinds': (v) => v[MV.TOWN] >= 1 }, why: 'Maren built a town' },
      { frame: M.over + 30, state: { 'th.over': 1, 'th.winner': 0, 'th.vp': (v) => v[0] >= 10 }, why: 'Maren reached ten points and won' },
    ],
    shots: [...new Set([M['scene goal'] + 60, M['scene setup'] + fr(T.setup.at[0] + 4), M['scene setup'] + fr(T.setup.at[1] + 2), M['setup done'],
      M['scene roll'] + fr(T.roll.at[0] + 3), M['scene roll'] + fr(T.roll.at[1] + 2), M['scene build'] + 60, M['scene build'] + fr(T.build.at[2]),
      M.buy + fr(T.chart.at[0] + 2), M['offer open'] + fr(2.5), M.offer + 20, M['bank open'] + fr(3), M.bank + 20, M.seven + fr(T.seven.at[1] + 2.4),
      M.seven + fr(T.seven.at[1] + 4.4), M.play + fr(T.charts.at[0] + 3.6), M.play + fr(T.charts.at[0] + 7), M.town + fr(T.town.at[0] + 2.8),
      M.over + 30, M.over + 240].filter((f) => f > 1 && f <= 9000))].sort((a, b) => a - b),
    async build(play) {
      let G = 0;
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => mine(x) && x['th.phase'] === PH.SETUP_HAMLET, { every: 2, limit: 2000, what: 'Maren\'s first hamlet' });
        G = s['cw.frame'];
        await play.mark('scene goal');
        await play.until(G + 300); // the goal's clip holds on its frame
      });
      await step(play, 'setup', async () => {
        const P = await play.now();
        await play.mark('scene setup');
        await confirm(play, P + fr(T.setup.at[0] + 3.0));
        await play.waitFor((x) => mine(x) && x['th.phase'] === PH.SETUP_PATH, { every: 2, limit: 300, what: 'her first path' });
        await confirm(play, P + fr(T.setup.at[0] + 5.0));
        await play.until(P + fr(T.setup.dur));
        for (let n = 0; n < 20; n++) {
          const s = await play.waitFor((x) => mine(x) || (x['th.phase'] >= PH.ROLL && x['th.turn'] !== 0), { every: 3, limit: 2000, what: 'the setup going on' });
          if (s['th.phase'] >= PH.ROLL) break;
          await confirm(play);
        }
        await play.waitFor((x) => x['th.phase'] >= PH.ROLL, { every: 3, limit: 600, what: 'the setup done' });
        await play.mark('setup done');
      });
      await step(play, 'roll', async () => {
        const s = await play.waitFor((x) => mine(x) && x['th.phase'] === PH.ROLL, { every: 3, limit: 3000, what: 'Maren\'s first roll' });
        const R = s['cw.frame'];
        await play.mark('scene roll');
        await confirm(play, R + fr(T.roll.at[0] + 2.2));
        const x = await play.waitFor((y) => mine(y) || y['th.turn'] !== 0, { every: 3, limit: 900, what: 'after the roll' });
        // a seven: the person follows the suggestions through the corsair first
        for (let n = 0; n < 6 && mine(await play.state()) && (await play.state())['th.phase'] !== PH.MAIN; n++) await confirm(play);
        void x;
        await play.until(R + fr(T.roll.dur));
      });
      await step(play, 'build', async () => {
        const s = await play.waitFor((x) => mine(x) && x['th.phase'] === PH.MAIN, { every: 3, limit: 600, what: 'building and trading' });
        const B = s['cw.frame'];
        await play.mark('scene build');
        await play.until(B + fr(T.build.dur));
      });
      // the rest of the game on the table's suggestions, its first moments paced to their lines
      await step(play, 'game', async () => { await playPaced(play, 8500); });
      const s = await play.state();
      if (s['th.over'] === 1) await play.mark('over'); else await play.mark('MISSED over: the game did not end by frame 8500');
      await play.until(Math.min(8990, (await play.now()) + 300));
      await play.mark('end');
    },
  },
  // A sea map, briefly: Crosswater (four islands round a cross of water) with the same seats; the person takes the
  // table's suggestion at each choice through the setup and the first rounds. Marks the first ship she builds.
  sea: {
    app: 'tideholm',
    seed: 1,
    env: { TIDEHOLM_SEATS: 'p,c1,c1', TIDEHOLM_SEED: '8', TIDEHOLM_FAST: '1', TIDEHOLM_MAP: 'cross' },
    log: LOG,
    frames: 2400,
    pad: [[6, 'south'], [19, 'south'], [41, 'south'], [54, 'south'], [67, 'south'], [80, 'south'], [93, 'south'], [106, 'south'], [122, 'south'], [135, 'south'], [148, 'south'], [161, 'south'], [174, 'south'], [196, 'south'], [209, 'south'], [222, 'south'], [241, 'south'], [254, 'south'], [267, 'south'], [298, 'south'], [311, 'south'], [324, 'south'], [346, 'south'], [377, 'south'], [390, 'south'], [403, 'south'], [416, 'south'], [429, 'south'], [442, 'south'], [485, 'south'], [507, 'south'], [520, 'south'], [533, 'south'], [546, 'south'], [559, 'south'], [572, 'south'], [606, 'south'], [619, 'south'], [632, 'south'], [651, 'south'], [664, 'south'], [713, 'south'], [726, 'south'], [739, 'south'], [752, 'south'], [771, 'south'], [784, 'south'], [797, 'south'], [822, 'south'], [859, 'south'], [872, 'south'], [885, 'south'], [913, 'south'], [926, 'south'], [939, 'south'], [985, 'south'], [998, 'south'], [1011, 'south'], [1024, 'south'], [1049, 'south'], [1062, 'south'], [1102, 'south'], [1127, 'south'], [1140, 'south'], [1153, 'south'], [1166, 'south'], [1248, 'south'], [1261, 'south'], [1274, 'south'], [1308, 'south'], [1321, 'south'], [1346, 'south'], [1362, 'south'], [1375, 'south'], [1388, 'south'], [1401, 'south'], [1435, 'south'], [1493, 'south'], [1506, 'south'], [1519, 'south'], [1535, 'south'], [1548, 'south'], [1561, 'south'], [1574, 'south'], [1587, 'south'], [1600, 'south'], [1622, 'south'], [1635, 'south'], [1657, 'south'], [1670, 'south'], [1686, 'south'], [1699, 'south'], [1769, 'south'], [1782, 'south'], [1795, 'south'], [1859, 'south'], [1872, 'south'], [1915, 'south'], [1928, 'south'], [1941, 'south'], [1960, 'south'], [1973, 'south'], [2043, 'south'], [2056, 'south'], [2099, 'south']],
    expect: [
      { frame: S['scene sea'] + 10, state: { 'th.map': (m) => m >= 2 }, why: 'a sea map' },
      { frame: 2400, state: { 'th.phase': (p) => p >= PH.ROLL }, why: 'the setup is done and play goes on' },
    ],
    shots: [...new Set([7, 34, 77, 1600, 2390].filter((f) => f > 0 && f <= 2400))].sort((a, b) => a - b),
    async build(play) {
      await step(play, 'sea', async () => {
        await play.waitFor((x) => mine(x), { every: 2, limit: 1200, what: 'the first choice' });
        await play.mark('scene sea');
        await playOn(play, { limit: 2300, marks: [['ship', (x) => mine(x) && kindAt(x) === MV.SHIP], ['sail', (x) => mine(x) && kindAt(x) === MV.SAIL]] });
      });
      await play.until(2390);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera stays on the island, and the HUD sits on fixed parts of the
// canvas. Measured on this run's own three-player shots (the pool job of 2026-12-01): check them again after the polish.
export const targets = {
  island: { box: [480, 90, 1000, 840] },
  panels: { box: [14, 14, 480, 896] },
  redPanel: { box: [14, 14, 480, 290] },
  redCards: { box: [38, 108, 444, 88] },
  status: { box: [790, 22, 600, 60] },
  rolled: { box: [1290, 24, 144, 54] },
  dock: { box: [1556, 400, 214, 160] },
  tradeOffer: { box: [1548, 558, 298, 66] },    // the trade table's offer-to buttons, on the dock once it is open
  tradeBank: { box: [1566, 638, 150, 60] },     // its trade-with-the-bank button
  dice: { box: [1680, 790, 180, 110] },         // the two dice on the dock
  harbours: { box: [520, 160, 920, 720] },
  footer: { box: [0, 934, 1920, 146] },
  sea: { box: [0, 0, 1920, 934] },
  result: { box: [574, 214, 1060, 466] },
};

const from = (name, back = 0) => Math.max(1, M[name] - back);

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Settle a windswept island. Build hamlets, paths and towns, and be the first to ten points.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: from('scene goal'), to: M['scene goal'] + 240 }, lines: [
    { text: 'Each game deals a new island. Each kind of land yields one kind of card: timber, clay, kelp, salt and basalt.', ring: 'island' },
    { text: 'The number on a land is the dice total that makes it yield. Six and eight come up most often, two and twelve the least.', ring: 'island' },
    { text: 'Here you play Maren, in red, against two computer players. Every hand lies face up on the left.', ring: [{ target: 'redPanel', for: 2.4 }, { target: 'panels', at: 2.6 }] },
  ] },
  { id: 'setup', clip: { capture: 'main', from: from('scene setup') }, lines: [
    { text: 'First, everyone places a hamlet on a corner, with a path on one of its sides. Then again, in reverse order.', ring: 'island' },
    { text: 'Your second hamlet takes one card from each land around it. Two buildings may never sit on neighboring corners.', ring: 'redCards' },
    { text: 'The cursor always starts on a good spot, so you can simply confirm, or move it to choose another.', ring: 'island' },
  ] },
  { id: 'roll', clip: { capture: 'main', from: from('scene roll') }, lines: [
    { text: 'Each turn starts with a roll of two dice.', ring: 'dice' },
    { text: 'Every land showing that number yields its card to each hamlet on its corners, and two cards to a town.', ring: [{ target: 'island', for: 3.0 }, { target: 'panels', at: 3.2 }] },
    { text: 'The cards fly to the panels on the left, so everyone can see who got what.', ring: 'panels' },
  ] },
  { id: 'build', clip: { capture: 'main', from: from('scene build') }, lines: [
    { text: 'Then build what you can afford. Lit spots on the island show where you can build.', ring: 'redCards' },
    { text: 'A path costs timber and clay. A hamlet costs timber, clay, kelp and salt, and must join your paths.', ring: 'island' },
  ] },
  { id: 'chart', clip: { capture: 'main', from: from('buy', 20) }, lines: [
    { text: 'A chart costs kelp, salt and basalt.', ring: 'redCards' },
  ] },
  { id: 'offer', clip: { capture: 'main', from: from('offer open', 20) }, lines: [
    { text: 'Short of something? Offer a trade to another player, up to twice a turn.', ring: [{ target: 'tradeOffer', for: 2.6 }, { target: 'panels', at: 2.8 }] },
  ] },
  { id: 'trade', clip: { capture: 'main', from: from('bank open', 20) }, lines: [
    { text: 'Or trade with the bank: four of a kind for one, or three or two for one at a harbor you have built on.', ring: [{ target: 'tradeBank', for: 2.6 }, { target: 'harbours', at: 2.8 }] },
  ] },
  { id: 'seven', clip: { capture: 'main', from: from('seven', 20) }, lines: [
    { text: 'A seven yields nothing. Anyone holding more than seven cards gives back half.', ring: 'rolled' },
    { text: 'Then the roller sails the corsair to a land, which stops yielding, and takes a random card from a player there.', ring: 'island' },
  ] },
  { id: 'charts', clip: { capture: 'main', from: from('play', 20) }, lines: [
    { text: 'Charts: privateers move the corsair, causeways lay two free paths, bounties and levies bring cards, and landmarks are worth a point.', ring: 'redCards' },
    { text: 'Play one chart a turn, but never the one you just drew.' },
  ] },
  { id: 'town', clip: { capture: 'main', from: from('town', 20) }, lines: [
    { text: 'A town replaces your hamlet for two salt and three basalt, and yields double.', ring: 'island' },
  ] },
  { id: 'points', clip: { capture: 'main', from: M.over + 60, to: M.over + 120 }, lines: [
    { text: 'Each hamlet scores one point, each town two, and each landmark one.', ring: 'redPanel' },
    { text: 'The longest path of five or more, and the largest fleet of three privateers or more, are worth two points each.', ring: 'panels' },
    { text: 'Those two can change hands, so keep an eye on your rivals.', ring: 'panels' },
  ] },
  { id: 'ending', clip: { capture: 'main', from: from('over', 30) }, lines: [
    { text: 'The first to ten points, on their own turn, wins!', ring: 'result' },
  ] },
  { id: 'sea', clip: { capture: 'sea', from: Math.max(1, S['scene sea']) }, lines: [
    { text: 'Four more maps put open water between islands, each with its own point target.', ring: 'sea' },
    { text: 'Build ships for timber and kelp out from a coastal hamlet, sail the open end of a shipping line once a turn, and settle a new island for bonus points.', ring: 'island' },
    { text: 'Ships and paths together count toward the longest path.' },
    { text: 'And keep the pirate off your shipping lines.' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: from('setup done') }, lines: [
    { text: 'A few tips. Settle beside sixes and eights, and on a mix of lands.', ring: 'island' },
    { text: 'Build toward a harbor that trades two for one in the card you get most.', ring: 'harbours' },
    { text: 'And watch everyone\'s open hand, and trade for what you\'re missing.', ring: 'panels' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to settle the island. Have fun!' },
  ] },
];
