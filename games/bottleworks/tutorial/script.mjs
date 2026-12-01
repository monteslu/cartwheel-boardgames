// Bottleworks' tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'bottleworks',
  title: 'Bottleworks',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#2fa39c',
  tagline: 'Run a soda works for five rounds while the power price climbs. The most cash wins.',
};

const LOG = ['bw.phase', 'bw.round', 'bw.turn', 'bw.help', 'bw.price', 'bw.nmarket', 'bw.cash', 'bw.bottle', 'bw.store', 'bw.power',
  'bw.free', 'bw.temps', 'bw.tile', 'bw.kept', 'bw.placed', 'bw.decisions', 'bw.pad_moves', 'bw.cpu_moves', 'bw.pad_kinds', 'bw.winner',
  'bw.games_done'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 15.68, at: [0.6, 6.87, 10.64] },
  table: { dur: 27.28, at: [0.6, 9.27, 12.65, 17.43, 23.84] },
  order: { dur: 22.4, at: [0.6, 7.08, 13.78, 19.19] },
  market: { dur: 18.49, at: [0.6, 7.67, 14.21] },
  build: { dur: 17.23, at: [0.6, 7.36, 10.9] },
  hire: { dur: 10.91, at: [0.6, 6.31] },
  shift: { dur: 17.93, at: [0.6, 5.1, 12.45, 15.6] },
};
const fr = (s) => Math.round(s * 60);

// the rules' phases (rules.h) and the moves a person makes (bw.pad_kinds index)
const PH = { pick: 2, bid: 3, pledge: 4, market: 5, extra: 6, build: 7, place: 8, hire: 9, run: 10, power: 11, over: 12 };
const mine = (s) => s['bw.turn'] === 0 && !s['bw.help'] && s['bw.ntargets'] > 0 && s['bw.phase'] !== PH.over;
const FRAMES = 10200;
const ENDF = 4200; // the ending capture: five rounds with the computer at its fast pace, then the results card
const HIRE = 13; // bw.tkind of a hire plate (game.c BW_KIND_KEYS)

/** walk the cursor with the d-pad to target t, toward it on the screen (bw.tpx), one press every few frames */
async function walkTo(play, t) {
  const tried = new Set();
  for (let n = 0; n < 20; n++) {
    const s = await play.state(), cur = s['bw.cursor'];
    if (cur === t) return;
    const dx = s['bw.tpx'][2 * t] - s['bw.tpx'][2 * cur], dy = s['bw.tpx'][2 * t + 1] - s['bw.tpx'][2 * cur + 1];
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[0];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 8, settle: 6 });
  }
  throw new Error(`build: the cursor never reached target ${t}`);
}

/** one scene's steps: a failure marks the scene missed and the build carries on */
async function scene(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
/**
 * One part of round 1: the scene starts once the game is in one of its phases (and not before `notBefore`); the
 * person's first choice in it waits until the narration's last line, the rest follow a second apart; it ends when the
 * game leaves those phases. Returns the frame the scene started.
 */
async function part(play, name, phases, dur, notBefore = 0) {
  const lo = Math.min(...phases);
  await play.waitFor((x) => x['bw.round'] > 1 || x['bw.phase'] >= lo, { every: 2, what: `the ${name} part`, limit: 4000 });
  if ((await play.now()) < notBefore) await play.until(notBefore);
  const S = await play.now();
  await play.mark(`scene ${name}`);
  let first = true;
  for (let n = 0; n < 40; n++) {
    const s = await play.waitFor((x) => x['bw.round'] > 1 || !phases.includes(x['bw.phase']) || mine(x), { every: 2, what: `a choice in ${name}`, limit: 3000 });
    if (s['bw.round'] > 1 || !phases.includes(s['bw.phase'])) return S;
    await play.wait(4);
    if (!mine(await play.state())) continue; // the turn was passing on
    const want = first ? S + fr(dur - 2.6) : (await play.now()) + 50;
    first = false;
    const now = await play.now();
    if (want - 4 > now) await play.until(want - 4);
    await play.tap('south', { after: 4, settle: 12 });
  }
  return S;
}

export const captures = {
  // One person (Cherry) on one pad against a Normal computer works (Blueberry), seed 32: the how-to-play card read
  // over the goal scene, then round 1 part by part. In each part the person waits on the narration, then takes the
  // choice the cursor starts on (the game's suggestion) for every choice that part brings, except the hire: she ends
  // the order part on tile 8 (a discount of three) with cash left for a temp, so she hires one for four. Seed 32 was
  // picked with a headless run of the rules and the computer (several search seeds): that hire is open in each. The
  // round pays, and round 2 begins.
  main: {
    app: 'bottleworks',
    seed: 1,
    env: { BOTTLEWORKS_SEATS: 'p,c1', BOTTLEWORKS_SEED: '32' },
    log: LOG,
    frames: FRAMES,
    pad: [[919, 'south'], [3770, 'south'], [3839, 'south'], [3944, 'south'], [4013, 'south'], [4981, 'south'], [5050, 'south'], [5119, 'south'], [5579, 'south'], [5648, 'south'], [5717, 'south'], [6534, 'right'], [6706, 'south'], [7746, 'south']],
    expect: [
      { frame: 120, state: { 'bw.help': 1, 'bw.round': 1 }, why: 'the how-to-play card' },
      { frame: FRAMES, state: { 'bw.round': (v) => v >= 2, 'bw.pad_kinds': (v) => v[5] >= 1 && v[14] >= 1, 'bw.cash': (v) => v[0] !== 18 }, why: 'round 1 played through: tiles to market, a shift run, the works paid' },
      { frame: FRAMES, state: { 'bw.pad_kinds': (v) => v[HIRE] >= 1 }, why: 'Cherry hired a temp from the pad' },
    ],
    shots: Array.from({ length: 22 }, (_, k) => 200 + 460 * k),
    async build(play) {
      let G = 0;
      // the how-to-play card opens with the match: the goal scene runs over it, and confirm closes it as the scene ends
      await scene(play, 'goal', async () => {
        G = (await play.waitFor((x) => x['bw.help'] === 1, { every: 2, what: 'the how-to-play card', limit: 300 }))['cw.frame'];
      });
      await play.mark('scene goal');
      await scene(play, 'card', async () => { await play.until(G + fr(T.goal.dur - 0.5)); await play.tap('south', { after: 4, settle: 6 }); });
      const TB = G + fr(T.goal.dur);
      await play.until(TB); await play.mark('scene table');
      let S = TB + fr(T.table.dur);
      await scene(play, 'order', async () => { S = await part(play, 'order', [PH.pick, PH.bid, PH.pledge], T.order.dur, S); });
      await scene(play, 'market', async () => { S = await part(play, 'market', [PH.market, PH.extra], T.market.dur, S + fr(T.order.dur)); });
      // build: Blueberry (order tile 1) builds and hires first, then Cherry takes the suggestion for each choice (in
      // seed 32: a bottler, set in a bay, then done building), and her hire decision comes up
      await scene(play, 'build', async () => {
        await play.waitFor((x) => x['bw.round'] > 1 || x['bw.phase'] >= PH.build, { every: 2, what: 'the build part', limit: 4000 });
        if ((await play.now()) < S + fr(T.market.dur)) await play.until(S + fr(T.market.dur));
        S = await play.now();
        await play.mark('scene build');
        let first = true;
        for (let n = 0; n < 12; n++) {
          const s = await play.waitFor((x) => x['bw.round'] > 1 || mine(x), { every: 2, what: 'a choice in build', limit: 3000 });
          if (s['bw.round'] > 1) throw new Error('build: round 1 ended before Cherry hired');
          if (s['bw.phase'] === PH.hire) return;
          await play.wait(4);
          if (!mine(await play.state())) continue;
          const want = first ? S + fr(T.build.at[1]) : (await play.now()) + 50;
          first = false;
          if (want - 4 > (await play.now())) await play.until(want - 4);
          await play.tap('south', { after: 4, settle: 12 });
        }
        throw new Error('build: no hire decision for Cherry');
      });
      // hire: Cherry's order tile 8 takes three off the price, so a temp costs four; she walks to Hire 1 and takes it
      await scene(play, 'hire', async () => {
        await play.waitFor((x) => mine(x) && x['bw.phase'] === PH.hire, { every: 2, what: "Cherry's hire decision", limit: 600 });
        if ((await play.now()) < S + fr(T.build.dur)) await play.until(S + fr(T.build.dur));
        S = await play.now();
        await play.mark('scene hire');
        const s = await play.state();
        const plates = s['bw.tkind'].map((k, t) => (k === HIRE ? t : -1)).filter((t) => t >= 0);
        if (plates.length < 2) throw new Error(`build: no temp she can pay for (cash ${s['bw.cash'][0]})`);
        await play.until(S + fr(T.hire.at[1] - 0.4));
        await walkTo(play, plates[1]);
        await play.tapAt(S + fr(T.hire.at[1] + 2.6), 'south', { settle: 12 });
        await play.waitFor((x) => x['bw.pad_kinds'][HIRE] >= 1, { every: 2, what: 'the hire', limit: 120 });
        await play.mark('hired');
      });
      await scene(play, 'shift', async () => { S = await part(play, 'shift', [PH.run], T.shift.dur, S + fr(T.hire.dur)); });
      // the power tile and the pay: round 2 begins
      await scene(play, 'pay', async () => {
        await play.waitFor((x) => x['bw.phase'] === PH.power || x['bw.round'] > 1, { every: 2, what: 'the power tile', limit: 2000 });
        await play.mark('power');
        await play.waitFor((x) => x['bw.round'] > 1, { every: 2, what: 'round 2', limit: 2000 });
        await play.mark('round 2');
        await play.wait(600);
      });
      await play.mark('end');
    },
  },
  // Another match (seed 11) to its end with short waits (no how-to-play card): the person confirms what the cursor
  // offers every few frames, the computer plays its own way; the fifth round pays double and the results card shows,
  // the person ahead (186 to 145 when built).
  ending: {
    app: 'bottleworks',
    seed: 1,
    env: { BOTTLEWORKS_SEATS: 'p,c1', BOTTLEWORKS_SEED: '11', BOTTLEWORKS_FAST: '1', BOTTLEWORKS_HELP: '0' },
    log: LOG,
    frames: ENDF,
    pad: [[48, 'south'], [97, 'south'], [146, 'south'], [195, 'south'], [244, 'south'], [298, 'south'], [347, 'south'], [396, 'south'], [456, 'south'], [505, 'south'], [554, 'south'], [603, 'south'], [652, 'south'], [701, 'south'], [750, 'south'], [799, 'south'], [878, 'south'], [927, 'south'], [976, 'south'], [1025, 'south'], [1074, 'south'], [1123, 'south'], [1172, 'south'], [1221, 'south'], [1283, 'south'], [1333, 'south'], [1382, 'south'], [1431, 'south'], [1480, 'south'], [1529, 'south'], [1578, 'south'], [1629, 'south'], [1678, 'south'], [1727, 'south'], [1776, 'south'], [1825, 'south'], [1874, 'south'], [1923, 'south'], [1972, 'south'], [2021, 'south'], [2070, 'south'], [2119, 'south'], [2168, 'south'], [2217, 'south'], [2266, 'south'], [2315, 'south'], [2364, 'south'], [2413, 'south'], [2462, 'south'], [2511, 'south'], [2560, 'south'], [2609, 'south'], [2659, 'south'], [2709, 'south'], [2758, 'south'], [2811, 'south'], [2860, 'south'], [2909, 'south'], [2958, 'south'], [3007, 'south'], [3077, 'south'], [3126, 'south'], [3175, 'south'], [3224, 'south'], [3273, 'south'], [3322, 'south'], [3371, 'south']],
    expect: [
      { frame: ENDF, state: { 'bw.phase': PH.over, 'bw.games_done': 1, 'bw.winner': (v) => v === 0 || v === 1 }, why: 'five rounds played, a winner' },
      { frame: ENDF, state: { 'bw.cash': (v) => v[0] > v[1] }, why: 'the person ends ahead, not a computer blowout' },
    ],
    shots: [600, 1000, 1400, ENDF - 300, ENDF - 60],
    async build(play) {
      // presses only while the person is to choose (a press as the turn passes would land in one run and not another),
      // each 40 frames into that choice (the recording's input lands a little later than the replay's), the cursor's sensible default confirmed
      for (;;) {
        const s = await play.waitFor((x) => mine(x) || x['bw.phase'] === PH.over || x['bw.games_done'] > 0, { every: 1, limit: 3000, what: 'the person to choose, or the end' });
        if (s['bw.round'] === 5 && !play.r5) { play.r5 = true; await play.mark('round 5'); }
        if (s['bw.phase'] === PH.over || s['bw.games_done'] > 0) break;
        await play.tap('south', { after: 40, settle: 6 });
      }
      await play.mark('over');
      await play.until(ENDF);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame (the camera stays put). Laid out for two works; measured from the GPU job's
// shots (main 1120, 4800, 6640; ending 1200).
export const targets = {
  helpCard: { box: [226, 72, 1468, 936] },
  panels: { box: [402, 4, 1118, 194] },
  panelCherry: { box: [402, 4, 554, 194] },
  panelBlueberry: { box: [964, 4, 556, 194] },
  powerTrack: { box: [162, 228, 330, 104] },  // the power price track, top left
  supply: { box: [490, 222, 498, 116] },      // the six supply columns
  orderTiles: { box: [996, 246, 370, 70] },   // the drawn order tiles
  belt: { box: [322, 330, 940, 88] },         // the market belt
  floors: { box: [404, 538, 1112, 380] },
  floorCherry: { box: [404, 538, 554, 380] },
  roundBox: { box: [8, 946, 420, 120] },      // the round and the power price
  status: { box: [530, 940, 860, 136] },      // what is happening and the prompt
  results: { box: [496, 266, 928, 342] },
};

// Clips: game frames of the captures (out/tutorial/bottleworks/<capture>-built.json marks; set after the GPU job).
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'You run a soda bottling works for five rounds. The most cash at the end wins.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 10 }, lines: [
    { text: 'Each round, your works earns ten for every batch it can both bottle and store, less the power it uses.', ring: 'helpCard' },
    { text: 'The power price keeps rising, and the last round pays double.', ring: 'helpCard' },
    { text: 'Two to four can play. Here, one person plays against a computer works.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 950 }, lines: [
    { text: 'Each works has a panel at the top, with its money and three meters: how much it bottles, how many crates it can store, and the power it draws.', ring: 'panelCherry', caption: 'bottom' },
    { text: 'Below them, how many crew are free, and its order tile.', ring: 'panelCherry', caption: 'bottom' },
    { text: 'Crew standing beside your works are free. Crew in the canteen run the machines.', ring: 'floorCherry' },
    { text: 'Your floor is at the bottom, with bays for machines. Above it are the supply columns and the market belt.', ring: [{ target: 'floorCherry', for: 3.4 }, { target: 'supply', at: 3.6, for: 1.8 }, { target: 'belt', at: 5.4 }] },
    { text: 'The round and the power price are down in the corner.', ring: ['roundBox', 'powerTrack'], caption: 'top' },
  ] },
  { id: 'order', clip: { capture: 'main', from: 2582 }, lines: [
    { text: 'Each round has five parts. First, the order. Order tiles are drawn, and you bid free crew for them.', ring: 'orderTiles' },
    { text: 'Lower numbers act first for the rest of the round. Tiles numbered four or more give a discount on every buy.', ring: 'status', caption: 'top' },
    { text: 'You always keep one crew back from a bid, and the crew you bid wait on the tile until the shift.', ring: 'panelCherry', caption: 'bottom' },
    { text: 'The last player takes the last tile for nothing.', ring: 'status', caption: 'top' },
  ] },
  { id: 'market', clip: { capture: 'main', from: 4028 }, lines: [
    { text: 'Second, the market. In order, you bring one tile to the belt for every free crew: the cheapest tile of any column.', ring: 'supply' },
    { text: 'The columns hold crate racks, bottlers, robot arms, crew bots, control desks and power savers.', ring: 'supply' },
    { text: 'In the first round, three spare tiles wait on the belt as well.', ring: 'belt' },
  ] },
  { id: 'build', clip: { capture: 'main', from: 5137 }, lines: [
    { text: 'Third, build. Each free crew buys one tile from the belt, to set in an empty bay, or to keep for later.', ring: [{ target: 'belt', for: 3.0 }, { target: 'floorCherry', at: 3.2 }] },
    { text: 'A crew can also tear down a tile you no longer want.', ring: 'floorCherry' },
    { text: 'A tile you kept goes into a bay later for no crew at all. The last two bays cost ten to open.', ring: 'floorCherry' },
  ] },
  { id: 'hire', clip: { capture: 'main', from: 6171 }, lines: [
    { text: 'Then you may take on up to two temps for next round. Each one costs seven, less your discount.', ring: 'panelCherry', caption: 'bottom' },
    { text: 'Cherry\'s order tile takes three off, so she hires one temp for four.', ring: 'status', caption: 'top' },
  ] },
  { id: 'shift', clip: { capture: 'main', from: 6826 }, lines: [
    { text: 'Fourth, the shift. Your crew come home, and you choose which machines run.', ring: 'floorCherry' },
    { text: 'Each running bottler needs its crew. A robot runs only beside a running bottler, and one crew always stays free.', ring: 'floorCherry' },
    { text: 'Crew bots and the control desk cut the crew you need.', ring: 'floorCherry' },
    { text: 'Then the power price goes up.', ring: ['roundBox', 'powerTrack'], caption: 'top' },
  ] },
  { id: 'pay', clip: { capture: 'main', from: 7720 }, lines: [
    { text: 'Fifth, the pay. Ten for each batch you can both bottle and store, less your power times the price.', ring: 'panels', caption: 'bottom' },
    { text: 'Then the next round begins, with new order tiles.', ring: 'orderTiles' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 3300 }, lines: [
    { text: 'After five rounds, the last one paying double, the most cash wins. A tie goes to the bigger last pay.', ring: 'results' },
    { text: 'The results card shows how much money each works has, and its last pay.', ring: 'results' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 8400 }, lines: [
    { text: 'A few tips. Keep bottling and storing even: a batch you cannot store pays nothing.', ring: 'panelCherry', caption: 'bottom' },
    { text: 'Watch the power you draw. Savers pay off more and more as the price climbs.', ring: 'roundBox', caption: 'top' },
    { text: 'Robot arms add batches without more crew, but they draw power too.', ring: 'floorCherry' },
    { text: 'Bid for a low order tile when the belt has something you need, so you buy before anyone else.', ring: 'belt' },
    { text: 'And the cursor always starts on a sensible choice, so when in doubt, take it.' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to run your works. Have fun!' },
  ] },
];
