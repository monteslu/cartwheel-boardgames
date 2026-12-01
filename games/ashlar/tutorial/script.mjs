// Ashlar's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'ashlar',
  title: 'Ashlar',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#c8873a',
  tagline: 'Three ages, open hands, one city and its wonder.',
};

const LOG = ['as.phase', 'as.age', 'as.pick', 'as.turn', 'as.first', 'as.help', 'as.ntargets', 'as.target_kind', 'as.decisions', 'as.pad_moves',
  'as.cpu_moves', 'as.pad_kinds', 'as.score', 'as.coins', 'as.stages', 'as.shields', 'as.city', 'as.winner', 'as.games_done', 'as.battles_shown'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 19.11, at: [0.6, 6.98, 13.8] },
  table: { dur: 25.4, at: [0.6, 7.81, 13.63, 17.62, 21.2] },
  pick: { dur: 14.26, at: [0.6, 6.42, 11.02] },
  act: { dur: 22.63, at: [0.6, 8.45, 14.86, 19.16] },
  pass: { dur: 20.64, at: [0.6, 7.23, 12.69, 15.94] },
};
const fr = (s) => Math.round(s * 60);

const PH = { pick: 3, act: 4, over: 5 };
const mine = (s) => s['as.turn'] === 0 && !s['as.help'] && s['as.ntargets'] > 0 && (s['as.phase'] === PH.pick || s['as.phase'] === PH.act);

/** one scene's steps: a failure marks the scene missed and the build carries on */
async function scene(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/** the person's choice in a phase, confirmed at frame f (or as soon as it comes, when later) */
async function choose(play, phase, f) {
  await play.waitFor((x) => mine(x) && x['as.phase'] === phase, { every: 2, what: `the person's ${phase === PH.pick ? 'pick' : 'play'}`, limit: 3000 });
  await play.wait(4);
  const now = await play.now();
  if (f - 4 > now) await play.until(f - 4);
  await play.tap('south', { after: 4, settle: 12 });
}

export const captures = {
  // One person on one pad against two Normal computer players (three cities, the game's own table for a lone person
  // plays two), seed 11. The how-to-play card is read over the goal scene. Then the person's first pick waits on the
  // narration: the card the cursor offers (the game's suggestion) is picked, then played the way the cursor offers. The
  // round goes on, the hands pass, and the person keeps taking the offered card and play for a few more rounds.
  main: {
    app: 'ashlar',
    seed: 1,
    env: { ASHLAR_SEATS: 'p,c1,c1', ASHLAR_SEED: '11' },
    log: LOG,
    frames: 7200,
    pad: [[1125, 'south'], [3459, 'south'], [4760, 'south'], [5131, 'south'], [5236, 'south'], [5403, 'south'], [5508, 'south'], [5667, 'south'], [5772, 'south'], [6151, 'south'], [6256, 'south'], [6423, 'south']],
    expect: [
      { frame: 120, state: { 'as.help': 1, 'as.age': (v) => v <= 1 }, why: 'the how-to-play card' },
      { frame: 7200, state: { 'as.pick': (v) => v >= 2, 'as.pad_kinds': (v) => v[1] >= 2, 'as.help': 0 }, why: 'the person picked and played; the hands passed' },
    ],
    shots: Array.from({ length: 22 }, (_, k) => 150 + 320 * k),
    async build(play) {
      let G = 0;
      await scene(play, 'goal', async () => {
        G = (await play.waitFor((x) => x['as.help'] === 1, { every: 2, what: 'the how-to-play card', limit: 300 }))['cw.frame'];
      });
      await play.mark('scene goal');
      await scene(play, 'card', async () => { await play.until(G + fr(T.goal.dur - 0.5)); await play.tap('south', { after: 4, settle: 6 }); });
      const TB = G + fr(T.goal.dur);
      await play.until(TB); await play.mark('scene table');
      let S = TB + fr(T.table.dur);
      // the person's first pick: the scene starts when the hand is up (the computer players before them pick first)
      await scene(play, 'pick', async () => {
        await play.waitFor((x) => mine(x) && x['as.phase'] === PH.pick, { every: 2, what: "the person's first pick", limit: 3000 });
        if ((await play.now()) < S) await play.until(S);
        S = await play.now();
        await play.mark('scene pick');
        await choose(play, PH.pick, S + fr(T.pick.dur - 1.2));
        await play.mark('picked');
      });
      await scene(play, 'act', async () => {
        await play.waitFor((x) => mine(x) && x['as.phase'] === PH.act, { every: 2, what: "the person's play", limit: 600 });
        S = await play.now();
        await play.mark('scene act');
        await choose(play, PH.act, S + fr(T.act.dur - 1.2));
        await play.mark('played');
      });
      // the round goes on; then the hands pass (the pick number moves on)
      await scene(play, 'pass', async () => {
        const p0 = (await play.state())['as.pick'];
        await play.waitFor((x) => x['as.pick'] !== p0 || x['as.age'] > 1, { every: 2, what: 'the hands passing', limit: 3000 });
        await play.mark('scene pass');
      });
      // a few more rounds: the person takes the offered card and play a second and a half after each comes
      await scene(play, 'more', async () => {
        for (let n = 0; n < 12; n++) {
          const s = await play.waitFor((x) => mine(x) || x['cw.frame'] > 6400, { every: 2, what: 'the next choice', limit: 3000 });
          if (s['cw.frame'] > 6400) break;
          await choose(play, s['as.phase'], s['cw.frame'] + 90);
        }
      });
      await play.mark('end');
    },
  },
  // The same table played to the end with short waits (no how-to-play card): the person takes the offered card and play
  // every few frames, the computer players theirs; three ages, the battles after each, and the results card.
  ending: {
    app: 'ashlar',
    seed: 1,
    env: { ASHLAR_SEATS: 'p,c1,c1', ASHLAR_SEED: '11', ASHLAR_FAST: '1', ASHLAR_HELP: '0' },
    log: LOG,
    frames: 1400,
    pad: [[8, 'south'], [23, 'south'], [38, 'south'], [53, 'south'], [68, 'south'], [83, 'south'], [98, 'south'], [113, 'south'], [128, 'south'], [143, 'south'], [158, 'south'], [173, 'south'], [188, 'south'], [203, 'south'], [218, 'south'], [233, 'south'], [248, 'south'], [263, 'south'], [278, 'south'], [293, 'south'], [308, 'south'], [323, 'south'], [338, 'south'], [353, 'south'], [368, 'south'], [383, 'south'], [398, 'south'], [413, 'south'], [428, 'south'], [443, 'south'], [458, 'south'], [473, 'south'], [488, 'south'], [503, 'south'], [518, 'south'], [533, 'south'], [548, 'south'], [563, 'south'], [578, 'south'], [593, 'south'], [608, 'south'], [623, 'south']],
    expect: [
      { frame: 1400, state: { 'as.phase': PH.over, 'as.games_done': 1, 'as.winner': (v) => v >= 0 && v <= 2 }, why: 'three ages played, a winner' },
    ],
    shots: [200, 240, 640, 700, 1000, 1300],
    async build(play) {
      let age = 1;
      for (;;) {
        const f = await play.now();
        await play.tapAt(f + 6, 'south', { settle: 6 });
        const s = await play.state();
        if (s['as.age'] !== age && s['as.phase'] !== PH.over) { age = s['as.age']; await play.mark(`age ${age}`); }
        if (s['as.phase'] === PH.over || s['as.games_done'] > 0) break;
        if (f > 1900) throw new Error('build: the match did not end');
      }
      await play.mark('over');
      await play.wait(420);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, for three cities, measured from the GPU job's shots (main 3350, 4310;
// ending 700, 1300). Another agent is polishing Ashlar's table and HUD right now: every box here needs a re-measure on
// the final build before the recording.
export const targets = {
  helpCard: { box: [226, 72, 1468, 936] },
  topBar: { box: [632, 6, 656, 110] },        // the age, the pick, which way the hands pass, the pick order
  panelYou: { box: [10, 774, 416, 132] },     // the person's panel (bottom left)
  panelLeft: { box: [10, 6, 416, 132] },
  panelRight: { box: [1494, 6, 416, 132] },
  hand: { box: [500, 296, 930, 222] },        // the lifted hand in the middle of the table
  plays: { box: [610, 290, 700, 190] },       // the picked card and its build, raise and sell plates
  cityYou: { box: [90, 470, 1780, 430] },     // the person's mat: the wonder and the city's columns of cards
  wonderYou: { box: [110, 470, 310, 270] },
  status: { box: [460, 910, 1000, 166] },     // the bottom bar: what the cursor rests on
  battles: { box: [536, 138, 850, 320] },     // the battles card after an age
  results: { box: [270, 174, 1382, 432] },
};

// Clips: game frames of the captures (out/tutorial/ashlar/<capture>-built.json marks; set after the GPU job).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'Lead a city state through three ages, building up a city and raising its wonder.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 10 }, lines: [
    { text: 'Each age, every player gets a hand of seven cards, and every hand lies face up for all to see.', ring: 'helpCard' },
    { text: 'The goal is the most points. They come from your buildings, your wonder, the coins you hold, your battles and your learning.', ring: 'helpCard' },
    { text: 'Two to four can play. Here, one person plays against two computer players.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 1151 }, lines: [
    { text: 'Every city state makes one good from the start, and has a wonder of three stages. Everyone starts with three coins.', ring: 'wonderYou', caption: 'top' },
    { text: 'Each city has a panel with its coins, its shields, its wonder stages, and the goods it makes.', ring: 'panelYou', caption: 'top' },
    { text: 'The bar at the top shows the age, the pick, and the order of picks.', ring: 'topBar' },
    { text: 'Each city\'s cards stand in columns beside its wonder.', ring: [{ target: 'cityYou', for: 2.6 }, { target: 'wonderYou', at: 2.8 }], caption: 'top' },
    { text: 'And the bar at the bottom explains whatever the cursor rests on.', ring: 'status', caption: 'top' },
  ] },
  { id: 'pick', clip: { capture: 'main', from: 2675 }, lines: [
    { text: 'Picks go around the table, one player at a time. On your turn, your hand lifts up in the middle.', ring: 'hand', caption: 'top' },
    { text: 'Each card shows what it gives in the band across its top, and its cost below.', ring: 'hand', caption: 'top' },
    { text: 'Pick a card. The cursor starts on a good one.', ring: 'hand', caption: 'top' },
  ] },
  { id: 'act', clip: { capture: 'main', from: 3474 }, lines: [
    { text: 'Then choose what to do with it: build it into your city, set it under your wonder to raise the next stage, or sell it for three coins.', ring: [{ target: 'plays', for: 3.4 }, { target: 'wonderYou', at: 3.6, for: 2.4 }, { target: 'plays', at: 6.2 }], caption: 'top' },
    { text: 'To build, pay its cost with goods your city makes, or buy each good you lack from a neighbor for two coins.', ring: 'status', caption: 'top' },
    { text: 'A chain mark means a card you already built makes this one free.', ring: 'status', caption: 'top' },
    { text: 'You can never build a second copy of the same card.', caption: 'top' },
  ] },
  { id: 'pass', clip: { capture: 'main', from: 4897 }, lines: [
    { text: 'When everyone has picked, the hands pass on: to the left in ages one and three, and to the right in age two.', ring: 'topBar' },
    { text: 'Each pick takes effect at once, so the players after you see what you built, and can buy from it.', ring: 'topBar' },
    { text: 'The first to pick moves along one seat every round.', ring: 'topBar' },
    { text: 'Six picks make an age, and the last card of each hand is thrown away.', ring: 'topBar' },
  ] },
  { id: 'battle', clip: { capture: 'ending', from: 190, speed: 0.5 }, lines: [
    { text: 'At the end of each age, compare shields with both neighbors. Shields come from military cards.', ring: { target: 'battles', at: 0.6 } },
    { text: 'More shields wins one, three or five points, by the age. Fewer loses one.', ring: 'battles' },
  ] },
  { id: 'neutral', clip: { capture: 'main', from: 6000 }, lines: [
    { text: 'With two players, a neutral city sits between you. Each round, one of you also picks a card for it from the same hand.' },
    { text: 'Its marker changes hands every round, so you take turns choosing for it.' },
    { text: 'It fights and scores like a city, but it cannot win.' },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: 660 }, lines: [
    { text: 'After three ages, count up: civic cards, wonder stages, one point for every three coins, battles, trade cards and society cards.' },
    { text: 'Learning scores too: each symbol\'s count times itself, plus seven for every full set of three.' },
    { text: 'The most points wins, and a tie goes to more coins.', ring: 'results' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 3474 }, lines: [
    { text: 'A few tips. Every hand is face up, so watch what your neighbors need, and what you pass them.', ring: ['panelLeft', 'panelRight'] },
    { text: 'Goods you make save coins all game long, so build them early.', ring: 'cityYou' },
    { text: 'Selling a card you cannot use is never a waste. It brings three coins, and keeps it from a neighbor.', ring: 'plays' },
    { text: 'And raise your wonder steadily. Each stage scores points, and gives you more besides.', ring: 'wonderYou' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to build your city. Have fun!' },
  ] },
];
