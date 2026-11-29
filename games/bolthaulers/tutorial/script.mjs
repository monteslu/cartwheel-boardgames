// Bolt Haulers' tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'bolthaulers',
  title: 'Bolt Haulers',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f2d27a',
  tagline: 'Bolt a freighter together from scrap, then fly it through rocks and raiders.',
};

const LOG = ['bh.round', 'bh.phase', 'bh.turn', 'bh.busy', 'bh.ask', 'bh.flips', 'bh.knocks', 'bh.moves', 'bh.cursor', 'bh.held_kind',
  'bh.tiles', 'bh.lost', 'bh.credits', 'bh.paydays', 'bh.finished', 'bh.undos', 'bh.turns_pressed', 'bh.nopts', 'bh.opt_kind'];
const mine = (s) => s['bh.turn'] === 0 && !s['bh.busy'] && !s['bh.finished'];
const TG_LOCK = 8 + 4 * 35; // game.h: the Lock plaque's target

// Each scene's length in seconds (timing.json from tools/tutorial/tts.mjs): the person's presses below are timed to the
// narration with these, so a change to the narration means building the pad schedule again
const NARR = { goal: 8.587, table: 19.228, take: 9.597, bolt: 24.587, lock: 8.037, moons: 8.274 };
const sec = (base, s) => base + Math.round(s * 60);
// the opening scenes play one stretch of the capture: goal, table, take and bolt follow on from frame 10
const GOAL = 10, TABLE = sec(GOAL, NARR.goal), TAKE = sec(TABLE, NARR.table), BOLT = sec(TAKE, NARR.take), BUILD = sec(BOLT, NARR.bolt);

export const captures = {
  // A person (Kite) on one pad against a Normal computer crew (Heron). Round 1: Kite waits on the first pick through the
  // table's lines, hops the cursor along the yard, takes the thruster the cursor offers, puts it back and takes it
  // again, bolts it on where the see-through copy stands; then takes what the cursor offers each turn, locks when the
  // cursor offers Lock, lands on the moons the cursor offers, to round 1's payday.
  main: {
    app: 'bolthaulers',
    seed: 1,
    env: { BOLTHAULERS_SEATS: 'p,c1', BOLTHAULERS_SEED: '3' },
    log: LOG,
    frames: 8110,
    pad: [[1835,"left"],[1907,"left"],[1979,"right"],[2051,"right"],[2159,"south"],[2423,"east"],[2519,"south"],[3676,"south"],[3912,"south"],[3968,"south"],[4164,"south"],[4220,"south"],[4446,"south"],[4502,"south"],[4748,"south"],[4804,"south"],[5040,"south"],[5096,"south"],[5292,"south"],[5348,"south"],[5544,"south"],[5600,"south"],[5796,"south"],[5852,"south"],[6315,"south"],[6944,"south"],[7475,"south"]],
    expect: [
      { frame: 2300, state: { 'bh.phase': 1, 'bh.held_kind': 2 }, why: 'Kite holds the thruster over the hull' },
      { frame: 2480, state: { 'bh.phase': 0, 'bh.undos': 1 }, why: 'the thruster went back to the yard' },
      { frame: 3700, state: { 'bh.tiles': [2, 1, 0, 0] }, why: 'the thruster is bolted on' },
      { frame: 6100, state: { 'bh.cursor': 148 }, why: 'the cursor offers Lock' },
      { frame: 8110, state: { 'bh.round': 1, 'bh.credits': [8, 12, 0, 0], 'bh.knocks': 2 }, why: "round 1's payday: Kite 8 credits, Heron 12" },
    ],
    shots: [],
    async build(play) {
      const frame = async () => (await play.state())['cw.frame'];
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 0, { every: 2, what: 'the first pick' });
      await play.until(GOAL); await play.mark('scene goal');
      await play.until(TABLE); await play.mark('scene table');
      await play.until(TAKE); await play.mark('scene take');
      for (const [t, b] of [[2.6, 'left'], [3.8, 'left'], [5.0, 'right'], [6.2, 'right']]) await play.tapAt(sec(TAKE, t), b);
      await play.tapAt(sec(TAKE, 8.0), 'south');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 1, { every: 2, what: 'the place' });
      await play.until(BOLT); await play.mark('scene bolt');
      await play.tapAt(sec(BOLT, 2.8), 'east');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 0, { every: 2, what: 'the tile back in the yard' });
      await play.tapAt(sec(BOLT, 4.4), 'south');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 1, { every: 2, what: 'the place again' });
      await play.tapAt(sec(BOLT, NARR.bolt - 0.9), 'south');
      await play.mark('bolted');
      // the build: Kite takes what the cursor offers a little after each turn comes, until it offers Lock
      let L0 = 0;
      for (let n = 0; n < 60; n++) {
        const s = await play.waitFor((x) => mine(x), { every: 5, limit: 12000, what: "Kite's turn" });
        if (s['bh.phase'] === 0 && s['bh.cursor'] === TG_LOCK) { L0 = s['cw.frame']; break; }
        await play.tapAt(s['cw.frame'] + 40, 'south');
      }
      if (!L0) throw new Error('the cursor never offered Lock');
      await play.mark('scene lock');
      await play.tapAt(sec(L0, 5.2), 'south');
      await play.mark('locked');
      // the flight: card flips as the view shows them; Kite lands where the cursor offers
      const flip = async (n) => { await play.waitFor((x) => x['bh.flips'] >= n, { every: 2, limit: 12000, what: `card ${n}` }); await play.mark(`flip ${n}`); return frame(); };
      await flip(1);
      const F2 = await flip(2);
      await play.waitFor((x) => mine(x) && x['bh.phase'] === 4, { every: 2, what: "Kite's first moon choice" });
      await play.mark('moon choice');
      await play.tapAt(Math.max(sec(F2, 5.4), (await frame()) + 30), 'south');
      await play.mark('landed');
      for (let n = 0; n < 8; n++) {
        const s = await play.waitFor((x) => (mine(x) && x['bh.phase'] === 4) || x['bh.round'] >= 1, { every: 5, limit: 12000, what: 'a choice or the payday' });
        if (s['bh.round'] >= 1) break;
        await play.mark(`choice ask ${s['bh.ask']}`);
        await play.tapAt(s['cw.frame'] + 50, 'south');
      }
      await play.waitFor((x) => x['bh.paydays'] >= 1, { every: 2, limit: 12000, what: 'the payday' });
      await play.mark('payday');
      await play.wait(482);
      await play.mark('end');
    },
  },
  // The rest of the same game, quickly (the test switch for short pacing): Kite takes what the cursor offers a moment
  // after each choice comes, through rounds 2 and 3 to the final payday and the winner
  ending: {
    app: 'bolthaulers',
    seed: 1,
    env: { BOLTHAULERS_SEATS: 'p,c1', BOLTHAULERS_SEED: '3', BOLTHAULERS_FAST: '1' },
    log: LOG,
    frames: 5821,
    pad: [[22,"south"],[53,"south"],[116,"south"],[147,"south"],[198,"south"],[229,"south"],[288,"south"],[319,"south"],[382,"south"],[413,"south"],[476,"south"],[507,"south"],[558,"south"],[589,"south"],[640,"south"],[671,"south"],[722,"south"],[753,"south"],[808,"south"],[939,"south"],[1078,"south"],[1261,"south"],[1292,"south"],[1347,"south"],[1378,"south"],[1437,"south"],[1468,"south"],[1523,"south"],[1554,"south"],[1605,"south"],[1636,"south"],[1691,"south"],[1722,"south"],[1773,"south"],[1804,"south"],[1855,"south"],[1886,"south"],[1945,"south"],[1976,"south"],[2027,"south"],[2058,"south"],[2109,"south"],[2140,"south"],[2191,"south"],[2222,"south"],[2273,"south"],[2304,"south"],[2355,"south"],[2386,"south"],[2441,"south"],[2472,"south"],[2523,"south"],[2554,"south"],[2613,"south"],[2644,"south"],[2919,"south"],[2950,"south"],[3009,"south"],[3040,"south"],[3095,"south"],[3126,"south"],[3181,"south"],[3212,"south"],[3275,"south"],[3306,"south"],[3357,"south"],[3388,"south"],[3447,"south"],[3478,"south"],[3529,"south"],[3560,"south"],[3623,"south"],[3654,"south"],[3705,"south"],[3736,"south"],[3787,"south"],[3818,"south"],[3869,"south"],[3900,"south"],[3951,"south"],[3982,"south"],[4033,"south"],[4064,"south"],[4123,"south"],[4154,"south"],[4217,"south"],[4248,"south"],[4299,"south"],[4330,"south"],[4389,"south"],[4420,"south"],[4483,"south"],[4514,"south"],[4577,"south"],[4608,"south"],[4659,"south"],[4690,"south"],[4753,"south"],[4784,"south"],[4835,"south"],[4866,"south"],[4917,"south"],[4948,"south"],[4999,"south"],[5030,"south"],[5081,"south"],[5112,"south"],[5207,"south"],[5326,"south"]],
    expect: [{ frame: 5821, state: { 'bh.finished': 1, 'bh.credits': [32, 20, 0, 0] }, why: 'Kite wins with 32 credits to 20' }],
    shots: [],
    async build(play) {
      let round = 0, flips = 0;
      for (let n = 0; n < 400; n++) {
        const s = await play.waitFor((x) => mine(x) || x['bh.finished'], { every: 4, limit: 12000, what: "Kite's turn or the end" });
        if (s['bh.round'] !== round) { round = s['bh.round']; await play.mark(`round ${round + 1}`); }
        if (s['bh.flips'] !== flips) { flips = s['bh.flips']; await play.mark(`flips ${flips}`); }
        if (s['bh.finished']) break;
        await play.tapAt(s['cw.frame'] + 20, 'south');
      }
      await play.waitFor((x) => x['bh.finished'] && !x['bh.busy'], { every: 5, limit: 6000, what: 'the winner' });
      await play.mark('winner');
      await play.wait(240);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts stay put (two crews)
export const targets = {
  roundLine: { box: [10, 4, 560, 44] },        // "Round 1 of 3: build"
  hullKey: { box: [10, 52, 980, 48] },         // the key: thrust, firepower, crew, cargo space, open clamps
  prompt: { box: [600, 112, 720, 52] },        // the prompt line under the key
  route: { box: [70, 230, 1780, 80] },         // the route strip, Start to Market
  yard: { box: [555, 335, 810, 130] },
  tilePanel: { box: [1380, 308, 530, 150] },   // the panel naming the tile under the cursor
  card: { box: [755, 292, 410, 210] },         // the route card in play
  cardPanel: { box: [1170, 308, 730, 240] },   // the card's lines in plain words
  hullKite: { box: [380, 556, 545, 352] },
  hullHeron: { box: [995, 556, 548, 352] },
  panelKite: { box: [400, 915, 498, 96] },
  panelHeron: { box: [1024, 915, 497, 96] },
  scrap: { box: [500, 518, 125, 44] },
  moons: { box: [598, 512, 724, 60] },          // the choices under the card
  lock: { box: [610, 520, 175, 46] },           // the Lock hull plaque
  payday: { box: [480, 172, 960, 250] },
  payFinish: { box: [772, 240, 118, 136] },
  payTidy: { box: [892, 240, 118, 136] },
  payCargo: { box: [1012, 240, 118, 136] },
  payLost: { box: [1137, 240, 118, 136] },
  winner: { box: [555, 430, 810, 120] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: "Let's haul some cargo in Bolt Haulers." },
    { text: 'You run a salvage crew. Bolt a space freighter together from scrap, fly it down a risky route, and sell your cargo at the far end.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: GOAL }, lines: [
    { text: 'There are three rounds. Each one has a build, a flight, and a payday. The crew with the most credits after round three wins.', ring: 'roundLine' },
  ] },
  { id: 'table', clip: { capture: 'main', from: TABLE }, lines: [
    { text: 'This is the dock. Your hull is on the left, with its cockpit already in place. Your rival builds beside you.', ring: [{ target: 'hullKite', for: 4.2 }, { target: 'hullHeron', at: 4.6 }] },
    { text: 'The tiles in the middle are the yard. Along the top is the route, from the start to the market.', ring: [{ target: 'yard', for: 2.8 }, { target: 'route', at: 3.0 }] },
    { text: 'The panel under each hull counts its thrust, firepower, crew, cargo space, and open clamps.', ring: ['panelKite', { target: 'panelHeron', at: 2.0 }], caption: 'top' },
  ] },
  { id: 'take', clip: { capture: 'main', from: TAKE }, lines: [
    { text: 'On your turn, take one tile from the yard. As you move along it, the panel on the right says what each tile does.', ring: ['yard', { target: 'tilePanel', at: 3.5 }] },
    { text: 'We take a thruster.', ring: 'prompt' },
  ] },
  { id: 'bolt', clip: { capture: 'main', from: BOLT }, lines: [
    { text: 'A see-through copy shows where it will go on your hull. You can turn most tiles, or put one back and pick again.', ring: 'prompt', zoom: { target: 'hullKite', scale: 1.35, at: 2.0 } },
    { text: 'Tiles have gold clamps on some edges. Where two tiles touch, a clamp must meet a clamp, and a plain edge must meet a plain edge.', zoom: { target: 'hullKite', scale: 1.6 } },
    { text: 'A thruster always points its nozzle to the back, and the space behind it stays empty.', zoom: { target: 'hullKite', scale: 1.6 } },
    { text: 'If a tile fits nowhere, you can throw it on the scrap pile.', ring: 'scrap' },
  ] },
  { id: 'build', clip: { capture: 'main', from: BUILD, to: 6003, fit: true }, lines: [
    { text: 'Then your rival takes a turn, and you go back and forth.' },
    { text: 'Thrusters move you along the route. A cannon fights off raiders and shoots down big rocks.' },
    { text: 'Bunks carry crew, cargo holds carry goods to sell, and batteries power twin parts and deflectors.' },
  ] },
  { id: 'lock', clip: { capture: 'main', from: 6003, to: 6318 }, lines: [
    { text: 'Once your hull has a thruster and enough tiles, you can lock it. The first crew to lock flies first and starts ahead.', ring: ['prompt', { target: 'lock', at: 2.5 }] },
  ] },
  { id: 'launch', clip: { capture: 'main', from: 6320, to: 6398 }, lines: [
    { text: 'Now it is time to fly. Route cards come up one at a time, and the crews meet each one in flight order.' },
    { text: 'On a clear lane, every hauler moves ahead by its thrust. The one furthest along at the end gets the biggest finish bonus.', ring: 'route' },
  ] },
  { id: 'rocks', clip: { capture: 'main', from: 6402, to: 6616, speed: 0.5 }, lines: [
    { text: 'Rocks fly in down a line rolled on two dice. A small rock bounces off a plain edge, but it knocks off a tile that shows it an open clamp.', ring: ['card', { target: 'cardPanel', at: 2.5 }] },
    { text: 'A big boulder knocks off the first tile it hits, unless a cannon on that line points at it and shoots it down.' },
    { text: 'When a tile comes off, anything no longer joined to your cockpit drifts away too.' },
  ] },
  { id: 'moons', clip: { capture: 'main', from: 6616 }, lines: [
    { text: 'Moons let you fill your cargo holds, but landing costs you days on the route.', ring: ['card', { target: 'moons', at: 2.0 }] },
    { text: 'We land on a moon and load its cargo.', ring: 'hullKite' },
  ] },
  { id: 'raiders', clip: { capture: 'main', from: 7100, to: 7650 }, lines: [
    { text: 'Raiders test your firepower. Beat them for a bounty. Lose, and they shoot at you, just like rocks.', ring: ['card', 'cardPanel'] },
    { text: 'Depots and hulks trade crew for cargo or credits, and fog costs a day for every open clamp.' },
  ] },
  { id: 'payday', clip: { capture: 'main', from: 7730, to: 7850 }, lines: [
    { text: 'After the last card comes payday. You earn credits for your place in the race, for the tidiest ship, the one with the fewest open clamps, and for the cargo you sell.',
      ring: [{ target: 'payFinish', at: 3.0, for: 1.8 }, { target: 'payTidy', at: 4.9, for: 2.8 }, { target: 'payCargo', at: 7.9 }] },
    { text: 'And you lose one credit for every tile you lost.', ring: 'payLost' },
  ] },
  { id: 'later', clip: { capture: 'ending', from: 1300, to: 2490, fit: true }, lines: [
    { text: 'Rounds two and three give you a bigger frame to fill, and they pay more.', ring: 'hullKite' },
  ] },
  { id: 'gameover', clip: { capture: 'ending', from: 5560, to: 5660 }, lines: [
    { text: 'After round three, the crew with the most credits wins.', ring: 'winner' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: 5040, to: 5060 }, lines: [
    { text: 'A few tips. Keep your open clamps few. Rocks and fog punish them, and the tidiest hull gets paid.', ring: 'panelKite', caption: 'top' },
    { text: 'And put a cannon up front. Most rocks and raiders come from the front.', ring: 'hullKite' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now go bolt something together. Have fun!' },
  ] },
];
