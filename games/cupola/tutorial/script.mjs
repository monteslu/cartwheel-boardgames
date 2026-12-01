// Cupola's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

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
};
const fr = (s) => Math.round(s * 60);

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
  await take(play);
  const to = await take(play);
  const h0 = (await play.state())['cu.heights'];
  await play.wait(20);
  const b = await take(play, undefined, to);
  const s = await play.state();
  return { to, built: b, h: s['cu.heights'], up: h0[to] };
}

export const captures = {
  // The red side (a person on one pad) against the dark blue side (an Easy computer), the basic rules (no gifts, no
  // setup card), match seed 2026. The how-to-play card opens with the match: its first page for the goal, its second
  // for the gifts, then confirm shuts it. The first builders and the first turn go at the narration's pace; then the
  // person plays by a simple rule of thumb (climb when it can, cap a tower of three while it stands low, never raise a third
  // level unless it stands on two) until a side wins. With seed 2026 it steps away from the tower of three the computer
  // raises beside it, and the computer climbs it and wins (the cupola and win scenes say so).
  main: {
    app: 'cupola',
    seed: 1,
    env: { CUPOLA_SEATS: 'p,c0', CUPOLA_GIFTS: '0', CUPOLA_SEED: '2026' },
    log: LOG,
    frames: 9000,
    pad: [[798, 'right'], [1259, 'south'], [2543, 'south'], [2754, 'south'], [3249, 'r'], [3558, 'south'], [4086, 'south'], [4103, 'r'], [4117, 'r'], [4131, 'r'], [4471, 'south'], [5211, 'r'], [5253, 'south'], [5270, 'r'], [5284, 'r'], [5298, 'r'], [5340, 'south'], [5377, 'r'], [5391, 'r'], [5405, 'r'], [5419, 'r'], [5433, 'r'], [5475, 'south'], [5626, 'r'], [5668, 'south'], [5685, 'r'], [5699, 'r'], [5713, 'r'], [5727, 'r'], [5741, 'r'], [5783, 'south'], [5820, 'r'], [5834, 'r'], [5848, 'r'], [5890, 'south'], [6069, 'south'], [6086, 'r'], [6100, 'r'], [6114, 'r'], [6156, 'south'], [6221, 'south'], [6400, 'south'], [6417, 'r'], [6431, 'r'], [6445, 'r'], [6487, 'south'], [6552, 'south']],
    expect: [
      { frame: 4000, state: { 'cu.help': 0, 'cu.phase': (p) => p >= PH_MOVE }, why: 'the card shut, both sides set out' },
      { frame: 9000, state: { 'cu.winner': (w) => w > 0, 'cu.pad_kinds': (k) => k[0] === 2 && k[1] >= 3 && k[3] >= 3 }, why: 'a side won; the person set out two builders and made three turns or more' },
    ],
    shots: [300, 800, 1300, 1800, 2300, 2800, 3200, 3600, 4000, 4400, 4800, 5200, 5600, 6000, 6400, 6800, 7200, 7600, 8000, 8400, 8990],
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
        await take(play, S.place + fr(T.place.at[1] + 2.0));
        await play.mark('placed 1');
        await take(play, S.place + fr(T.place.at[2] + 0.4));
        await play.mark('placed 2');
      });
      // the first turn at the narration's pace
      await step(play, 'turn', async () => {
        await play.waitFor((x) => mine(x) && x['cu.phase'] === PH_MOVE, { every: 3, what: 'the first turn' });
        S.turn = Math.max(await play.now() + 10, S.place + fr(T.place.dur));
        await play.until(S.turn); await play.mark('scene turn');
        await take(play, S.turn + fr(T.turn.at[1] + 1.4));            // a builder
        const to = await take(play, S.turn + fr(T.turn.at[4] + 2.6)); // its step
        await take(play, S.turn + fr(T.turn.at[5] + 5.0), to);       // the build
        S.cpu = S.turn + fr(T.turn.dur);
      });
      await step(play, 'cpu', async () => {
        await play.until(Math.max(await play.now(), S.cpu || 0)); await play.mark('scene cpu');
        S.levels = (await play.now()) + fr(T.cpu.dur);
      });
      // the match goes on
      await step(play, 'play', async () => {
        await play.until(Math.max(await play.now(), S.levels || 0)); await play.mark('scene levels');
        let n = 0, capped = false, two = false;
        for (;;) {
          const s = await play.waitFor((x) => mine(x) || x['cu.winner'] !== 0 || x['cw.frame'] >= 8300, { every: 4, what: 'a turn or the end', limit: 9000 });
          if (s['cu.winner'] !== 0) break;
          if (s['cw.frame'] >= 8300) throw new Error('no side had won by frame 8300');
          if (!capped && s['cu.heights'].includes(DOME)) { capped = true; await play.mark('a cupola stands'); }
          if (!two && s['cu.heights'].some((v) => v === 2)) { two = true; await play.mark('a tower of two'); }
          await play.wait(30);
          const r = await turn(play);
          const after = await play.state();
          await play.mark(`turn ${++n}: stepped to ${r.to} (level ${r.up}), built on ${r.built}${!capped && after['cu.heights'].includes(DOME) ? ', a cupola' : ''}`);
          if (!capped && after['cu.heights'].includes(DOME)) capped = true;
        }
        await play.mark('over');
      });
      await play.until(Math.max((await play.now()) + 1, 9000));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the pool job's shots (main 300, 4800, 6400, 6800). The camera
// stays put through the match.
export const targets = {
  help: { box: [276, 156, 1380, 700] },         // the how-to-play card (both pages)
  terrace: { box: [430, 170, 1065, 730] },
  panels: { box: [380, 18, 1160, 148] },        // Coral's and Ink's panels
  panelCoral: { box: [380, 18, 570, 148] },
  status: { box: [680, 182, 565, 58] },         // what the side to play chooses now
  lastMove: { box: [20, 935, 415, 52] },        // what just happened
  prompt: { box: [233, 1005, 1455, 60] },
  towerThree: { box: [1036, 268, 146, 222] },   // the tower Ink raises to level 3 (cell 8), beside both builders
  result: { box: [400, 128, 1130, 188] },       // the result banner
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Cupola.' },
    { text: 'Two sides of builders raise white towers on a stone terrace, high on a sunny island.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 4 }, lines: [
    { text: 'Your goal is simple: be the first to step one of your builders up onto the third level of a tower.', ring: 'help' },
    { text: 'There is no luck in this game, just clever building.', ring: 'help' },
    { text: 'This card shows the rules whenever you need them.', ring: 'help' },
  ] },
  { id: 'gifts', clip: { capture: 'main', from: 762 }, lines: [
    { text: 'Its second page lists gifts: special powers you can add once you know the game. Today we play the basic rules.', ring: 'help' },
  ] },
  { id: 'terrace', clip: { capture: 'main', from: 1274 }, lines: [
    { text: 'Here is the terrace, five spaces by five. We play the red builders, against the computer\'s dark blue ones.', ring: ['terrace', 'panels'] },
    { text: 'Each side has two builders.', ring: 'panels' },
    { text: 'The panels at the top show each side, and who is playing it.', ring: 'panels' },
  ] },
  { id: 'place', clip: { capture: 'main', from: 2061 }, lines: [
    { text: 'First, each side sets out its two builders, one at a time, on any empty spaces.', ring: 'terrace' },
    { text: 'The lit spaces are your choices, and a see through builder shows where yours will stand.', ring: 'terrace' },
    { text: 'Then the computer sets out its two builders.', ring: 'terrace' },
    { text: 'Spaces near the middle are a strong start: from there, you can reach the most of the terrace.', ring: 'terrace' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 3247 }, lines: [
    { text: 'Every turn has two parts: a step, then a build.', ring: 'status' },
    { text: 'First, choose one of your builders.', ring: 'terrace' },
    { text: 'Then step it to any of the eight spaces around it.', ring: 'terrace' },
    { text: 'Only the spaces you may choose light up.', ring: 'terrace' },
    { text: 'You may climb up one level at most, and step down as far as you like.', ring: 'terrace' },
    { text: 'Then build one level on any space next to where your builder now stands. A see through level shows what will rise.', ring: 'terrace' },
  ] },
  { id: 'cpu', clip: { capture: 'main', from: 4608 }, lines: [
    { text: 'Now the computer steps and builds, by the same rules.', ring: 'status' },
    { text: 'Either side may build on any free space, so a tower you start can help your rival too.', ring: 'terrace' },
  ] },
  { id: 'levels', clip: { capture: 'main', from: 5179 }, lines: [
    { text: 'Turn by turn, the towers grow: one level, then two, then three.', ring: 'terrace' },
    { text: 'Point at any space, or move the cursor onto it, to read how high it is.', ring: 'terrace' },
    { text: 'Climb as you go. A builder on a tower of two is one step from winning.', ring: 'terrace' },
    { text: 'The line at the bottom tells you what just happened.', ring: 'lastMove' },
  ] },
  { id: 'cupola', clip: { capture: 'main', from: 6236, to: 6560 }, lines: [
    { text: 'Look: the computer just raised this tower to level three.', ring: ['towerThree', 'lastMove'] },
    { text: 'Build on a tower of three, and you cap it with a cupola: a blue dome.', ring: 'towerThree' },
    { text: 'Nobody may stand on a cupola, so capping a tower stops your rival from climbing it.', ring: 'towerThree' },
    { text: 'Once a cupola is placed, it stays there for the rest of the game.', ring: 'terrace' },
  ] },
  { id: 'win', clip: { capture: 'main', from: 6540 }, lines: [
    { text: 'Our builder stood right beside it, but we stepped away instead of capping it.', ring: 'towerThree' },
    { text: 'So the computer steps up onto level three, and wins at once.', ring: 'result' },
    { text: 'A builder on a tower of two, next to a tower of three, wins on its next step.', ring: 'terrace' },
    { text: 'And a side that cannot step and build when its turn comes is out of the game.', ring: 'terrace' },
    { text: 'So always leave your builders room to move.', ring: 'terrace' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 6700 }, lines: [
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
