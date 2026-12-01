// Saltmark's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'saltmark',
  title: 'Saltmark',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#c9a45a',
  tagline: 'Send traders along the trade routes of the North Sea and the Baltic.',
};

// move kinds (games/saltmark/src/rules.h SM_MV_*), as the table lights them in sm.tkind
const K = { end: 1, income: 2, place: 3, push: 4, lift: 5, drop: 6, stop: 7, claim: 8, office: 9, learn: 10, point: 11, bump: 12 };
const KIND = Object.fromEntries(Object.entries(K).map(([n, k]) => [k, n]));
const LOG = ['sm.round', 'sm.turn', 'sm.phase', 'sm.acts', 'sm.help', 'sm.decisions', 'sm.cpu_moves', 'sm.last_kind', 'sm.points',
  'sm.supply', 'sm.board', 'sm.offices', 'sm.ab', 'sm.winner', 'sm.games_done'];
const mine = (s) => s['sm.turn'] === 0 && !s['sm.help'] && s['sm.ntargets'] > 0 && s['sm.winner'] < 0;

// the person's hand on the pad: walk the cursor to target `t` one direction at a time, the way that points nearest it
// first (the next nearest when a press does not move the cursor)
const WAYS = [['right', 0], ['down', 90], ['left', 180], ['up', 270]];
async function walkTo(play, t, gap) {
  for (let n = 0; n < 40; n++) {
    const s = await play.state();
    const c = s['sm.cursor'];
    if (c === t) return;
    const px = s['sm.tpx'];
    const ang = (Math.atan2(px[2 * t + 1] - px[2 * c + 1], px[2 * t] - px[2 * c]) * 180) / Math.PI;
    const order = WAYS.map(([b, a]) => [b, Math.abs(((ang - a + 540) % 360) - 180)]).sort((p, q) => p[1] - q[1]);
    let moved = false;
    for (const [b, d] of order) {
      if (d > 100) break;
      await play.tap(b, { after: gap, settle: 2 });
      if ((await play.state())['sm.cursor'] !== c) { moved = true; break; }
    }
    if (!moved) break;
  }
  throw new Error(`build: the cursor did not reach target ${t}`);
}
const bestOf = (s, kind) => {
  let b = -1;
  s['sm.tkind'].forEach((k, t) => { if (k === kind && (b < 0 || s['sm.tval'][t] > s['sm.tval'][b])) b = t; });
  return b;
};

// Each clip scene's length in seconds (timing.json from tools/tutorial/tts.mjs): the person's presses below are timed to
// the narration with these, so a change to the narration means building the pad schedule again
const NARR = { goal: 13.903, board: 30.301, place: 17.882, push: 21.943, pushed: 6.669, claim: 30.168, move: 9.034, income: 6.896,
  learn: 17.958, tips: 19.125 };
const F = (s) => Math.round(s * 60);
// where each scene starts in the capture (cart frames): the how-to-play card is up from frame G, and each scene starts
// where the one before it ends, so the clips run on without a jump
const G = 3;
const AT = {};
{
  let f = G;
  for (const id of ['goal', 'board', 'place', 'push', 'pushed', 'claim', 'move', 'income', 'learn', 'tips']) { AT[id] = f; f += F(NARR[id]); }
  AT.end = f;
}

/** the person's decision of kind `want`: wait for it, walk the cursor to it (from frame walkAt) when the table suggests
 *  something else, and confirm it at frame `at` */
async function act(play, want, at, walkAt) {
  const s = await play.waitFor((x) => mine(x) && x['sm.tkind'].includes(want), { every: 5, limit: 4000, what: `Crimson's ${KIND[want]}` });
  const t = s['sm.tkind'][s['sm.cursor']] === want ? s['sm.cursor'] : bestOf(s, want);
  if (t !== s['sm.cursor']) { if (walkAt) await play.until(walkAt); await walkTo(play, t, 14); }
  await play.tapAt(at, 'south');
  await play.mark(`crimson ${KIND[want]} (round ${s['sm.round']}, wanted at ${at})`);
}

// The pieces the lines name. A trader node is a post's slot (post k is Trader<k+1>), a seal a route's, an office a
// square's; which ones this match uses was read off the replay by find-pieces.mjs (out/tutorial/saltmark/pieces.json):
//   Trader13, Trader14  Crimson's first two traders (posts 12 and 13, between Bruges and Cologne)
//   Trader28            Cobalt's trader on post 27, the one Crimson pushes (it turns Crimson's)
//   Trader33, Trader37  where Cobalt sets its pushed trader and one more from home
//   Trader15            Crimson's trader on the last post of the route (post 14)
//   Trader38, Trader39  where Crimson sets its two traders when Cobalt pushes back
//   Seal5               the seal over the Bruges and Cologne route (route 4), claimed twice
//   Office7             the office Crimson opens in Bruges
//   (the move: Crimson lifts Trader38 and sets it down on post 12, so it shows as Trader13)
const WATCH = ['Trader13', 'Trader14', 'Trader15', 'Trader28', 'Trader33', 'Trader37', 'Trader38', 'Trader39', 'Seal5', 'Office7'];
const watched = (node, pad = 4) => ({ source: { field: 'screen.box', index: 8 * WATCH.indexOf(node) }, pad });

export const captures = {
  // A person (Crimson) on one pad against a Normal computer (Cobalt) at the computer's own pace: the how-to-play card,
  // then rounds 1 to 6. The person waits on each choice while the narration explains it, walks the cursor to the move
  // the narration names (where the table suggests something else) and confirms it as the narration says so.
  main: {
    app: 'saltmark',
    seed: 1,
    env: { SALTMARK_SEATS: 'p,c1', SALTMARK_SEED: '3' },
    log: LOG,
    frames: AT.end + 30,
    // the pieces the narration names, boxed by the engine every frame (screen.box, 8 numbers a node, in WATCH order)
    commands: [`screen watch ${WATCH.join(' ')}`],
    // built by scenario.mjs build saltmark (out/tutorial/saltmark/main-built.json)
    pad: [[795, 'south'], [3171, 'south'], [3411, 'south'], [3814, 'up'], [3833, 'right'], [3852, 'up'], [3871, 'right'], [3890, 'right'], [4232, 'south'], [4808, 'south'], [5213, 'south'], [5321, 'south'], [5769, 'south'], [6501, 'south'], [7329, 'left'], [7435, 'south'], [7555, 'south'], [7675, 'south'], [8061, 'south'], [8181, 'south'], [8286, 'south'], [8367, 'south'], [8489, 'right'], [8583, 'south'], [9498, 'south'], [9738, 'south']],
    // what each part of the narration shows: Crimson's traders on the board (sm.board), ready (sm.supply), offices, points
    // and abilities, seat 0
    expect: [
      { frame: 3200, state: { 'sm.last_kind': K.place, 'sm.board': (b) => b[0] === 1 }, why: 'Crimson places a trader' },
      { frame: 3440, state: { 'sm.last_kind': K.place, 'sm.board': (b) => b[0] === 2 }, why: 'and a second one: the turn ends' },
      { frame: 4250, state: { 'sm.supply': (v) => v[0] === 1, 'sm.board': (b) => b[0] === 3 && b[1] === 1 }, why: 'Crimson pushes Cobalt: two traders spent' },
      { frame: 4830, state: { 'sm.last_kind': K.place, 'sm.board': (b) => b[0] === 4 && b[1] === 3 }, why: 'Cobalt set two traders down next door; Crimson fills the route' },
      { frame: 5340, state: { 'sm.last_kind': K.bump, 'sm.board': (b) => b[0] === 5 }, why: 'Cobalt pushed Crimson, who set both traders down' },
      { frame: 5790, state: { 'sm.phase': 3, 'sm.last_kind': K.claim }, why: 'Crimson claims the route: the reward choice' },
      { frame: 6520, state: { 'sm.offices': (o) => o[0] === 1, 'sm.points': (p) => p[0] === 1, 'sm.board': (b) => b[0] === 2 }, why: 'an office in Bruges, a point for the town, the rest home' },
      { frame: 7450, state: { 'sm.phase': 1, 'sm.last_kind': K.lift }, why: 'Crimson picks up a trader to move it' },
      { frame: 7690, state: { 'sm.last_kind': K.stop, 'sm.board': (b) => b[0] === 2 }, why: 'moved and stopped' },
      { frame: 8080, state: { 'sm.last_kind': K.income, 'sm.supply': (v) => v[0] === 3 }, why: 'Crimson brings three traders home' },
      { frame: 8600, state: { 'sm.last_kind': K.learn, 'sm.ab': (a) => a[1] === 1, 'sm.points': (p) => p[0] === 2 }, why: 'Crimson learns Income in Bruges' },
    ],
    shots: [806, 3200, 3880, 4300, 4830, 5230, 5790, 6520, 7500, 8100, 8500, 8600],
    async build(play) {
      const s0 = await play.waitFor((s) => s['sm.help'] === 1, { every: 1, what: 'the how-to-play card' });
      if (s0['cw.frame'] !== G) throw new Error(`the card is up from frame ${s0['cw.frame']}, not G = ${G}`);
      await play.tapAt(AT.goal + F(13.2), 'south');
      const s1 = await play.waitFor(mine, { every: 5, what: "Crimson's first choice" });
      await play.mark(`first choice: cursor ${s1['sm.cursor']} at ${s1['sm.target_px']}`);
      await act(play, K.place, AT.place + F(8.6));
      await act(play, K.place, AT.place + F(12.6));
      await act(play, K.push, AT.push + F(8.4), AT.push + F(1.2));
      await act(play, K.place, AT.push + F(18.0));
      await act(play, K.bump, AT.pushed + F(2.8));
      await act(play, K.bump, AT.pushed + F(4.6));
      await act(play, K.claim, AT.claim + F(5.4));
      await act(play, K.office, AT.claim + F(17.6), AT.claim + F(15.6));
      await act(play, K.lift, AT.move + F(3.0), AT.move + F(1.0));
      await act(play, K.drop, AT.move + F(5.0));
      await act(play, K.stop, AT.move + F(7.0));
      await act(play, K.income, AT.income + F(4.4));
      await act(play, K.place, AT.income + F(6.4));
      await act(play, K.place, AT.learn + F(0.8));
      await act(play, K.claim, AT.learn + F(2.6));
      await act(play, K.learn, AT.learn + F(6.2), AT.learn + F(4.4));
      // the tips: the game goes on, the person taking what the table suggests
      for (const at of [AT.tips + F(3.5), AT.tips + F(7.5)]) {
        const s = await play.waitFor(mine, { every: 5, limit: 4000, what: 'a choice in round 6' });
        await play.tapAt(at, 'south');
        await play.mark(`crimson ${KIND[s['sm.tkind'][s['sm.cursor']]]} (round ${s['sm.round']})`);
      }
      await play.until(AT.end + 30);
      await play.mark(`end; scenes start at ${JSON.stringify(AT)}`);
    },
  },
  // The end of a game (the newcomer gate's schedule, tests/saltmark-gates.json): a person against an Easy computer
  // with no pauses, pressing confirm every 20 frames on whatever the cursor offers: the game ends near frame 1165 and the final count
  // stays up (its play-again prompt is not pressed before frame 1400)
  ending: {
    app: 'saltmark',
    seed: 1,
    env: { SALTMARK_SEATS: 'p,c0', SALTMARK_SEED: '11', SALTMARK_FAST: '1' },
    log: LOG,
    frames: 1400,
    pad: Array.from({ length: 69 }, (_, i) => [30 + 20 * i, 'south']),
    expect: [{ frame: 1380, state: { 'sm.games_done': 1, 'sm.winner': 1 }, why: 'the game ends (Cobalt wins) and the final count is up' }],
    shots: [1380],
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the board and the panels stay put; the pieces
// (t13 ... office7) are tracked
export const targets = {
  board: { box: [96, 176, 1740, 760] },
  panelCrimson: { box: [22, 10, 932, 160] },
  abilities: { box: [52, 76, 896, 92] },
  actions: { box: [56, 78, 172, 88] },
  income: { box: [234, 78, 172, 88] },
  rank: { box: [412, 78, 172, 88] },
  moves: { box: [592, 78, 172, 88] },
  traders: { box: [326, 20, 316, 40] },
  points: { box: [866, 12, 84, 58] },
  footBand: { box: [400, 944, 1120, 82] },
  prompt: { box: [620, 1028, 690, 46] },
  brugesCologne: { box: [432, 826, 126, 64] },
  brugesOffices: { box: [320, 772, 140, 44] },
  brugesBadge: { box: [414, 768, 50, 50] },
  rewards: { box: [316, 764, 424, 156] },
  bremenLubeck: { box: [664, 620, 76, 74] },
  bringTraders: { box: [1356, 728, 226, 62] },
  plaques: { box: [1356, 728, 446, 62] },
  t13: watched('Trader13'), t14: watched('Trader14'), t15: watched('Trader15'), t28: watched('Trader28'), t33: watched('Trader33'),
  t37: watched('Trader37'), t38: watched('Trader38'), t39: watched('Trader39'), seal5: watched('Seal5'), office7: watched('Office7'),
  cursor: { source: { field: 'sm.target_px', layout: 'xy', divisor: 2 / 3, box: { w: 64, h: 64 } } }, // the cursor (sm.target_px: 1280-wide canvas pixels)
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Saltmark.', say: 'Welcome to Salt mark.' },
    { text: 'In this trading game, you send traders along the old sea routes between real towns of the North Sea and the Baltic.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: AT.goal }, lines: [
    { text: 'Your goal is the highest score when the game ends.' },
    { text: 'You score with points, offices in towns, the abilities you learn, and a network of towns joined together.' },
    { text: 'This card is always there under how to play in the pause menu.' },
  ] },
  { id: 'board', clip: { capture: 'main', from: AT.board }, lines: [
    { text: 'Here is the board. The round markers are real towns, and the lines between them are trade routes.', ring: 'board' },
    { text: 'Each route has two to four trading posts. The posts that glow are the ones you can take right now.', ring: 'brugesCologne', caption: 'top' },
    { text: 'Beside each town is a row of office squares. The dots on a square show the rank you need to open it.', ring: 'brugesOffices', zoom: { target: 'brugesOffices', scale: 1.6 } },
    { text: 'Your panel is at the top: your points, your five abilities, and your traders, ready to use or still at home.', ring: 'panelCrimson' },
    { text: 'The band at the bottom says whose turn it is and what your choice will do.', ring: 'footBand', caption: 'top' },
  ] },
  { id: 'place', clip: { capture: 'main', from: AT.place }, lines: [
    { text: 'On your turn, you take as many actions as your Actions number. Everyone starts with two.', ring: 'actions' },
    { text: 'The simplest action is to place a trader from your supply on an empty post.', ring: [{ target: 'cursor', for: 2.3 }, { target: 't13', at: 2.9 }], caption: 'top' },
    { text: 'We put two traders on the route between Bruges and Cologne. Then Cobalt, the computer, takes its turn.', caption: 'top', say: 'We put two traders on the route between Broozh and Cologne. Then Cobalt, the computer, takes its turn.', ring: ['t13', { target: 't14', at: 2.0 }] },
  ] },
  { id: 'push', clip: { capture: 'main', from: AT.push }, lines: [
    { text: 'If a rival holds a post you want, you can push them off it.', ring: 't28' },
    { text: 'A push costs two traders. One takes the post, and the other goes back home.', ring: ['footBand', 't28'], caption: 'top' },
    { text: 'The rival then sets the trader that was pushed, plus one more from home, on routes next door. So being pushed is not all bad.', ring: ['t33', 't37'] },
    { text: 'With our second action, we fill the last post between Bruges and Cologne.', caption: 'top', say: 'With our second action, we fill the last post between Broozh and Cologne.', ring: { target: 't15', at: 1.3 } },
  ] },
  { id: 'pushed', clip: { capture: 'main', from: AT.pushed }, lines: [
    { text: 'Cobalt pushes back! Now we choose where our two traders land, on the lit posts next door.', ring: [{ target: 'cursor', for: 2.0 }, { target: 't38', at: 2.6 }, { target: 't39', at: 4.4 }], caption: 'top' },
  ] },
  { id: 'claim', clip: { capture: 'main', from: AT.claim }, lines: [
    { text: 'Now we hold every post on our route, so a seal rises over it. That means we can claim it.', ring: 'seal5', caption: 'top' },
    { text: 'A claim gives you one reward: open an office in one of the two towns, learn the ability a town teaches, or take one point.', ring: 'rewards', zoom: { target: 'rewards', scale: 1.25 }, caption: 'top' },
    { text: 'Our Rank is one, which is enough for the first square here, so we open an office.', ring: 'cursor', zoom: { target: 'rewards', scale: 1.25 }, caption: 'top' },
    { text: 'One trader stays in the office for good. The rest go back home.', ring: 'office7', caption: 'top' },
    { text: 'Then each of the two towns gives a point to whoever has the most offices there. In Bruges, that\'s us.', say: 'Then each of the two towns gives a point to whoever has the most offices there. In Broozh, that\'s us.', ring: 'points' },
  ] },
  { id: 'move', clip: { capture: 'main', from: AT.move }, lines: [
    { text: 'We have no traders ready, but we can still move. Move picks up your own traders, up to your Moves number, and sets them on other posts.', ring: [{ target: 'moves', for: 2.0 }, { target: 't38', at: 1.0, for: 3.4 }, { target: 't13', at: 4.9 }] },
  ] },
  { id: 'income', clip: { capture: 'main', from: AT.income }, lines: [
    { text: 'To get more traders, use the plaque that brings traders home. Your Income number says how many come.', ring: ['bringTraders', { target: 'income', at: 3 }] },
  ] },
  { id: 'learn', clip: { capture: 'main', from: AT.learn }, lines: [
    { text: 'Later we claim the same route again, and this time we learn an ability.', ring: 'seal5', caption: 'top' },
    { text: 'The town of Bruges teaches Income, so from now on, five traders come home at once.', say: 'The town of Broozh teaches Income, so from now on, five traders come home at once.', ring: ['brugesBadge', { target: 'income', at: 2.5 }] },
    { text: 'The five abilities are Actions, Income, Rank, Moves and Network. Each one you raise makes every turn stronger.', ring: 'abilities' },
  ] },
  { id: 'gameover', clip: { capture: 'ending', from: 1045, to: 1380 }, lines: [
    { text: 'The game ends after the round in which someone reaches twenty points, or ten towns fill up, or the last round is played.' },
    { text: 'Then add four for each ability at its top, two for each town you control, and your largest chain of linked office towns times your Network number.' },
    { text: 'The highest total wins.' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: AT.tips }, lines: [
    { text: 'A few tips. Claim routes next to towns that teach Actions and Income early. More actions and more traders add up fast.' },
    { text: 'Open offices in a chain of linked towns. That network can be worth a lot at the end.' },
    { text: 'And when a rival is one post away from a claim, a single push can stop them.' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to trade. Have fun!' },
  ] },
];
