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
  'bh.tiles', 'bh.lost', 'bh.credits', 'bh.paydays', 'bh.finished', 'bh.undos', 'bh.turns_pressed', 'bh.nopts', 'bh.opt_kind',
  'bh.rocks_shown', 'bh.debris_shown'];
const mine = (s) => s['bh.turn'] === 0 && !s['bh.busy'] && !s['bh.finished'];
const TG_LOCK = 8 + 4 * 35; // game.h: the Lock plaque's target
const lockOffered = (s) => ((s['bh.enabled'] || [])[TG_LOCK >> 5] >> (TG_LOCK & 31)) & 1;
// Kite locks the hull at the start of its eleventh build turn (ten tiles bolted on): it locks first, so it flies first.
// This seed's round 1 then turns up every kind of card the narration names: a clear lane, moons, raiders, a rock
// squall with a boulder that Kite's cannon shoots down, fog and a drifting hulk.
const LOCK_TURN = 10;
const SEED = '6271';

// Each scene's length in seconds (timing.json from tools/tutorial/tts.mjs): the person's presses below are timed to the
// narration with these, so a change to the narration means building the pad schedule again
// (the table scene's line about the panels now says beside, 0.15 s longer: its clip holds its last frame that long)
const NARR = { goal: 8.587, table: 19.228, take: 9.597, bolt: 24.587, lock: 8.037, moons: 5.72, hulk: 6.99 };
const sec = (base, s) => base + Math.round(s * 60);
// the opening scenes play one stretch of the capture: goal, table, take and bolt follow on from frame 10
const GOAL = 10, TABLE = sec(GOAL, NARR.goal), TAKE = sec(TABLE, NARR.table), BOLT = sec(TAKE, NARR.take), BUILD = sec(BOLT, NARR.bolt);

/** the cursor walked onto the Lock plaque (each hop toward it on the picture, from the targets' screen points), then
 * pressed at frame `at` */
async function lock(play, at) {
  const tried = [];
  for (let n = 0; n < 10; n++) {
    const s = await play.state();
    const cur = s['bh.cursor'], px = s['bh.target_px'];
    if (cur === TG_LOCK) break;
    const dx = px[2 * TG_LOCK] - px[2 * cur], dy = px[2 * TG_LOCK + 1] - px[2 * cur + 1];
    const dir = Math.abs(dy) >= Math.abs(dx) * (n % 2 ? 3 : 0.5) ? (dy > 0 ? 'down' : 'up') : dx > 0 ? 'right' : 'left';
    tried.push(`${cur}:${dir}`);
    await play.tapAt(Math.max(at - 90 + n * 20, s['cw.frame'] + 4), dir, { settle: 10 });
  }
  const s = await play.state();
  if (s['bh.cursor'] !== TG_LOCK) throw new Error(`the cursor never reached the Lock plaque (on ${s['bh.cursor']}, hops ${tried.join(' ')}, lock at ${s['bh.target_px'].slice(2 * TG_LOCK, 2 * TG_LOCK + 2)}, enabled ${s['bh.enabled']})`);
  await play.tapAt(Math.max(at, s['cw.frame'] + 20), 'south');
}

/** Kite's build: what the cursor offers at each turn, until its eleventh turn, when it locks. `gap`: frames after the
 * turn comes before Kite presses; `onLock(frame)` times the lock */
async function buildTurns(play, { gap, onLock }) {
  let turn = 1; // the thruster of the opening is turn 0
  for (let n = 0; n < 80; n++) {
    const s = await play.waitFor((x) => mine(x) || x['bh.phase'] >= 3, { every: 5, limit: 12000, what: "Kite's build turn" });
    if (s['bh.phase'] >= 3) return; // the build is over (both hulls locked)
    if (s['bh.phase'] === 0) {
      if (turn >= LOCK_TURN && lockOffered(s)) { await onLock(s['cw.frame']); return; }
      turn++;
    }
    await play.tapAt(s['cw.frame'] + gap, 'south');
  }
  throw new Error('the build never ended');
}

export const captures = {
  // A person (Kite) on one pad against a Normal computer crew (Heron). Round 1: Kite waits on the first pick through the
  // table's lines, hops the cursor along the yard, takes the thruster the cursor offers, puts it back and takes it
  // again, bolts it on where the see-through copy stands; then takes what the cursor offers each turn and locks on its
  // eleventh turn; in flight it takes what the cursor offers at each choice, slowly, to round 1's payday.
  main: {
    app: 'bolthaulers',
    seed: 1,
    env: { BOLTHAULERS_SEATS: 'p,c1', BOLTHAULERS_SEED: SEED },
    log: LOG,
    frames: 8805,
    pad: [[1835, 'left'], [1907, 'left'], [1979, 'right'], [2051, 'right'], [2159, 'south'], [2423, 'east'], [2519, 'south'], [3676, 'south'], [3897, 'south'], [3953, 'south'], [4174, 'south'], [4230, 'south'], [4426, 'south'], [4482, 'south'], [4728, 'south'], [4784, 'south'], [5020, 'south'], [5076, 'south'], [5312, 'south'], [5368, 'south'], [5619, 'south'], [5675, 'south'], [5861, 'south'], [5917, 'south'], [6103, 'south'], [6159, 'south'], [6527, 'left'], [6547, 'left'], [6567, 'down'], [6617, 'south'], [7280, 'south'], [8312, 'south']],
    expect: [
      { frame: 2300, state: { 'bh.phase': 1, 'bh.held_kind': 2 }, why: 'Kite holds the thruster over the hull' },
      { frame: 2700, state: { 'bh.undos': 1 }, why: 'the thruster went back to the yard once' },
      { frame: 3700, state: { 'bh.tiles': [2, 1, 0, 0] }, why: 'the thruster is bolted on' },
      { frame: 6700, state: { 'bh.tiles': [8, 10, 0, 0] }, why: 'Kite locked with eight tiles' },
      { frame: 6900, state: { 'bh.phase': (p) => p >= 3 && p <= 5 }, why: 'the flight is under way' },
      { frame: 7000, state: { 'bh.turn': 0, 'bh.ask': 5 }, why: "Kite's moon choice is up" },
      { frame: 8778, state: { 'bh.round': 1, 'bh.credits': [9, 4, 0, 0], 'bh.knocks': 3 }, why: "round 1's payday: Kite 9 credits, Heron 4" },
    ],
    shots: [],
    async build(play) {
      const frame = async () => (await play.state())['cw.frame'];
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 0, { every: 2, what: 'the first pick' });
      await play.until(GOAL); await play.mark('scene goal');
      await play.until(TABLE); await play.mark('scene table');
      await play.until(TAKE); await play.mark('scene take');
      for (const [t, b] of [[2.6, 'left'], [3.8, 'left'], [5.0, 'right'], [6.2, 'right']]) await play.tapAt(sec(TAKE, t), b);
      await play.mark('offer');
      await play.tapAt(sec(TAKE, 8.0), 'south');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 1, { every: 2, what: 'the place' });
      await play.until(BOLT); await play.mark('scene bolt');
      await play.tapAt(sec(BOLT, 2.8), 'east');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 0, { every: 2, what: 'the tile back in the yard' });
      await play.tapAt(sec(BOLT, 4.4), 'south');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 1, { every: 2, what: 'the place again' });
      await play.tapAt(sec(BOLT, NARR.bolt - 0.9), 'south');
      await play.mark('bolted');
      await buildTurns(play, { gap: 40, onLock: async (L0) => { await play.mark('scene lock'); await lock(play, sec(L0, 5.2)); await play.mark('locked'); } });
      // the flight: each card as it turns over; at each of Kite's choices it waits (slowly) and takes the offer
      let flips = 0, moon = 0, flipAt = 0;
      for (let n = 0; n < 40; n++) {
        const s = await play.waitFor((x) => (mine(x) && x['bh.phase'] === 4) || x['bh.flips'] > flips || x['bh.round'] >= 1, { every: 2, limit: 12000, what: 'a card, a choice or the payday' });
        if (s['bh.round'] >= 1) break;
        if (s['bh.flips'] > flips) { flips = s['bh.flips']; flipAt = s['cw.frame']; await play.mark(`flip ${flips}`); continue; }
        await play.mark(`choice ask ${s['bh.ask']} flip ${flips}`);
        // the moons clip runs from its card's flip to just before the press, and the hulk clip to a second after it: both
        // presses are timed from the flip so each clip lasts as long as its line (a clip shorter than its line freezes)
        const ask = s['bh.ask'];
        const at = ask === 5 && !moon++ ? sec(flipAt, NARR.moons + 0.45) : ask === 3 ? sec(flipAt, NARR.hulk - 0.9) : sec(s['cw.frame'], 1.5); // BH_ASK_MOON, BH_ASK_TAKE
        await play.tapAt(Math.max(at, s['cw.frame'] + 20), 'south');
        await play.mark(`chose ${s['bh.ask']}`);
      }
      await play.waitFor((x) => x['bh.paydays'] >= 1, { every: 2, limit: 12000, what: 'the payday' });
      await play.mark('payday');
      await play.wait(482);
      await play.mark('end');
      void frame;
    },
  },
  // The rest of the same game, quickly (the test switch for short pacing): Kite takes what the cursor offers a moment
  // after each choice comes (and locks on its eleventh turn of round 1), through rounds 2 and 3 to the final payday
  ending: {
    app: 'bolthaulers',
    seed: 1,
    env: { BOLTHAULERS_SEATS: 'p,c1', BOLTHAULERS_SEED: SEED, BOLTHAULERS_FAST: '1' },
    log: LOG,
    frames: 5921,
    pad: [[22, 'south'], [53, 'south'], [114, 'south'], [145, 'south'], [206, 'south'], [237, 'south'], [288, 'south'], [319, 'south'], [385, 'south'], [416, 'south'], [477, 'south'], [508, 'south'], [569, 'south'], [600, 'south'], [666, 'south'], [697, 'south'], [748, 'south'], [779, 'south'], [830, 'south'], [861, 'south'], [896, 'left'], [913, 'left'], [930, 'down'], [963, 'south'], [1074, 'south'], [1281, 'south'], [1420, 'south'], [1451, 'south'], [1514, 'south'], [1545, 'south'], [1612, 'south'], [1643, 'south'], [1706, 'south'], [1737, 'south'], [1796, 'south'], [1827, 'south'], [1894, 'south'], [1925, 'south'], [1976, 'south'], [2007, 'south'], [2058, 'south'], [2089, 'south'], [2140, 'south'], [2171, 'south'], [2222, 'south'], [2253, 'south'], [2304, 'south'], [2335, 'south'], [2386, 'south'], [2417, 'south'], [2468, 'south'], [2499, 'south'], [2554, 'south'], [2585, 'south'], [2636, 'south'], [2667, 'south'], [2718, 'south'], [2749, 'south'], [2808, 'south'], [2839, 'south'], [3078, 'south'], [3197, 'south'], [3228, 'south'], [3283, 'south'], [3314, 'south'], [3365, 'south'], [3396, 'south'], [3451, 'south'], [3482, 'south'], [3537, 'south'], [3568, 'south'], [3627, 'south'], [3658, 'south'], [3709, 'south'], [3740, 'south'], [3791, 'south'], [3822, 'south'], [3881, 'south'], [3912, 'south'], [3971, 'south'], [4002, 'south'], [4057, 'south'], [4088, 'south'], [4139, 'south'], [4170, 'south'], [4221, 'south'], [4252, 'south'], [4303, 'south'], [4334, 'south'], [4389, 'south'], [4420, 'south'], [4471, 'south'], [4502, 'south'], [4553, 'south'], [4584, 'south'], [4635, 'south'], [4666, 'south'], [4725, 'south'], [4756, 'south'], [4807, 'south'], [4838, 'south'], [4889, 'south'], [4920, 'south'], [4971, 'south'], [5002, 'south'], [5053, 'south'], [5084, 'south'], [5135, 'south'], [5166, 'south'], [5217, 'south'], [5248, 'south'], [5299, 'south'], [5330, 'south']],
    expect: [{ frame: 5921, state: { 'bh.finished': 1, 'bh.credits': [34, 48, 0, 0] }, why: 'Heron wins with 48 credits to 34' }],
    shots: [],
    async build(play) {
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 0, { every: 2, what: 'the first pick' });
      await play.tapAt((await play.state())['cw.frame'] + 20, 'south');
      await play.waitFor((s) => mine(s) && s['bh.phase'] === 1, { every: 2, what: 'the place' });
      await play.tapAt((await play.state())['cw.frame'] + 20, 'south');
      await buildTurns(play, { gap: 20, onLock: async (L0) => { await play.mark('lock'); await lock(play, L0 + 30); } });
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

// The pieces the narration names are tracked on the picture by the engine (`screen watch`, one box per node a frame,
// in the sidecar's field screen.box): capture.mjs sends WATCH as a start command. A numbered node is a slot (Rock0 is
// the first rock in flight, whichever hull it flies at), so each line below names the slot this game's state put the
// piece in. The table's parts and the HUD never move (the camera stands still): those are fixed boxes [x, y, w, h] in
// the 1920x1080 frame.
// (screen watch takes at most 16 nodes: Yard6 is the slot of the thruster the cursor offers at the start)
const WATCH = ['Fly', 'Ghost', 'Card', 'Plaque0', 'Plaque1', 'Opt0', 'Opt1', 'Rock0', 'Rock1', 'Bolt0', 'Token0', 'Token1',
  'Debris0', 'Debris1', 'Debris2', 'Yard6'];
for (const c of Object.values(captures)) c.commands = [`screen watch ${WATCH.join(' ')}`];
const node = (name, pad = 8) => ({ source: { field: 'screen.box', index: 8 * WATCH.indexOf(name) }, pad });
for (const n of WATCH) if (WATCH.indexOf(n) < 0) throw new Error(n);

export const targets = {
  // pieces, tracked
  fly: node('Fly'), ghost: node('Ghost', 4), card: node('Card', 4), lockPlaque: node('Plaque0', 6), scrapPlaque: node('Plaque1', 6),
  opt0: node('Opt0', 4), opt1: node('Opt1', 4), rock0: node('Rock0', 16), rock1: node('Rock1', 16),
  bolt0: node('Bolt0', 12), token0: node('Token0', 10), token1: node('Token1', 10),
  debris0: node('Debris0', 10), debris1: node('Debris1', 10), debris2: node('Debris2', 10), yard6: node('Yard6', 6),
  // the table and the HUD, fixed
  roundLine: { box: [16, 12, 298, 48] },        // "Round 1 of 3: build"
  prompt: { box: [600, 112, 720, 52] },        // the prompt line under the key
  route: { box: [80, 232, 1760, 74] },         // the route strip, Start to Market
  yard: { box: [555, 335, 810, 130] },
  tilePanel: { box: [1362, 192, 522, 456] },   // the panel naming the tile under the cursor (beside the yard's right end)
  cardPanel: { box: [1170, 308, 730, 240] },   // the card's lines in plain words
  hullKite: { box: [330, 560, 610, 400] },
  hullHeron: { box: [998, 560, 640, 400] },
  panelKite: { box: [22, 570, 198, 312] },
  panelHeron: { box: [1700, 570, 198, 312] },
  payFinish: { box: [772, 240, 118, 136] },
  payTidy: { box: [892, 240, 118, 136] },
  payCargo: { box: [1012, 240, 118, 136] },
  payLost: { box: [1137, 240, 118, 136] },
  winner: { box: [555, 430, 810, 120] },
};

// the capture's moments (scenario.mjs build's marks), frames of the cart
const F = {
  offerSlot: 6, lock: 6305, locked: 6628, flip: [6826, 6910, 7385, 7593, 7863, 7947], moonPress: 7280, raidHold: 7580,
  boulder: 7791, hulkPress: 8312, payday: 8480, end: 8600, later: [1420, 2500], winner: 5660, tips: 5300,
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: "Let's haul some cargo in Bolt Haulers." },
    { text: 'You run a salvage crew. Bolt a space freighter together from scrap, fly it down a risky route, and sell your cargo at the far end.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: GOAL }, lines: [
    { text: 'There are three rounds. Each one has a build, a flight, and a payday. The crew with the most credits after round three wins.', ring: 'roundLine' },
  ] },
  { id: 'table', clip: { capture: 'main', from: TABLE, to: TAKE }, lines: [
    { text: 'This is the dock. Your hull is on the left, with its cockpit already in place. Your rival builds beside you.', ring: [{ target: 'hullKite', for: 4.2 }, { target: 'hullHeron', at: 4.6 }] },
    { text: 'The tiles in the middle are the yard. Along the top is the route, from the start to the market.', ring: [{ target: 'yard', for: 2.8 }, { target: 'route', at: 3.0 }] },
    { text: 'The panel beside each hull counts its thrust, firepower, crew, cargo space, and open clamps.', ring: ['panelKite', { target: 'panelHeron', at: 2.0 }], caption: 'top' },
  ] },
  { id: 'take', clip: { capture: 'main', from: TAKE }, lines: [
    { text: 'On your turn, take one tile from the yard. As you move along it, the panel on the right says what each tile does.', ring: [{ target: 'tilePanel', for: 1.9 }, { target: 'yard', at: 1.9 }] },
    { text: 'We take a thruster.', ring: `yard${F.offerSlot}` },
  ] },
  { id: 'bolt', clip: { capture: 'main', from: BOLT }, lines: [
    { text: 'A see-through copy shows where it will go on your hull. You can turn most tiles, or put one back and pick again.', ring: [{ target: 'ghost', at: 0.4 }], zoom: { target: 'hullKite', scale: 1.35, at: 2.0 } },
    { text: 'Tiles have gold clamps on some edges. Where two tiles touch, a clamp must meet a clamp, and a plain edge must meet a plain edge.', ring: 'ghost', zoom: { target: 'hullKite', scale: 1.6 } },
    { text: 'A thruster always points its nozzle to the back, and the space behind it stays empty.', ring: 'ghost', zoom: { target: 'hullKite', scale: 1.6 } },
    { text: 'If a tile fits nowhere, you can throw it on the scrap pile.', ring: 'scrapPlaque' },
  ] },
  { id: 'build', clip: { capture: 'main', from: BUILD, to: F.lock, fit: true }, lines: [
    { text: 'Then your rival takes a turn, and you go back and forth.', ring: 'fly' },
    { text: 'Thrusters move you along the route. A cannon fights off raiders and shoots down big rocks.' },
    { text: 'Bunks carry crew, cargo holds carry goods to sell, and batteries power twin parts and deflectors.' },
  ] },
  { id: 'lock', clip: { capture: 'main', from: F.lock, to: F.locked + 40 }, lines: [
    { text: 'Once your hull has a thruster and enough tiles, you can lock it. The first crew to lock flies first and starts ahead.', ring: [{ target: 'lockPlaque', at: 1.2 }] },
  ] },
  { id: 'launch', clip: { capture: 'main', from: F.locked + 40, to: F.flip[0], fit: true }, lines: [
    { text: 'Now it is time to fly. Route cards come up one at a time, and the crews meet each one in flight order.', ring: [{ target: 'token0', at: 0.4 }, { target: 'token1', at: 0.4 }] },
  ] },
  { id: 'clear', clip: { capture: 'main', from: F.flip[0], to: F.flip[1] - 2, fit: true }, lines: [
    { text: 'On a clear lane, every hauler moves ahead by its thrust. The one furthest along at the end gets the biggest finish bonus.', ring: ['card', { target: 'token0', at: 2.6 }] },
  ] },
  { id: 'moons', clip: { capture: 'main', from: F.flip[1] - 2, to: F.moonPress - 20 }, lines: [
    { text: 'Moons let you fill your cargo holds, but landing costs you days on the route.', ring: ['card', { target: 'opt0', at: 2.6 }] },
  ] },
  { id: 'land', clip: { capture: 'main', from: F.moonPress - 20, to: F.flip[2] - 2, speed: 0.5 }, lines: [
    { text: 'We land on the first moon and load its cargo.', ring: ['hullKite', { target: 'token0', at: 1.4 }] },
  ] },
  { id: 'raiders', clip: { capture: 'main', from: F.flip[2] - 2, to: F.raidHold, speed: 0.5 }, lines: [
    { text: 'Raiders test your firepower. Beat them for a bounty. Lose, and they shoot at you, just like rocks.', ring: ['card', { target: 'rock0', at: 3.0 }, { target: 'rock1', at: 3.0 }] },
    { text: 'When a tile is knocked off, anything no longer joined to your cockpit drifts away too.', ring: ['debris0', 'debris1'] },
  ] },
  { id: 'rocks', clip: { capture: 'main', from: F.flip[3] - 2, to: F.boulder, speed: 0.5 }, lines: [
    { text: 'Rocks fly in down a line rolled on two dice. A small rock bounces off a plain edge, but it knocks off a tile that shows it an open clamp.', ring: ['card', { target: 'rock0', at: 4.7 }, { target: 'rock1', at: 4.7 }] },
  ] },
  { id: 'boulder', clip: { capture: 'main', from: F.boulder, to: F.flip[4] - 2, speed: 0.3 }, lines: [
    { text: 'A big boulder knocks off the first tile it hits, unless a cannon on that line points at it and shoots it down, like ours does here.', ring: ['rock0', { target: 'hullKite', at: 3.6 }] },
  ] },
  { id: 'fog', clip: { capture: 'main', from: F.flip[4] - 2, to: F.flip[5] - 2, speed: 0.5 }, lines: [
    { text: 'Fog costs you a day for every open clamp on your hull.', ring: ['card', { target: 'token0', at: 0.3 }] },
  ] },
  { id: 'hulk', clip: { capture: 'main', from: F.flip[5] - 2, to: F.hulkPress + 60 }, lines: [
    { text: 'A supply depot or a drifting hulk trades crew for cargo or credits. We trade some crew here.', ring: ['card', { target: 'opt0', at: 3.0 }] },
  ] },
  { id: 'payday', clip: { capture: 'main', from: F.payday, to: F.end }, lines: [
    { text: 'After the last card comes payday. You earn credits for your place in the race, for the tidiest ship, the one with the fewest open clamps, and for the cargo you sell.',
      ring: [{ target: 'payFinish', at: 3.0, for: 1.8 }, { target: 'payTidy', at: 4.9, for: 2.8 }, { target: 'payCargo', at: 7.9 }] },
    { text: 'And you lose one credit for every tile you lost.', ring: 'payLost' },
  ] },
  { id: 'later', clip: { capture: 'ending', from: F.later[0], to: F.later[1], fit: true }, lines: [
    { text: 'Rounds two and three give you a bigger frame to fill, and they pay more.', ring: 'hullKite' },
  ] },
  { id: 'gameover', clip: { capture: 'ending', from: F.winner, to: F.winner + 100 }, lines: [
    { text: 'After round three, the crew with the most credits wins.', ring: 'winner' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: F.tips, to: F.tips + 20 }, lines: [
    { text: 'A few tips. Keep your open clamps few. Rocks and fog punish them, and the tidiest hull gets paid.', ring: 'panelKite', caption: 'top' },
    { text: 'And put a cannon up front. Most rocks and raiders come from the front.', ring: 'hullKite' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now go bolt something together. Have fun!' },
  ] },
];
