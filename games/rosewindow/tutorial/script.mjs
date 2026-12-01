// Rose Window's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).
import { readFileSync } from 'node:fs';

// The build's marks (name and cart frame) from the pool job, so the script stands alone without out/; a newer
// out/tutorial/rosewindow/<capture>-built.json (a rebuild) takes their place.
const BUILT = {"ending":[{"name":"round 1","frame":108},{"name":"ghost","frame":124},{"name":"ghost","frame":214},{"name":"round 2","frame":294},{"name":"ghost","frame":420},{"name":"round 3","frame":560},{"name":"ghost","frame":604},{"name":"ghost","frame":692},{"name":"round 4","frame":784},{"name":"ghost","frame":828},{"name":"ghost","frame":886},{"name":"round 5","frame":964},{"name":"ghost","frame":980},{"name":"ghost","frame":1058},{"name":"round 6","frame":1150},{"name":"ghost","frame":1180},{"name":"ghost","frame":1210},{"name":"round 7","frame":1288},{"name":"ghost","frame":1346},{"name":"ghost","frame":1436},{"name":"round 8","frame":1514},{"name":"ghost","frame":1530},{"name":"ghost","frame":1614},{"name":"round 9","frame":1700},{"name":"ghost","frame":1730},{"name":"ghost","frame":1838},{"name":"round 10","frame":1912},{"name":"scene scoring","frame":1964},{"name":"end","frame":5400}],"main":[{"name":"scene goal","frame":44,"state":{"game.favour":[0,0]}},{"name":"scene frames","frame":820,"state":{"game.favour":[0,0]}},{"name":"scene table","frame":1663,"state":{"game.favour":[6,5]}},{"name":"scene pool","frame":2783,"state":{"game.favour":[6,5]}},{"name":"scene place","frame":3612,"state":{"game.favour":[6,5]}},{"name":"ghost","frame":3747,"state":{"game.favour":[6,5]}},{"name":"scene bram","frame":4345,"state":{"game.favour":[6,5]}},{"name":"scene rules","frame":4694,"state":{"game.favour":[6,5]}},{"name":"ghost","frame":4817,"state":{"game.favour":[6,5]}},{"name":"scene tools","frame":6024,"state":{"game.favour":[6,5]}},{"name":"on a tool","frame":6164,"state":{"game.favour":[6,5]}},{"name":"tool used","frame":6490,"state":{"game.favour":[5,5]}},{"name":"ghost","frame":6857,"state":{"game.favour":[5,5]}},{"name":"scene pass","frame":6952,"state":{"game.favour":[5,5]}},{"name":"passed","frame":7123,"state":{"game.favour":[5,5]}},{"name":"scene track","frame":7455,"state":{"game.favour":[5,5]}},{"name":"scene tips","frame":7820,"state":{"game.favour":[5,5]}},{"name":"ghost","frame":7888,"state":{"game.favour":[5,5]}},{"name":"ghost","frame":8140,"state":{"game.favour":[5,3]}},{"name":"ghost","frame":8508,"state":{"game.favour":[5,3]}},{"name":"ghost","frame":8614,"state":{"game.favour":[5,3]}},{"name":"end","frame":9600,"state":{"game.favour":[5,3]}}]};
function builtText(capture) {
  try { return readFileSync(new URL(`../../../out/tutorial/rosewindow/${capture}-built.json`, import.meta.url), 'utf8'); } catch (e) {
    if (BUILT[capture]) return JSON.stringify({ marks: BUILT[capture] });
    throw e;
  }
}
/** a build mark of a capture ({ name, frame, state }: the fallback keeps only the state fields the checks read), or null when it was not built here */
function markOf(capture, name) {
  try { return JSON.parse(builtText(capture)).marks.find((x) => x.name === name) || null; } catch { return null; }
}
/** a clip's first frame: a mark of the schedule last built plus `after` frames, else the fallback */
const fromMark = (capture, name, fallback, after = 0) => { const m = markOf(capture, name); return m ? Math.max(0, m.frame + after) : fallback; };
/** shots at the narrated moments: [mark name, seconds after it] from the schedule last built */
function shotsAt(capture, frames, list) {
  const out = [];
  for (const [name, sec] of list) {
    const m = markOf(capture, name);
    if (m) out.push(Math.max(1, Math.min(frames, m.frame + Math.round(sec * 60))));
  }
  return [...new Set(out)].sort((x, y) => x - y);
}

export const meta = {
  game: 'rosewindow',
  title: 'Rose Window',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#f2b24c',
  tagline: 'Draft glass dice and set them into a stained glass window lit from behind.',
};

const LOG = ['game.round', 'game.phase', 'game.turn', 'game.busy', 'game.plen', 'game.help', 'game.over', 'game.moves',
  'game.cpu_moves', 'game.person_kinds', 'game.favour', 'game.score', 'game.track_sum', 'game.winners', 'game.ntargets', 'game.cursor'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 12.94, at: [0.60, 4.21, 9.10] },
  frames: { dur: 14.14, at: [0.60, 6.57, 9.27] },
  table: { dur: 18.66, at: [0.60, 6.58, 9.98, 14.85] },
  pool: { dur: 13.82, at: [0.60, 6.05] },
  place: { dur: 12.22, at: [0.60, 3.91, 6.35, 9.38] },
  bram: { dur: 5.81, at: [0.60] },
  rules: { dur: 18.99, at: [0.60, 5.24, 11.08, 15.52] },
  tools: { dur: 15.47, at: [0.60, 6.98, 12.24] },
  pass: { dur: 8.39, at: [0.60, 3.57] },
  track: { dur: 6.09, at: [0.60] },
  tips: { dur: 16.30, at: [0.60, 4.91, 8.27, 12.47] },
};
const fr = (s) => Math.round(s * 60);

// the game's choice kinds (src/game.h): a choice's code is kind << 8 | index
const DIE = 1, TOOL = 3, BELL = 4;
const kindOf = (code) => code >> 8;

/** confirm (or another button) at an exact frame: run up to it, then press (at once when that frame has passed) */
async function pressAt(play, at, button = 'south') {
  const now = await play.now();
  if (at - 4 < now) at = now + 4;
  await play.until(at - 4);
  await play.tap(button);
}
/** the person (seat 0, Rosa) may choose: her turn, nothing moving, nothing chosen yet */
const mine = (s) => s['game.turn'] === 0 && s['game.ntargets'] > 0 && !s['game.busy'] && !s['game.over'] && !s['game.help'] && s['game.plen'] === 0;
/** the targets of one kind, as their indexes */
const ofKind = (s, k) => Array.from({ length: s['game.ntargets'] }, (_, i) => i).filter((i) => kindOf(s['game.target_code'][i]) === k);
/** walk the cursor with the d-pad to target i, one press at a time, toward it on the picture */
async function walkTo(play, i) {
  let s = await play.state();
  const want = s['game.target_code'][i];
  for (let n = 0; n < 24; n++) {
    if (s['game.cursor'] === want) return;
    const ci = s['game.target_code'].indexOf(s['game.cursor']);
    const px = s['game.target_px'];
    const dx = px[2 * i] - px[2 * ci], dy = px[2 * i + 1] - px[2 * ci + 1];
    await play.tap(Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up'), { after: 2, len: 3, settle: 9 });
    s = await play.state();
  }
  throw new Error(`the cursor never reached choice ${want}`);
}
/** one scene's steps: a failure is marked MISSED and the build carries on, so the rest still comes back */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String(e && e.message || e).slice(0, 120)}`); }
}
// Rosa's decisions, in order, as the choices she makes on the table (a choice's code is kind << 8 | index: a die in
// the pool, a pane of her window, a tool card, the bell, a frame). Played on seed 5 against a Normal Bram, these give the
// match worked out in the headless rules (the same moves, seat for seat): she takes the Heron frame, in round two
// uses the Tinter's Brush (one bead) to move a die and then sets one, and passes with her second pick. The main capture
// plays its first rounds; played to the end, the plan wins 43 to 39 there.
const PLAN = [[1537], [256, 528], [259, 523], [768, 523, 522], [258, 518], [1024], [258, 514], [259, 512], [259, 527], [257, 515],
  [256, 520], [257, 526], [258, 516], [257, 521], [259, 530], [257, 524], [258, 531], [768, 515, 517], [259, 515], [259, 513],
  [768, 520, 525], [256, 520], [1024], [1024]];
/** the plan's next decision, one choice at a time: walk the cursor to it, then confirm (at the frame given for that
 * choice, else at once); a choice the table does not offer stops the build there */
async function enter(play, k, at = []) {
  const steps = PLAN[k];
  if (!steps) throw new Error(`no decision ${k} in the plan`);
  const moves = (await play.state())['game.moves'];
  for (let j = 0; j < steps.length; j++) {
    const s = await play.state();
    const codes = s['game.target_code'].slice(0, s['game.ntargets']);
    const i = codes.indexOf(steps[j]);
    if (i < 0) throw new Error(`decision ${k}: choice ${steps[j]} is not offered (${codes.join(',')})`);
    await walkTo(play, i);
    if (at[j]) await pressAt(play, at[j]); else await play.tap('south', { after: 3, len: 3, settle: 4 });
    if (j + 1 < steps.length) {
      await play.waitFor((x) => x['game.plen'] === j + 1 && !x['game.busy'], { every: 1, limit: 60, what: `decision ${k}: choice ${j + 1} taken` });
      if (j === 0 && kindOf(steps[0]) === DIE) await play.mark('ghost');
    }
  }
  await play.waitFor((x) => x['game.moves'] > moves, { every: 1, limit: 120, what: `decision ${k} played` });
}

export const captures = {
  // Rosa (a person on one pad) against Bram (a Normal computer), game seed 5. She waits on each choice while it is
  // explained, then makes the plan's choice by walking the cursor to it: her frame, her dice, in round two a tool card
  // (the Tinter's Brush moves one of her dice) and then a die, then the bell to pass with her second pick.
  main: {
    app: 'rosewindow',
    seed: 1,
    env: { ROSEWINDOW_SEATS: 'p,c1', ROSEWINDOW_SEED: '5' },
    log: LOG,
    frames: 9600,
    pad: [[1538, 'right'], [1620, 'south'], [3732, 'south'], [3749, 'down'], [4223, 'south'], [4802, 'south'], [5785, 'south'], [6110, 'right'], [6124, 'right'], [6138, 'right'], [6152, 'up'], [6455, 'south'], [6473, 'south'], [6483, 'south'], [6784, 'right'], [6842, 'south'], [6922, 'south'], [7008, 'right'], [7022, 'right'], [7036, 'right'], [7108, 'south'], [7852, 'right'], [7866, 'right'], [7881, 'south'], [7910, 'south'], [8133, 'south'], [8190, 'south'], [8472, 'right'], [8486, 'right'], [8501, 'south'], [8510, 'left'], [8530, 'south'], [8592, 'right'], [8607, 'south'], [8650, 'south']],
    get expect() {
      const out = [];
      const on = markOf('main', 'on a tool'), used = markOf('main', 'tool used'), passed = markOf('main', 'passed');
      if (on && used) out.push({ frame: used.frame + 40, state: { 'game.person_kinds': (k) => k[2] === 1, 'game.favour': (f) => f[0] === on.state['game.favour'][0] - 1 }, why: 'Rosa used a tool card and paid one bead' });
      if (passed) out.push({ frame: passed.frame + 40, state: { 'game.person_kinds': (k) => k[1] === 1 && k[2] === 1 }, why: 'Rosa rang the bell and passed' });
      out.push({ frame: 9600, state: { 'game.round': (r) => r >= 3, 'game.person_kinds': (k) => k[3] === 1 && k[0] >= 5 && k[1] === 1 && k[2] === 1 }, why: 'round three: Rosa chose a frame, set five dice or more, used a tool and passed' });
      return out;
    },
    get shots() {
      return shotsAt('main', 9600, [['scene goal', 3], ['scene frames', 2], ['scene frames', 13.5], ['scene table', 3], ['scene pool', 3], ['scene place', 2.5],
        ['ghost', 3], ['scene place', 11.5], ['scene bram', 3], ['scene rules', 3], ['scene rules', 18], ['scene tools', 2], ['on a tool', 1.5],
        ['tool used', 0.3], ['tool used', 1.5], ['scene tools', 14.5], ['scene pass', 1.5], ['passed', 0.5], ['passed', 2], ['scene track', 3],
        ['scene tips', 3], ['scene tips', 12]]);
    },
    async build(play) {
      const S = {};
      let k = 0;
      // the frame choice: Rosa's two frames, left while the goal and the frames are explained, then the plan's
      await step(play, 'goal', async () => {
        const s = await play.waitFor(mine, { every: 2, what: 'the frame choice' });
        S.goal = s['cw.frame'];
        await play.mark('scene goal');
      });
      await step(play, 'frames', async () => {
        const F = S.goal + fr(T.goal.dur);
        await play.until(F); await play.mark('scene frames');
        await play.until(F + fr(T.frames.dur - 2.2));
        await enter(play, k++, [F + fr(T.frames.dur - 0.8)]);
      });
      // Bram chooses his frame and the first dice roll out: the table is explained over the roll
      await step(play, 'table', async () => {
        await play.waitFor((s) => s['game.phase'] === 1, { every: 2, what: 'the draft' });
        S.table = await play.now();
        await play.mark('scene table');
      });
      await step(play, 'pool', async () => {
        await play.waitFor(mine, { every: 4, what: "Rosa's first pick" });
        S.pool = Math.max(await play.now() + 10, S.table + fr(T.table.dur));
        await play.until(S.pool); await play.mark('scene pool');
      });
      await step(play, 'place', async () => {
        const P = S.pool + fr(T.pool.dur);
        await play.until(P); await play.mark('scene place');
        await play.until(P + fr(T.place.at[0] + 0.6));
        await enter(play, k++, [P + fr(T.place.at[0] + 1.4), P + fr(T.place.at[3] + 0.8)]);
        S.bram = P + fr(T.place.dur);
      });
      // Bram picks twice (the order turns around), then Rosa's second pick of round one
      await step(play, 'bram', async () => {
        await play.until(S.bram); await play.mark('scene bram');
      });
      await step(play, 'rules', async () => {
        await play.waitFor(mine, { every: 4, what: "Rosa's second pick" });
        const R = Math.max(await play.now() + 10, S.bram + fr(T.bram.dur));
        await play.until(R); await play.mark('scene rules');
        await play.until(R + fr(T.rules.at[0] + 0.4));
        await enter(play, k++, [R + fr(T.rules.at[0] + 1.2), R + fr(T.rules.dur - 0.8)]);
      });
      // round two, Rosa's first pick: the cursor rests on the tool card, she uses it (a bead paid, one of her dice
      // moved), then she sets a die
      await step(play, 'tools', async () => {
        const s = await play.waitFor((x) => mine(x) && x['game.round'] === 2, { every: 4, what: "Rosa's first pick of round two" });
        S.tools = s['cw.frame'] + 20;
        await play.until(S.tools); await play.mark('scene tools');
        await play.until(S.tools + fr(T.tools.at[0] + 0.8));
        const tool = (await play.state())['game.target_code'].indexOf(PLAN[k][0]);
        if (tool < 0) throw new Error('the tool card of the plan is not lit');
        await walkTo(play, tool);
        await play.mark('on a tool');
        await play.until(S.tools + fr(T.tools.at[1] - 0.4));
        await enter(play, k++, [S.tools + fr(T.tools.at[1] + 0.2)]);
        await play.mark('tool used');
        await play.waitFor(mine, { every: 2, what: 'Rosa to set a die after the tool' });
        await play.until(S.tools + fr(T.tools.at[2] + 0.4));
        await enter(play, k++, [S.tools + fr(T.tools.at[2] + 1.4), S.tools + fr(T.tools.dur - 0.5)]);
      });
      // her second pick: the bell
      await step(play, 'pass', async () => {
        const P = (S.tools || (await play.now())) + fr(T.tools.dur);
        await play.until(P); await play.mark('scene pass');
        await play.waitFor(mine, { every: 2, what: "Rosa's second pick of round two" });
        await play.until(P + fr(T.pass.at[0] + 0.3));
        await enter(play, k++, [P + fr(T.pass.at[0] + 2.0)]);
        await play.mark('passed');
        S.track = P + fr(T.pass.dur);
      });
      // Bram's last pick, then the leftover die goes to the round track
      await step(play, 'track', async () => {
        await play.waitFor((x) => x['game.round'] >= 3, { every: 2, what: 'round three' });
        await play.until(Math.max(await play.now(), S.track || 0));
        S.trackAt = await play.now();
        await play.mark('scene track');
      });
      // the tips run over round three: Rosa makes the plan's choices as her turns come
      await step(play, 'tips', async () => {
        const TP = (S.trackAt || (await play.now())) + fr(T.track.dur);
        await play.until(TP); await play.mark('scene tips');
        const END = TP + fr(T.tips.dur);
        while ((await play.now()) < END - 200 && k < PLAN.length) {
          const s = await play.waitFor((x) => mine(x) || x['cw.frame'] >= END - 200, { every: 5, what: 'a turn or the end' });
          if (s['cw.frame'] >= END - 200) break;
          await play.wait(30);
          await enter(play, k++, [0, (await play.now()) + 60]);
        }
      });
      await play.until(Math.max((await play.now()) + 1, 9600));
      await play.mark('end');
    },
  },
  // The same seed played to its end with short waits: Rosa makes the plan's choices (the same frame and dice as the
  // main capture) at her own pace, every round; the windows score, Rosa ahead 43 to 39.
  ending: {
    app: 'rosewindow',
    seed: 1,
    env: { ROSEWINDOW_SEATS: 'p,c1', ROSEWINDOW_SEED: '5', ROSEWINDOW_FAST: '1' },
    log: LOG,
    frames: 5400,
    pad: [[26, 'right'], [41, 'south'], [117, 'south'], [126, 'down'], [141, 'south'], [207, 'south'], [217, 'south'], [302, 'right'], [316, 'right'], [330, 'right'], [344, 'up'], [359, 'south'], [369, 'south'], [379, 'south'], [398, 'right'], [413, 'south'], [423, 'south'], [442, 'right'], [456, 'right'], [470, 'right'], [485, 'south'], [568, 'right'], [582, 'right'], [597, 'south'], [607, 'south'], [685, 'south'], [695, 'south'], [792, 'right'], [806, 'right'], [821, 'south'], [830, 'left'], [845, 'south'], [864, 'right'], [879, 'south'], [889, 'south'], [973, 'south'], [982, 'left'], [997, 'south'], [1051, 'south'], [1060, 'down'], [1075, 'south'], [1158, 'right'], [1173, 'south'], [1183, 'south'], [1203, 'south'], [1213, 'south'], [1296, 'right'], [1310, 'right'], [1324, 'right'], [1339, 'south'], [1349, 'south'], [1429, 'south'], [1439, 'south'], [1523, 'south'], [1533, 'south'], [1553, 'south'], [1563, 'south'], [1573, 'south'], [1592, 'right'], [1607, 'south'], [1617, 'south'], [1708, 'left'], [1723, 'south'], [1733, 'south'], [1776, 'up'], [1791, 'south'], [1801, 'south'], [1811, 'south'], [1831, 'south'], [1841, 'south'], [1921, 'south'], [1941, 'south']],
    expect: [{ frame: 5400, state: { 'game.over': 1, 'game.round': 10, 'game.score': (p) => p[0] > p[1] }, why: 'ten rounds played, the windows scored, Rosa ahead' }],
    shots: [1000, 1500, 2000, 2400, 2800, 3200, 3600, 4000, 4400, 4800, 5390],
    async build(play) {
      let round = 0;
      const marks = async () => { const s = await play.state(); if (s['game.round'] !== round) { round = s['game.round']; await play.mark(`round ${round}`); } };
      await step(play, 'scoring', async () => {
        for (let k = 0; k < PLAN.length; k++) {
          // the table is ready for it when it offers the plan's first choice (the last decision's targets stay listed for a
          // few frames after it is played)
          const offered = (x) => mine(x) && x['game.target_code'].slice(0, x['game.ntargets']).includes(PLAN[k][0]);
          await play.waitFor((x) => offered(x) || x['game.over'], { every: 2, limit: 3000, what: `Rosa's decision ${k}` });
          await marks();
          if ((await play.state())['game.over']) throw new Error(`the match ended before decision ${k}`);
          await play.wait(6);
          await enter(play, k);
        }
        for (;;) {
          const s = await play.waitFor((x) => x['game.over'] || x['game.round'] !== round, { every: 4, limit: 3000, what: 'the end' });
          await marks();
          if (s['game.over']) break;
        }
        await play.mark('scene scoring');
      });
      await play.until(Math.max((await play.now()) + 1, 5400));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame, measured on the two seat table of the shots (main 1000, 3000; ending
// 2400). The camera never moves; the cursor's tooltip panel sits at the left, over nothing the lines ring.
export const targets = {
  roundLine: { box: [20, 10, 290, 85] },        // "Round 1 of 10" and the order of turns
  goals: { box: [365, 165, 430, 215] },         // the three goal cards and their names
  tools: { box: [1125, 140, 440, 240] },        // the three tool cards, their names and prices
  pool: { box: [690, 380, 440, 90] },           // the bag and the dice rolled out of it
  bell: { box: [1135, 400, 90, 70] },
  track: { box: [540, 65, 700, 75] },           // the round track's words and its ten places
  windowRosa: { box: [510, 478, 425, 345] },
  windowBram: { box: [990, 478, 425, 345] },
  plateRosa: { box: [513, 828, 422, 120] },
  plateBram: { box: [985, 828, 422, 120] },
  favorRosa: { box: [792, 834, 140, 108] },     // Rosa's beads and the favour count
  colourRosa: { box: [686, 843, 86, 90] },      // Rosa's own colour
  frameOffers: { box: [560, 290, 850, 425] },   // the two frames offered and their plates
  offerBeads: { box: [800, 632, 590, 78] },     // the beads each offered frame starts with
  result: { box: [362, 105, 1196, 420] },
  resultGoals: { box: [868, 212, 124, 185] },
  resultColour: { box: [1003, 212, 124, 185] },
  resultFavor: { box: [1138, 212, 124, 185] },
  resultEmpty: { box: [1273, 212, 124, 185] },
  resultTotal: { box: [1408, 212, 124, 185] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Rose Window.' },
    { text: 'You build a stained glass window out of colored glass dice, lit from behind.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: fromMark('main', 'scene goal', 44) }, lines: [
    { text: 'Each player has a window of four rows and five panes.' },
    { text: 'Over ten rounds you fill it with dice, and the best window scores the most points.' },
    { text: 'Let\'s play a game against the computer and see how it works.' },
  ] },
  { id: 'frames', clip: { capture: 'main', from: fromMark('main', 'scene frames', 820) }, lines: [
    { text: 'First, choose one of two frames. Its marked panes take only one color, or only one number.', ring: 'frameOffers' },
    { text: 'A harder frame starts you with more favor.', ring: 'offerBeads' },
    { text: 'Favor is the little glass beads by your window. You spend them on tools.', ring: 'favorRosa' },
  ] },
  { id: 'table', clip: { capture: 'main', from: fromMark('main', 'scene table', 1663) }, lines: [
    { text: 'Here is the table. The goal cards on the left pay points at the end, and they count for everyone.', ring: 'goals' },
    { text: 'The tool cards on the right bend the rules, for a price.', ring: 'tools' },
    { text: 'Each window has a plate with its player\'s name, their favor, and their own color.', ring: ['plateRosa', 'plateBram'], caption: 'top' },
    { text: 'The round, and the order of turns, are at the top left.', ring: 'roundLine' },
  ] },
  { id: 'pool', clip: { capture: 'main', from: fromMark('main', 'scene pool', 2783) }, lines: [
    { text: 'Each round, dice come out of the bag and roll into the pool: two for each player, plus one.', ring: 'pool' },
    { text: 'You take turns picking one die. The order goes first to last, then back again, so everyone picks twice each round.', ring: 'roundLine' },
  ] },
  { id: 'place', clip: { capture: 'main', from: fromMark('main', 'scene place', 3612) }, lines: [
    { text: 'Pick a die, and every space where it fits will light up.', ring: 'windowRosa', caption: 'top' },
    { text: 'A see through die shows where it will land.', ring: 'windowRosa', caption: 'top' },
    { text: 'Your first die goes on an edge or a corner pane.', ring: 'windowRosa', caption: 'top' },
    { text: 'Confirm, and the die is set for good.', ring: 'windowRosa', caption: 'top' },
  ] },
  { id: 'bram', clip: { capture: 'main', from: fromMark('main', 'scene bram', 4345) }, lines: [
    { text: 'Now the computer picks. The order has turned around, so it picks twice in a row.', ring: 'windowBram', caption: 'top' },
  ] },
  { id: 'rules', clip: { capture: 'main', from: fromMark('main', 'scene rules', 4694) }, lines: [
    { text: 'Every die after that must touch one already set, at a side or a corner.', ring: 'windowRosa', caption: 'top' },
    { text: 'A pane marked with a color takes only that color. A pane with a number takes only that number.', ring: 'windowRosa', caption: 'top' },
    { text: 'And dice that sit side by side may never share a color or a number.', ring: 'windowRosa', caption: 'top' },
    { text: 'Don\'t worry: only the spaces you can use light up.', ring: 'windowRosa', caption: 'top' },
  ] },
  { id: 'tools', clip: { capture: 'main', from: fromMark('main', 'scene tools', 6032) }, lines: [
    { text: 'Before you set a die, you may use one tool card. Tools change a number, roll again, or move a die.', ring: 'tools' },
    { text: 'The first time anyone uses a tool, it costs one bead. After that, it costs two.', ring: ['tools', 'favorRosa'] },
    { text: 'Rest the cursor on anything to read what it does.', ring: 'tools' },
  ] },
  { id: 'pass', clip: { capture: 'main', from: fromMark('main', 'scene pass', 6960) }, lines: [
    { text: 'If no die suits you, ring the bell to pass.', ring: 'bell' },
    { text: 'Passing is allowed, but every space you leave empty costs you at the end.', ring: 'windowRosa', caption: 'top' },
  ] },
  { id: 'track', clip: { capture: 'main', from: fromMark('main', 'scene track', 7468) }, lines: [
    { text: 'The die nobody takes goes onto the round track at the top, and a new round begins.', ring: 'track' },
  ] },
  { id: 'scoring', clip: { capture: 'ending', from: fromMark('ending', 'scene scoring', 1964, -145) }, lines: [
    { text: 'After ten rounds, the windows score.', ring: 'result' },
    { text: 'The goal cards on the table score for every window. One might pay for each row with five different colors.', ring: 'resultGoals' },
    { text: 'Your own color, the gem by your window, scores the numbers on its dice.', ring: 'resultColour' },
    { text: 'Each glass bead you have left is a point, and each empty space costs one.', ring: ['resultFavor', 'resultEmpty'] },
    { text: 'The highest total wins. Playing alone, you try to beat the round track.', ring: 'resultTotal' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: fromMark('main', 'scene tips', 7833) }, lines: [
    { text: 'A few tips. Keep room for the colors and numbers your frame asks for.', ring: 'windowRosa', caption: 'top' },
    { text: 'Fill your window. Every empty pane costs a point.', ring: 'windowRosa', caption: 'top' },
    { text: 'Watch the other windows too. The die you take might be the one they need.', ring: 'windowBram', caption: 'top' },
    { text: 'And save your favor for the moment a tool really helps.', ring: 'favorRosa', caption: 'top' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to light up your window. Have fun!' },
  ] },
];
