// Facet's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'facet',
  title: 'Facet',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e8c46a',
  tagline: 'Gather cut stones, fulfill commissions, and win the patrons over.',
};

const P = 'facet.';
const LOG = ['flow', 'seat', 'turns', 'over', 'finished', 'winners', 'points', 'nres', 'hand', 'cards', 'cursor', 'ui_mode', 'npick',
  'ok_on', 'alt_on', 'moves'].map((k) => P + k);
// the targets on the table (game.h TG_*): the stone stacks, the market cards (tier * 4 + slot), the decks, the cards
// set aside, the stones on the mover's mat, the patrons, the main plaque (Take, Fulfil, Hand back, Welcome) and Set aside
const TG = { BANK: 0, CARD: 6, DECK: 18, RES: 21, HAND: 24, PATRON: 30, OK: 40, ALT: 41 };
const UI = { browse: 0, card: 1, handback: 2, patron: 3 };
const mine = (s) => s[P + 'flow'] === 1 && s[P + 'seat'] === 0 && !s[P + 'over'] && s[P + 'active_n'] > 0;

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 15.66, at: [0.6, 6.99, 11.34] },
  table: { dur: 36.78, at: [0.6, 6, 9.79, 14.44, 20.49, 26.35, 31.74] },
  take3: { dur: 18.88, at: [0.6, 6.28, 12.86] },
  cpu: { dur: 6.16, at: [0.6] },
  take2: { dur: 10.92, at: [0.6, 5.12] },
  reserve: { dur: 16.68, at: [0.6, 5.37, 11.32] },
};
const fr = (s) => Math.round(s * 60);
// where each scene of the main capture starts (cart frames after the how-to-play card opens, G): each starts where the
// one before it ends, so the clips run on without a jump
const G0 = 4; // the card opens a few frames after the load (measured by build: G)
const ORDER = ['goal', 'table', 'take3', 'cpu', 'take2', 'reserve'];
const AT = {};
{
  let f = 0;
  for (const id of ORDER) { AT[id] = f; f += fr(T[id].dur); }
  AT.buy = f;
}
const at = (id, s = 0) => G0 + AT[id] + fr(s); // a nominal frame, for expect and shots

// the cursor's hop (cartwheel/cursor.h defaults, as tests/facet-newcomer.mjs models it): of the targets ahead the way
// held, the lowest along + 2.2 x side
function hop(pts, from, dx, dy) {
  let best = -1, bs = Infinity;
  for (let i = 0; i < pts.length; i++) {
    if (i === from) continue;
    const vx = pts[i][0] - pts[from][0], vy = pts[i][1] - pts[from][1];
    const along = vx * dx + vy * dy, side = Math.abs(-vx * dy + vy * dx);
    if (along <= 0 || side > 1.75 * along) continue;
    const sc = along + 2.2 * side;
    if (sc < bs) bs = sc, best = i;
  }
  return best;
}
const WAYS = [['right', [1, 0]], ['down', [0, 1]], ['left', [-1, 0]], ['up', [0, -1]]];
const ids = (s) => s[P + 'active'].slice(0, s[P + 'active_n']);
function wayToward(s, goal) {
  const list = ids(s), pts = list.map((_, i) => [s[P + 'active_xy'][2 * i], s[P + 'active_xy'][2 * i + 1]]);
  const from = list.indexOf(s[P + 'cursor']), to = list.indexOf(goal);
  if (to < 0) return null;
  if (from < 0) return 'right';
  let best = null, bd = Math.hypot(pts[from][0] - pts[to][0], pts[from][1] - pts[to][1]);
  for (const [name, [dx, dy]] of WAYS) {
    const h = hop(pts, from, dx, dy);
    if (h < 0) continue;
    const d = h === to ? -1 : Math.hypot(pts[h][0] - pts[to][0], pts[h][1] - pts[to][1]);
    if (d < bd) bd = d, best = name;
  }
  return best;
}
/** walk the cursor to a target with the d-pad, as a person would */
async function walkTo(play, goal) {
  for (let n = 0; n < 24; n++) {
    const s = await play.state();
    if (s[P + 'cursor'] === goal) return s;
    const way = wayToward(s, goal);
    if (!way) throw new Error(`target ${goal} is not on offer (cursor ${s[P + 'cursor']}, mode ${s[P + 'ui_mode']})`);
    await play.tap(way, { after: 2, len: 3, settle: 7 });
  }
  throw new Error(`the cursor never reached target ${goal}`);
}
/** walk to a target, then pick it at frame f (or a little later when the walk took longer) */
async function pickAt(play, goal, f) {
  await walkTo(play, goal);
  await play.tapAt(f, 'south', { settle: 8 });
}
/** a scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 160)}`); }
}
const myTurn = (play, what, limit = 4000) => play.waitFor(mine, { every: 2, limit, what });
const piles = (s) => ids(s).filter((t) => t >= TG.BANK && t < TG.CARD);
/** a turn the person plays at their own pace (the newcomer test's way): a card they can pay for, else three stones (or
 *  two of a kind, or fewer), answering hand-backs and patrons as they come; true when a card was fulfilled */
async function quickTurn(play) {
  let s = await play.state();
  const moves = s[P + 'moves'], cards = s[P + 'cards'][0];
  let picked = [];
  for (let n = 0; n < 40; n++) {
    s = await play.state();
    if (s[P + 'moves'] !== moves && (!mine(s) || s[P + 'ui_mode'] === UI.browse)) return s[P + 'cards'][0] > cards;
    if (!mine(s)) { await play.wait(10); continue; }
    const mode = s[P + 'ui_mode'], list = ids(s);
    let goal;
    if (mode === UI.patron) goal = s[P + 'ok_on'] ? TG.OK : list.find((t) => t >= TG.PATRON && t < TG.OK);
    else if (mode === UI.handback) goal = s[P + 'ok_on'] ? TG.OK : list.find((t) => t >= TG.HAND && t < TG.PATRON);
    else if (mode === UI.card) goal = s[P + 'ok_on'] ? TG.OK : TG.ALT;
    else {
      const buy = list.find((t) => t >= TG.CARD && t < TG.HAND && s[P + 'afford'][t]);
      if (buy !== undefined && !s[P + 'npick']) goal = buy;
      else if (s[P + 'ok_on']) goal = TG.OK;
      else goal = piles(s).find((t) => !picked.includes(t)) ?? TG.OK;
    }
    if (goal === undefined) { await play.tap('east', { after: 4, settle: 8 }); continue; }
    await walkTo(play, goal);
    if (goal < TG.CARD) picked.push(goal);
    await play.tap('south', { after: 6, settle: 10 });
  }
  throw new Error('a turn took more than 40 presses');
}

export const captures = {
  // A person (Player 1) on one pad against a Normal guild, the first turns of a match. The how-to-play card is up as the
  // match begins and the person closes it after the goal. Then, each choice waited on while the narration explains
  // it: three stones of different colours (the cursor hopping to three stacks, then Take); two of one colour from a
  // stack of four or more; a card from the cheapest row set aside (Set aside), with a topaz; then turns at the person's
  // own pace until a card can be fulfilled (it glows), and it is.
  main: {
    app: 'facet',
    seed: 1,
    env: { FACET_SEATS: 'p,c1', FACET_SEED: '7' },
    log: LOG,
    frames: 9000,
    pad: [[912, 'south'], [3598, 'south'], [3611, 'down'], [3676, 'south'], [3754, 'south'], [4065, 'south'], [5381, 'right'], [5393, 'down'], [5405, 'down'], [5417, 'right'], [5463, 'south'], [5713, 'south'], [6344, 'south'], [6363, 'south'], [6382, 'south'], [6401, 'south'], [6586, 'right'], [6598, 'right'], [6610, 'right'], [6622, 'down'], [6634, 'right'], [6646, 'down'], [6658, 'right'], [6674, 'south'], [6693, 'south']],
    expect: [
      { frame: at('goal', 3), state: { [P + 'flow']: 0 }, why: 'the how-to-play card is up as the match begins' },
      { frame: at('take3', T.take3.at[2]), state: { [P + 'npick']: 3, [P + 'ok_on']: 1, [P + 'moves']: 0 }, why: 'three stones picked, Take lit' },
      { frame: at('cpu', 0.6), state: { [P + 'hand']: (h) => h[0] === 3 }, why: 'three stones taken' },
      { frame: at('reserve'), state: { [P + 'hand']: (h) => h[0] === 3, [P + 'seat']: 0 }, why: 'no stack of four left after the opening turns: no two of a kind' },
      { frame: at('buy'), state: { [P + 'nres']: (r) => r[0] === 1, [P + 'hand']: (h) => h[0] === 4 }, why: 'a card set aside, a topaz taken' },
      { frame: 9000, state: { [P + 'cards']: (c) => c[0] >= 1, [P + 'over']: 0 }, why: 'a card fulfilled' },
    ],
    shots: [at('goal', 3), at('table', 2), at('table', T.table.at[1] + 2), at('table', T.table.at[2] + 2), at('table', T.table.at[3] + 2),
      at('table', T.table.at[4] + 2), at('take3', T.take3.at[1] + 2.2), at('take3', T.take3.at[2] + 0.5), at('take3', T.take3.dur - 0.5),
      at('cpu', 3), at('take2', T.take2.at[0] + 3.5), at('take2', T.take2.at[1] + 0.6), at('take2', T.take2.dur - 0.3),
      at('reserve', T.reserve.at[0] + 2.5), at('reserve', T.reserve.at[1] + 2.0), at('reserve', T.reserve.dur - 0.3),
      ...Array.from({ length: 8 }, (_, i) => Math.min(8990, at('buy', 6 + 8 * i)))],
    async build(play) {
      const s0 = await play.waitFor((s) => s[P + 'in_match'] === 1 && s[P + 'flow'] === 0, { every: 1, what: 'the how-to-play card' });
      const G = s0['cw.frame'];
      await play.mark(`card at ${G} (nominal ${G0})`);
      const F = (id, s = 0) => G + AT[id] + fr(s);
      await play.mark('scene goal');
      await step(play, 'goal', async () => {
        await play.tapAt(F('goal', T.goal.dur - 0.5), 'south');
        await play.waitFor((s) => s[P + 'flow'] === 1, { every: 2, limit: 120, what: 'the card closed' });
      });
      await play.until(F('table')); await play.mark('scene table');
      // three stones of different colours: three stacks, then Take
      await play.until(F('take3')); await play.mark('scene take3');
      await step(play, 'take3', async () => {
        const s = await myTurn(play, 'the first turn');
        const p = piles(s);
        if (p.length < 3) throw new Error(`only ${p.length} stacks on offer`);
        const order = p.includes(s[P + 'cursor']) ? [s[P + 'cursor'], ...p.filter((t) => t !== s[P + 'cursor'])] : p;
        await play.until(F('take3', T.take3.at[1] + 0.2));
        for (const [k, t] of order.slice(0, 3).entries()) await pickAt(play, t, F('take3', T.take3.at[1] + 1.2 + 1.3 * k));
        await pickAt(play, TG.OK, F('take3', T.take3.at[2] + 2.4));
        await play.mark('took three');
      });
      await play.until(F('cpu')); await play.mark('scene cpu');
      // two of one colour from a stack of four or more
      await play.until(F('take2')); await play.mark('scene take2');
      await step(play, 'take2', async () => {
        const s = await myTurn(play, 'the second turn');
        const t = piles(s).find((x) => s[P + 'bank_rules'][x] >= 4);
        if (t === undefined) throw new Error('no stack of four or more');
        await play.until(F('take2', T.take2.at[0] + 1.0));
        await pickAt(play, t, F('take2', T.take2.at[0] + 2.4));
        await pickAt(play, t, F('take2', T.take2.at[0] + 3.4));
        await pickAt(play, TG.OK, F('take2', T.take2.at[1] + 2.2));
        await play.mark('took two');
      });
      // a card from the cheapest row set aside, with a topaz
      await play.until(F('reserve')); await play.mark('scene reserve');
      await step(play, 'reserve', async () => {
        const s = await myTurn(play, 'the third turn');
        const list = ids(s);
        const cards = list.map((t, i) => [t, s[P + 'active_xy'][2 * i + 1]]).filter(([t]) => t >= TG.CARD && t < TG.DECK);
        if (!cards.length) throw new Error('no market card on offer');
        const low = Math.max(...cards.map(([, y]) => y));
        const t = cards.filter(([, y]) => y >= low - 4).map(([x]) => x).find((x) => !s[P + 'afford'][x]) ?? cards[0][0];
        await play.until(F('reserve', T.reserve.at[0] + 0.6));
        await pickAt(play, t, F('reserve', T.reserve.at[0] + 2.0));
        await pickAt(play, TG.ALT, F('reserve', T.reserve.at[1] + 1.4));
        await play.mark('set aside');
      });
      // turns at the person's own pace until a card is fulfilled
      await play.until(F('buy')); await play.mark('scene buy');
      await step(play, 'buy', async () => {
        for (let n = 0; n < 8; n++) {
          const s = await myTurn(play, 'a turn');
          const glow = ids(s).some((t) => t >= TG.CARD && t < TG.HAND && s[P + 'afford'][t]);
          await play.mark(glow ? 'a card glows' : 'a turn');
          await play.wait(glow ? 120 : 30);
          if (await quickTurn(play)) { await play.mark('fulfilled'); return; }
        }
        throw new Error('no card fulfilled in eight turns');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
  // A whole match at the person's own pace (the newcomer test's way), until the results show.
  ending: {
    app: 'facet',
    seed: 1,
    env: { FACET_SEATS: 'p,c1', FACET_SEED: '7', FACET_NO_HOWTO: '1' },
    log: LOG,
    frames: 9000,
    pad: [[4, 'right'], [16, 'left'], [28, 'up'], [44, 'south'], [59, 'down'], [75, 'south'], [94, 'south'], [113, 'south'], [192, 'south'], [211, 'south'], [230, 'south'], [249, 'south'], [328, 'south'], [347, 'south'], [366, 'south'], [385, 'south'], [452, 'right'], [464, 'right'], [476, 'down'], [488, 'right'], [500, 'down'], [512, 'right'], [528, 'south'], [547, 'south'], [626, 'south'], [645, 'south'], [664, 'south'], [683, 'south'], [754, 'south'], [773, 'south'], [792, 'south'], [811, 'south'], [886, 'right'], [898, 'right'], [910, 'right'], [922, 'down'], [934, 'right'], [950, 'south'], [969, 'south'], [1040, 'south'], [1059, 'south'], [1078, 'south'], [1097, 'south'], [1196, 'right'], [1208, 'down'], [1220, 'down'], [1232, 'right'], [1248, 'south'], [1267, 'south'], [1334, 'right'], [1346, 'down'], [1358, 'right'], [1370, 'down'], [1382, 'right'], [1398, 'south'], [1417, 'south'], [1488, 'south'], [1507, 'south'], [1526, 'south'], [1545, 'south'], [1604, 'right'], [1616, 'down'], [1628, 'right'], [1644, 'south'], [1663, 'south'], [1730, 'right'], [1742, 'right'], [1754, 'down'], [1766, 'right'], [1778, 'down'], [1790, 'right'], [1806, 'south'], [1825, 'south'], [1960, 'south'], [1979, 'south'], [1998, 'south'], [2017, 'south'], [2080, 'south'], [2099, 'south'], [2118, 'south'], [2137, 'south'], [2200, 'south'], [2219, 'south'], [2238, 'south'], [2257, 'south'], [2324, 'right'], [2336, 'right'], [2348, 'right'], [2360, 'right'], [2372, 'down'], [2384, 'right'], [2400, 'south'], [2419, 'south'], [2482, 'south'], [2497, 'down'], [2513, 'south'], [2532, 'south'], [2551, 'south'], [2610, 'right'], [2622, 'down'], [2634, 'right'], [2646, 'down'], [2658, 'right'], [2674, 'south'], [2693, 'south'], [2768, 'right'], [2780, 'right'], [2792, 'down'], [2804, 'right'], [2816, 'down'], [2828, 'right'], [2844, 'south'], [2863, 'south'], [2922, 'right'], [2934, 'right'], [2946, 'right'], [2958, 'down'], [2970, 'right'], [2982, 'down'], [2994, 'right'], [3010, 'south'], [3029, 'south'], [3096, 'right'], [3108, 'down'], [3120, 'down'], [3132, 'right'], [3148, 'south'], [3167, 'south'], [3226, 'right'], [3238, 'down'], [3250, 'right'], [3266, 'south'], [3285, 'south'], [3352, 'right'], [3364, 'right'], [3376, 'right'], [3388, 'down'], [3400, 'right'], [3412, 'down'], [3424, 'right'], [3440, 'south'], [3459, 'south'], [3526, 'right'], [3538, 'right'], [3550, 'right'], [3562, 'down'], [3574, 'right'], [3586, 'down'], [3598, 'right'], [3614, 'south'], [3633, 'south'], [3700, 'right'], [3712, 'down'], [3724, 'right'], [3736, 'down'], [3748, 'right'], [3764, 'south'], [3783, 'south'], [3842, 'right'], [3854, 'down'], [3866, 'right'], [3878, 'down'], [3890, 'right'], [3906, 'south'], [3925, 'south'], [3992, 'right'], [4004, 'right'], [4016, 'right'], [4028, 'down'], [4040, 'right'], [4052, 'down'], [4064, 'right'], [4080, 'south'], [4099, 'south'], [4166, 'right'], [4178, 'right'], [4190, 'right'], [4202, 'down'], [4214, 'right'], [4226, 'down'], [4238, 'right'], [4254, 'south'], [4273, 'south'], [4324, 'right'], [4336, 'right'], [4348, 'right'], [4360, 'down'], [4372, 'right'], [4384, 'down'], [4396, 'right'], [4412, 'south'], [4431, 'south']],
    expect: [
      { frame: 3000, state: { [P + 'cards']: (c) => c[0] >= 2 }, why: 'cards fulfilled' },
      { frame: 9000, state: { [P + 'finished']: 1, [P + 'flow']: 2 }, why: 'the match ends, the results show' },
    ],
    shots: Array.from({ length: 24 }, (_, i) => 600 + i * 350),
    async build(play) {
      let pts = -1;
      await step(play, 'to the end', async () => {
        for (let n = 0; n < 200; n++) {
          const s = await play.waitFor((x) => mine(x) || x[P + 'finished'] >= 1, { every: 4, limit: 3000, what: 'a turn or the end' });
          if (s[P + 'finished'] >= 1) break;
          if (s['cw.frame'] > 8700) throw new Error('the match did not end');
          if (s[P + 'points'][0] !== pts) { pts = s[P + 'points'][0]; await play.mark(`points ${s[P + 'points'].slice(0, 2).join(':')}`); }
          await quickTurn(play);
        }
        await play.mark('over');
      });
      await play.until(9000);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the proof run's shots (two guilds). The camera never moves.
export const targets = {
  helpCard: { box: [490, 230, 940, 640] },
  tray: { box: [90, 205, 305, 700] },
  topaz: { box: [110, 765, 180, 100] },
  market: { box: [360, 285, 820, 600] },
  decks: { box: [365, 295, 220, 550] },
  cheapRow: { box: [560, 665, 640, 190] },
  patrons: { box: [670, 152, 440, 118] },
  myMat: { box: [1175, 160, 690, 220] },
  cpuMat: { box: [1195, 378, 710, 240] },
  plaque: { box: [665, 893, 248, 75] },
  prompt: { box: [705, 1025, 510, 50] },
  result: { box: [580, 370, 760, 330] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play.' },
    { text: 'You run a guild of gem cutters. Gather cut stones, fulfill commissions, and win the patrons over.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'The first guild to reach fifteen points ends the game, once the round is played out. The most points wins.', ring: 'helpCard' },
    { text: 'Points come from the cards you fulfill and from the patrons who join you.', ring: 'helpCard' },
    { text: 'This card shows the rules, and opens again from the pause menu.', ring: 'helpCard' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 942 }, lines: [
    { text: 'Here is the table. The tray on the left holds stacks of cut stones in five colors.', ring: 'tray' },
    { text: 'The number beside each stack says how many stones are left in it.', ring: 'tray' },
    { text: 'The golden topaz at the bottom is wild: it stands in for any color.', ring: 'topaz' },
    { text: 'In the middle are commission cards in three rows, beside their decks. The lowest row is the cheapest.', ring: [{ target: 'market', for: 3.6 }, { target: 'cheapRow', at: 3.8 }] },
    { text: 'Each card shows its price in stones, its points in the corner, and the bonus stone it gives you.', ring: 'cheapRow' },
    { text: 'The patrons wait along the far edge. Your mat and the computer\'s mat are on the right.', ring: [{ target: 'patrons', for: 2.4 }, { target: 'myMat', at: 2.6 }] },
    { text: 'A mat shows the guild\'s stones, and under them the bonuses from its cards.', ring: 'myMat' },
  ] },
  { id: 'take3', clip: { capture: 'main', from: 3149, to: 4080 }, lines: [
    { text: 'On your turn, you do one thing. The bar along the bottom shows what each button does right now.', ring: [{ target: 'tray', for: 1.6 }, { target: 'prompt', at: 1.8 }] },
    { text: 'You can take three stones of different colors. Hop the cursor to a stack, and pick a stone from each of three.', ring: 'tray' },
    { text: 'Then the Take plaque lights, and picking it takes them. Back puts the last stone back, before that.', ring: [{ target: 'plaque', for: 3.0 }, { target: 'myMat', at: 3.2 }] },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 4080 }, lines: [
    { text: 'Then the computer\'s guild takes its turn. Its stones and cards show on its own mat.', ring: 'cpuMat' },
  ] },
  { id: 'take2', clip: { capture: 'main', from: 4652 }, lines: [
    { text: 'Or take two stones of one color: pick the same stack twice, then Take.', ring: 'tray' },
    { text: 'That works only on a stack that still holds four or more. After the opening turns here, none does.', ring: 'tray' },
  ] },
  { id: 'reserve', clip: { capture: 'main', from: 5307 }, lines: [
    { text: 'Or set a card aside to fulfill later. Pick the card, then Set aside.', ring: 'cheapRow' },
    { text: 'You also get a topaz. A card set aside stays face up on your mat, and you can hold three.', ring: ['topaz', 'myMat'] },
    { text: 'You can hold ten stones at most. Past that, you choose which ones to hand back.', ring: 'myMat' },
  ] },
  { id: 'buy', clip: { capture: 'main', from: 6440 }, lines: [
    { text: 'Or fulfill a commission: pay its price in stones, and take the card and its points.', ring: 'market' },
    { text: 'On your turn, the cards you can pay for right now glow from beneath. Pick one, then Fulfill.', ring: 'market' },
    { text: 'Every card you own is a bonus stone of its color for good. It pays part of every later card.', ring: 'myMat' },
  ] },
  { id: 'patrons', clip: { capture: 'ending', from: 3300 }, lines: [
    { text: 'Patrons ask for bonuses, not stones. Once your cards meet what a patron asks, the patron joins you for three points.', ring: 'patrons' },
    { text: 'You don\'t spend a turn on it. It happens on its own at the end of your turn.', ring: 'patrons' },
  ] },
  { id: 'ending', clip: { capture: 'ending', from: 4380 }, lines: [
    { text: 'When a guild reaches fifteen points, the round is played out to the end, so every guild has had the same number of turns.', ring: 'myMat' },
    { text: 'After that, the most points wins. On a tie, the guild with fewer cards wins.', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'ending', from: 1600 }, lines: [
    { text: 'A couple of tips. Cheap cards early build your bonuses, and bonuses make later cards cheap.', ring: 'cheapRow' },
    { text: 'Set aside a card the computer needs before it can take it.', ring: 'cpuMat' },
    { text: 'And watch the patrons. A few cards of the right colors bring three points without spending a turn.', ring: 'patrons' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to run your guild. Have fun!' },
  ] },
];
