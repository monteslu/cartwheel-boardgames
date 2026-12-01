// Cupola's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job of 2026-12-01, so the script stands alone without out/; a newer
// out/tutorial/cupola/main-built.json (a rebuild) takes their place.
const BUILT = {"main":[{"name":"scene goal","frame":4},{"name":"scene gifts","frame":762},{"name":"scene terrace","frame":1274},{"name":"scene place","frame":2061},{"name":"placed 1","frame":2558},{"name":"placed 2","frame":2769},{"name":"scene turn","frame":3247},{"name":"scene cpu","frame":4486},{"name":"scene levels","frame":5057},{"name":"cupola turn","frame":6730},{"name":"capped","frame":7049},{"name":"win turn","frame":7439},{"name":"over","frame":7893}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/cupola/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}

export const meta = {
  game: 'cupola',
  title: 'Cupola',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#3f7fd6',
  tagline: 'Build the towers of a sunny island, and be the first to climb to the top.',
};

const LOG = ['cu.phase', 'cu.seat', 'cu.ply', 'cu.winner', 'cu.win_how', 'cu.help', 'cu.setup', 'cu.lit', 'cu.cursor', 'cu.heights',
  'cu.pad_kinds', 'cu.person_moves', 'cu.cpu_moves'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.63, at: [0.60, 6.23, 9.29] },
  gifts: { dur: 8.22, at: [0.60] },
  terrace: { dur: 13.44, at: [0.60, 7.49, 9.46] },
  place: { dur: 19.76, at: [0.60, 6.03, 11.15, 13.81] },
  turn: { dur: 22.68, at: [0.60, 3.79, 6.00, 9.03, 11.38, 15.40] },
  cpu: { dur: 9.52, at: [0.60, 3.96] },
  levels: { dur: 16.92, at: [0.60, 4.61, 9.14, 13.73] },
  cupola: { dur: 18.18, at: [0.60, 4.16, 8.56, 13.84] },
  win: { dur: 24.69, at: [0.60, 6.32, 12.40, 17.16, 21.78] },
};
const fr = (s) => Math.round(s * 60);
const FRAMES = 9500;
/** a mark's frame in the schedule last built (out/tutorial/cupola/main-built.json), else the fallback */
function fromMark(name, fallback, after = 0) {
  try {
    const m = JSON.parse(builtText('main')).marks.find((x) => x.name === name);
    if (m) return m.frame + after;
  } catch { /* not built here yet */ }
  return fallback;
}
/** frames after marks: [mark name, seconds after it] (a mark the build did not reach gives nothing) */
function marksAt(list) {
  let marks;
  try { marks = JSON.parse(builtText('main')).marks; } catch { return []; }
  const out = [];
  for (const [name, sec] of list) {
    const m = marks.find((x) => x.name === name);
    if (m) out.push(Math.min(FRAMES, m.frame + fr(sec)));
  }
  return [...new Set(out)].sort((a, b) => a - b);
}
/** an expect entry at a mark (one that fails when the build did not reach it) */
function expectAt(name, sec, state, why) {
  const f = marksAt([[name, sec]])[0];
  return f === undefined ? { frame: FRAMES, state: { [`mark ${name}`]: (v) => v === 'reached' }, why: `${why} (the build never reached it)` } : { frame: f, state, why };
}

// the rules' phases (src/rules.h) and what a lit target does (cu.target_kind, src/game.h): 100 choose a builder, else
// the decision: 0 set a builder out, 1 step, 2 step onto a rival (gifts), 3 build a level, 4 build a cupola
const PH_PLACE = 1, PH_MOVE = 2, PH_BUILD = 4;
const K_PLACE = 0, K_STEP = 1, K_BUILD = 3, K_CUPOLA = 4, K_PICK = 100, DOME = 4;
const xy = (c) => [c % 5, Math.floor(c / 5)];
const near = (a, b) => { const [ax, ay] = xy(a), [bx, by] = xy(b); return a !== b && Math.abs(ax - bx) <= 1 && Math.abs(ay - by) <= 1; };
const centre = (c) => { const [x, y] = xy(c); return Math.abs(x - 2) + Math.abs(y - 2); };

/** a press at an exact frame: run up to it, then press (at once when that frame has passed) */
async function pressAt(play, at, button = 'south') {
  const now = await play.now();
  if (at - 4 < now) at = now + 4;
  await play.until(at - 4);
  await play.tap(button);
}
/** the person (seat 0, the red side) may choose now */
const mine = (s) => s['cu.seat'] === 0 && !s['cu.help'] && !s['cu.setup'] && s['cu.winner'] === 0 && s['cu.lit'] > 0;
/** the lit targets (indexes 0..24 are the spaces) and what each does */
const lit = (s) => s['cu.target_kind'].map((k, t) => [t, k]).filter(([t, k]) => t < 25 && k >= 0 && s['cu.target_op'][t] > 0);
/** step the cursor through the lit choices with the shoulder, one press at a time, to target t */
async function stepTo(play, t) {
  for (let n = 0; n < 30; n++) {
    if ((await play.state())['cu.cursor'] === t) return;
    await play.tap('r', { after: 2, len: 3, settle: 9 });
  }
  throw new Error(`the cursor never reached space ${t}`);
}
/** one scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 120)}`); }
}
/** the choice a careful player makes now, as a space (target), with what it is */
function choose(s, from) {
  const h = s['cu.heights'], L = lit(s);
  if (!L.length) return null;
  const kinds = new Set(L.map(([, k]) => k));
  if (kinds.has(K_PLACE)) return L.filter(([, k]) => k === K_PLACE).sort((a, b) => centre(a[0]) - centre(b[0]))[0][0];
  if (kinds.has(K_PICK)) {
    // the builder with the highest space it could climb to
    const reach = (b) => Math.max(-1, ...Array.from({ length: 25 }, (_, c) => c).filter((c) => near(b, c) && h[c] < DOME && h[c] <= h[b] + 1).map((c) => h[c]));
    return L.filter(([, k]) => k === K_PICK).map(([t]) => t).sort((a, b) => reach(b) - reach(a) || h[b] - h[a])[0];
  }
  if (kinds.has(K_STEP)) return L.filter(([, k]) => k === K_STEP).map(([t]) => t).sort((a, b) => h[b] - h[a] || centre(a) - centre(b))[0];
  // a build: cap a tower of three; else raise a space to one step above where the builder stands (never a third level
  // unless the builder stands on two); else the lowest space
  const my = from >= 0 ? h[from] : 0;
  const builds = L.filter(([, k]) => k === K_BUILD || k === K_CUPOLA).map(([t, k]) => [t, k]);
  const cap = builds.find(([, k]) => k === K_CUPOLA);
  if (cap && my < 2) return cap[0];
  const up = builds.filter(([t, k]) => k === K_BUILD && h[t] + 1 === my + 1 && (h[t] + 1 < 3 || my >= 2));
  if (up.length) return up.sort((a, b) => centre(a[0]) - centre(b[0]))[0][0];
  return builds.filter(([t, k]) => k === K_BUILD && h[t] + 1 < 3).sort((a, b) => h[a[0]] - h[b[0]])[0]?.[0] ?? builds[0][0];
}
/** take the careful choice at frame `at` (or as soon as it is lit); returns the space */
async function take(play, at, from = -1) {
  const s = await play.waitFor(mine, { every: 3, what: 'a choice to make' });
  const t = choose(s, from);
  if (t === null || t === undefined) throw new Error('nothing lit');
  await stepTo(play, t);
  await pressAt(play, at ?? (await play.now()) + 30);
  return t;
}
/** one whole turn at a player's pace: a builder, a step, a build */
async function turn(play) {
  await takePlan(play);
  const to = await takePlan(play);
  const h0 = (await play.state())['cu.heights'];
  await play.wait(20);
  const b = await takePlan(play, undefined, to);
  const s = await play.state();
  return { to, built: b, h: s['cu.heights'], up: h0[to] };
}

// The person's decisions in this match, worked out headless with the game's own rules and search (rules.c; the Easy
// computer seeded as bk_cpu seeds it, CUPOLA_SEED 156; the person a careful search that caps the tower of three the
// computer raises beside its own builder on level two). Keyed by the ply: a builder set out on a space, or a turn's
// [builder's space, step to] and then its build; with the heights before each turn, as a check that the cart plays
// the same match (off the plan, the person goes on with choose()).
const PLAN = {
  0: 7, 1: 12,
  4: [12, 17, '0000000000000000000000000'], 5: 21,
  8: [7, 12, '0000000000000000000002000'], 9: 6,
  12: [17, 11, '0000002000000000000002000'], 13: 5,
  16: [11, 5, '0000012000000000000002100'], 17: 0,
  20: [5, 6, '1000012000000000000002110'], 21: 5,
  24: [12, 11, '1000022000000000000002210'], 25: 15,
  28: [11, 15, '1000022000000001000003210'], 29: 21, // the cupola on the tower of three the computer just raised
  32: [15, 11, '1000022010000001000004210'], 33: 5,
  36: [6, 5, '1001032010000001000004210'], // up from level two onto level three: the win
};
const DOMED = 21; // the space the cupola caps
/** the space the plan takes now (null off the plan) */
function planned(s) {
  const p = PLAN[s['cu.ply']], kinds = new Set(lit(s).map(([, k]) => k));
  if (p === undefined) return null;
  if (typeof p === 'number') return p;
  if (s['cu.heights'].join('') !== p[2]) return null;
  return kinds.has(K_PICK) ? p[0] : p[1];
}
/** the plan's choice (or, off it, the careful one) at frame `at` (or as soon as it is lit); returns the space */
async function takePlan(play, at, from = -1) {
  const s = await play.waitFor(mine, { every: 3, what: 'a choice to make' });
  let t = planned(s);
  if (t === null || !lit(s).some(([c]) => c === t)) {
    if (!offPlan) { offPlan = true; await play.mark(`OFF PLAN at ply ${s['cu.ply']}: heights ${s['cu.heights'].join('')}`); }
    t = choose(s, from);
  }
  if (t === null || t === undefined) throw new Error('nothing lit');
  await stepTo(play, t);
  await pressAt(play, at ?? (await play.now()) + 24);
  return t;
}
let offPlan = false;

export const captures = {
  // The red side (a person on one pad) against the dark blue side (an Easy computer), the basic rules (no gifts, no
  // setup card), match seed 156. The how-to-play card opens with the match: its first page for the goal, its second
  // for the gifts, then confirm shuts it. The first builders and the first turn go at the narration's pace; then the
  // person plays the plan above. The computer raises a tower to level three beside its own builder on level two; on its
  // next turn the person caps it with a cupola, as the cupola scene's second line begins; later the person's builder on
  // level two steps up onto a tower of three and wins, as the win scene's second line begins.
  main: {
    app: 'cupola',
    seed: 1,
    env: { CUPOLA_SEATS: 'p,c0', CUPOLA_GIFTS: '0', CUPOLA_SEED: '156' },
    log: LOG,
    frames: FRAMES,
    pad: [[798, 'right'], [1259, 'south'], [2063, 'r'], [2077, 'r'], [2091, 'r'], [2105, 'r'], [2119, 'r'], [2133, 'r'], [2147, 'r'], [2161, 'r'], [2175, 'r'], [2189, 'r'], [2203, 'r'], [2217, 'r'], [2231, 'r'], [2245, 'r'], [2259, 'r'], [2273, 'r'], [2287, 'r'], [2301, 'r'], [2315, 'r'], [2329, 'r'], [2543, 'south'], [2560, 'r'], [2574, 'r'], [2588, 'r'], [2602, 'r'], [2616, 'r'], [2630, 'r'], [2644, 'r'], [2658, 'r'], [2672, 'r'], [2754, 'south'], [3558, 'south'], [3575, 'r'], [3589, 'r'], [3603, 'r'], [4086, 'south'], [4103, 'r'], [4117, 'r'], [4131, 'r'], [4471, 'south'], [5101, 'south'], [5118, 'r'], [5132, 'r'], [5146, 'r'], [5160, 'r'], [5174, 'r'], [5210, 'south'], [5247, 'r'], [5261, 'r'], [5275, 'r'], [5289, 'r'], [5325, 'south'], [5464, 'r'], [5500, 'south'], [5539, 'south'], [5576, 'r'], [5590, 'r'], [5604, 'r'], [5640, 'south'], [5761, 'r'], [5797, 'south'], [5814, 'r'], [5828, 'r'], [5842, 'r'], [5878, 'south'], [5937, 'south'], [6076, 'r'], [6112, 'south'], [6129, 'r'], [6143, 'r'], [6179, 'south'], [6216, 'r'], [6230, 'r'], [6266, 'south'], [6436, 'south'], [6475, 'south'], [6512, 'r'], [6526, 'r'], [6540, 'r'], [6554, 'r'], [6568, 'r'], [6604, 'south'], [6830, 'south'], [6847, 'r'], [6861, 'r'], [6914, 'south'], [6931, 'r'], [6945, 'r'], [6959, 'r'], [6973, 'r'], [7034, 'south'], [7164, 'r'], [7200, 'south'], [7217, 'r'], [7253, 'south'], [7290, 'r'], [7304, 'r'], [7340, 'south'], [7441, 'r'], [7782, 'south'], [7799, 'r'], [7813, 'r'], [7878, 'south']],
    expect: [
      { frame: 4000, state: { 'cu.help': 0, 'cu.phase': (p) => p >= PH_MOVE }, why: 'the card shut, both sides set out' },
      expectAt('scene cpu', 0, { 'cu.seat': 1, 'cu.ply': 6 }, 'the computer\'s clip starts on its own turn'),
      expectAt('cupola turn', 0, { 'cu.seat': 0, 'cu.heights': (h) => h[DOMED] === 3, 'cu.winner': 0 }, 'the computer raised the tower to level three'),
      expectAt('capped', 0.5, { 'cu.heights': (h) => h[DOMED] === DOME, 'cu.pad_kinds': (k) => k[3] === 7 }, 'the person capped it with a cupola (her seventh build)'),
      expectAt('over', 0.2, { 'cu.winner': 1, 'cu.win_how': 1, 'cu.pad_kinds': (k) => k[0] === 2 && k[1] === 9 && k[3] === 8 }, 'the person won by climbing onto level three'),
      { frame: FRAMES, state: { 'cu.winner': 1 }, why: 'the person won' },
    ],
    shots: [300, 800, 1300, 1800, 2300, 2800, 3200, 3600, 4000, 4400, 4800, ...marksAt([['scene levels', 3], ['scene levels', 12], ['cupola turn', 0],
      ['cupola turn', T.cupola.at[1] + 1.5], ['capped', 0.5], ['capped', 4], ['win turn', 1], ['win turn', T.win.at[1] + 1.0], ['over', 1], ['over', 8]])],
    async build(play) {
      const S = {};
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => x['cu.help'] === 1, { every: 2, what: 'the how-to-play card' });
        S.goal = s['cw.frame'];
        await play.mark('scene goal');
      });
      await step(play, 'gifts', async () => {
        S.gifts = S.goal + fr(T.goal.dur);
        await play.until(S.gifts); await play.mark('scene gifts');
        await pressAt(play, S.gifts + fr(0.6), 'right');
      });
      await step(play, 'terrace', async () => {
        S.terrace = S.gifts + fr(T.gifts.dur);
        await play.until(S.terrace);
        await pressAt(play, S.terrace + 4);
        await play.mark('scene terrace');
      });
      // the red builders set out at the narration's pace, then the computer's
      await step(play, 'place', async () => {
        S.place = S.terrace + fr(T.terrace.dur);
        await play.until(S.place); await play.mark('scene place');
        await takePlan(play, S.place + fr(T.place.at[1] + 2.0));
        await play.mark('placed 1');
        await takePlan(play, S.place + fr(T.place.at[2] + 0.4));
        await play.mark('placed 2');
      });
      // the first turn at the narration's pace
      await step(play, 'turn', async () => {
        await play.waitFor((x) => mine(x) && x['cu.phase'] === PH_MOVE, { every: 3, what: 'the first turn' });
        S.turn = Math.max(await play.now() + 10, S.place + fr(T.place.dur));
        await play.until(S.turn); await play.mark('scene turn');
        await takePlan(play, S.turn + fr(T.turn.at[1] + 1.4));            // a builder
        const to = await takePlan(play, S.turn + fr(T.turn.at[4] + 2.6)); // its step
        await takePlan(play, S.turn + fr(T.turn.at[5] + 5.0), to);       // the build
        S.cpu = S.turn + fr(T.turn.dur);
      });
      // the computer's own turn: its clip starts as its turn does
      await step(play, 'cpu', async () => {
        await play.waitFor((x) => x['cu.seat'] === 1 && x['cu.ply'] >= 6, { every: 1, limit: 2400, what: 'the computer\'s turn' });
        await play.mark('scene cpu');
        S.levels = (await play.now()) + fr(T.cpu.dur);
      });
      // the match goes on: the person's turns at a player's pace, the cupola and the win at the narration's
      await step(play, 'play', async () => {
        await play.until(Math.max(await play.now(), S.levels || 0)); await play.mark('scene levels');
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || x['cu.winner'] !== 0 || x['cw.frame'] >= FRAMES - 1500, { every: 3, what: 'a turn or the end', limit: FRAMES });
          if (s['cu.winner'] !== 0) break;
          if (s['cw.frame'] >= FRAMES - 1500) throw new Error(`no side had won by frame ${FRAMES - 1500}`);
          const ply = s['cu.ply'];
          if (ply === 28) {
            // the tower of three the computer just raised: the clip starts a little before its build landed
            await play.mark('cupola turn');
            const F = s['cw.frame'] - fr(1.5);
            await takePlan(play, F + fr(T.cupola.at[1] - 1.0));
            const to = await takePlan(play, F + fr(T.cupola.at[1] + 0.4));
            await takePlan(play, F + fr(T.cupola.at[1] + 2.4), to);
            await play.mark('capped');
          } else if (ply === 36) {
            await play.mark('win turn');
            const F = s['cw.frame'];
            await takePlan(play, F + fr(T.win.at[1] - 0.6));
            await takePlan(play, F + fr(T.win.at[1] + 1.0));
          } else {
            await play.wait(20);
            await turn(play);
          }
        }
        await play.mark('over');
      });
      await play.until(FRAMES);
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the pool job's shots (main 300, 4800, 6400, 6800). The camera
// stays put through the match.
export const targets = {
  help: { box: [258, 160, 1406, 706] },         // the how-to-play card (both pages)
  terrace: { box: [430, 170, 1065, 730] },
  panels: { box: [380, 18, 1160, 148] },        // Coral's and Ink's panels
  panelCoral: { box: [380, 18, 570, 148] },
  status: { box: [680, 182, 565, 58] },         // what the side to play chooses now
  lastMove: { box: [20, 935, 530, 52] },        // what just happened
  prompt: { box: [233, 1005, 1455, 60] },
  // the tower the computer raises to level 3 (DOMED, space 21) and the cupola on it: its corners projected with the cart's
  // camera (main.c position and look-at, main.cwscene fov 40, the whole frame), which put the old space 8 box within 10 px
  // of its measured one; padded about 8 px
  towerThree: { box: [670, 500, 207, 325] },
  result: { box: [400, 128, 1130, 188] },       // the result banner
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Cupola.' },
    { text: 'Two sides of builders raise white towers on a stone terrace, high on a sunny island.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('scene goal', 4) }, lines: [
    { text: 'Your goal is simple: be the first to step one of your builders up onto the third level of a tower.', ring: 'help' },
    { text: 'There is no luck in this game, just clever building.', ring: 'help' },
    { text: 'This card shows the rules whenever you need them.', ring: 'help' },
  ] },
  { id: 'gifts', clip: { capture: 'main', from: fromMark('scene gifts', 762) }, lines: [
    { text: 'Its second page lists gifts: special powers you can add once you know the game. Today we play the basic rules.', ring: 'help' },
  ] },
  { id: 'terrace', clip: { capture: 'main', from: fromMark('scene terrace', 1274) }, lines: [
    { text: 'Here is the terrace, five spaces by five. We play the red builders, against the computer\'s dark blue ones.', ring: ['terrace', 'panels'] },
    { text: 'Each side has two builders.', ring: 'panels' },
    { text: 'The panels at the top show each side, and who is playing it.', ring: 'panels' },
  ] },
  { id: 'place', clip: { capture: 'main', from: fromMark('scene place', 2061) }, lines: [
    { text: 'First, each side sets out its two builders, one at a time, on any empty spaces.', ring: 'terrace' },
    { text: 'The lit spaces are your choices, and a see through builder shows where yours will stand.', ring: 'terrace' },
    { text: 'Then the computer sets out its two builders.', ring: 'terrace' },
    { text: 'Spaces near the middle are a strong start: from there, you can reach the most of the terrace.', ring: 'terrace' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: fromMark('scene turn', 3247), to: fromMark('scene cpu', 4600) }, lines: [
    { text: 'Every turn has two parts: a step, then a build.', ring: 'status' },
    { text: 'First, choose one of your builders.', ring: 'terrace' },
    { text: 'Then step it to any of the eight spaces around it.', ring: 'terrace' },
    { text: 'Only the spaces you may choose light up.', ring: 'terrace' },
    { text: 'You may climb up one level at most, and step down as far as you like.', ring: 'terrace' },
    { text: 'Then build one level on any space next to where your builder now stands. A see through level shows what will rise.', ring: 'terrace' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: fromMark('scene cpu', 4608) }, lines: [
    { text: 'Now the computer steps and builds, by the same rules.', ring: 'status' },
    { text: 'Either side may build on any free space, so a tower you start can help your rival too.', ring: 'terrace' },
  ] },
  { id: 'levels', clip: { capture: 'main', from: fromMark('scene levels', 5179) }, lines: [
    { text: 'Turn by turn, the towers grow: one level, then two, then three.', ring: 'terrace' },
    { text: 'Point at any space, or move the cursor onto it, to read how high it is.', ring: 'terrace' },
    { text: 'Climb as you go. A builder on a tower of two is one step from winning.', ring: 'terrace' },
    { text: 'The line at the bottom tells you what just happened.', ring: 'lastMove', caption: 'top' },
  ] },
  { id: 'cupola', clip: { capture: 'main', from: fromMark('cupola turn', 8000, -fr(1.5)) }, lines: [
    { text: 'Look: the computer just raised this tower to level three.', ring: ['towerThree', 'lastMove'], caption: 'top' },
    { text: 'Build on a tower of three, and you cap it with a cupola: a blue dome.', ring: 'towerThree' },
    { text: 'Nobody may stand on a cupola, so capping a tower stops your rival from climbing it.', ring: 'towerThree' },
    { text: 'Once a cupola is placed, it stays there for the rest of the game.', ring: 'terrace' },
  ] },
  { id: 'win', clip: { capture: 'main', from: fromMark('win turn', 9500) }, lines: [
    { text: 'The computer\'s builder stood on level two, right beside it, so the cupola stopped its climb.', ring: 'towerThree' },
    { text: 'A few turns later, our builder on a tower of two steps up onto level three, and wins at once.', ring: 'result' },
    { text: 'A builder on a tower of two, next to a tower of three, wins on its next step.', ring: 'terrace' },
    { text: 'And a side that cannot step and build when its turn comes is out of the game.', ring: 'terrace' },
    { text: 'So always leave your builders room to move.', ring: 'terrace' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: fromMark('over', 10000, 60) }, lines: [
    { text: 'A few tips. Keep your builders high. Standing on a tower of two keeps a win in reach.', ring: 'terrace' },
    { text: 'Never build a third level right next to a rival who stands on two.', ring: 'terrace' },
    { text: 'Before every build, look at what your rival could reach on their next turn.', ring: 'terrace' },
    { text: 'When nothing looks good, build low, and away from your rival.', ring: 'terrace' },
    { text: 'And keep a cupola ready for any tower your rival could climb.', ring: 'terrace' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to climb. Have fun!' },
  ] },
];
