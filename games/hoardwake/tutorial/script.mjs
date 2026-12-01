// Hoardwake's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'hoardwake',
  title: 'Hoardwake',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#ff9a50',
  tagline: 'Grab a treasure, keep quiet, and get out before the dragon wakes.',
};

const LOG = ['hoardwake.matches', 'hoardwake.help', 'hoardwake.turn', 'hoardwake.turns', 'hoardwake.phase', 'hoardwake.decisions',
  'hoardwake.mode', 'hoardwake.ready', 'hoardwake.room', 'hoardwake.owned', 'hoardwake.wounds', 'hoardwake.carried',
  'hoardwake.status', 'hoardwake.cd_step', 'hoardwake.rage', 'hoardwake.score', 'hoardwake.over', 'hoardwake.winner'];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in seconds.
// The person's presses below are timed to these, so a change to the narration means building the pad schedule again.
const T = {
  goal: { dur: 10.60, at: [0.60, 5.60] },
  table: { dur: 32.23, at: [0.60, 8.79, 14.62, 20.79, 28.00] },
  turn: { dur: 26.75, at: [0.60, 4.78, 8.23, 16.33, 21.64] },
  walk: { dur: 16.58, at: [0.60, 5.30, 11.17] },
};
const fr = (s) => Math.round(s * 60);

// The frames the build marked (out/tutorial/hoardwake/main-built.json, the pool job of 2026-12-01): the clips start on
// them and the expect entries and shots follow them. wake is the first dragon wake (the Fire Imp's mark coming up after
// Corvin's first turn, at 4663 in the check's log); the build's own wake mark (7611) is the countdown's wake.
const M = { 'scene goal': 2, 'scene table': 638, 'scene turn': 2572, 'scene walk': 4177, 'scene tunnels': 5172, treasure: 5604,
  'scene tips': 6666, fight: 7134, escape: 7495, wake: 4640, countdown: 7611, over: 8115, end: 8415 };

// the table's targets (game.h TG_*, PL_*) and the move kinds (rules.h M_*)
const TG = { ROW: 0, RES: 1, ROOM: 2, PLATE: 3 };
const MV = { BUY: 1, FIGHT: 2, RESERVE: 4, RAT: 5, GO: 6, TAKE: 8, END: 12 };
const targetsOf = (s) => Array.from({ length: s['hoardwake.targets'] }, (_, i) => ({ i, kind: s['hoardwake.target_kind'][i],
  value: s['hoardwake.target_value'][i], move: s['hoardwake.target_move'][i], on: !!s['hoardwake.target_on'][i],
  x: s['hoardwake.target_px'][2 * i], y: s['hoardwake.target_px'][2 * i + 1] }));
const ready = (s) => s['hoardwake.ready'] === 1 && s['hoardwake.turn'] === 0 && !s['hoardwake.over'];

/** walk the cursor with the d-pad to a target, one press at a time, toward it on the screen */
async function walkTo(play, target) {
  let s = await play.state();
  const tried = new Set();
  for (let n = 0; n < 30; n++) {
    const cur = s['hoardwake.cursor'];
    if (cur === target) return;
    const t = targetsOf(s);
    if (cur < 0 || !t[cur]) { await play.tap('right', { after: 2, len: 3, settle: 7 }); s = await play.state(); continue; }
    const dx = t[target].x - t[cur].x, dy = t[target].y - t[cur].y;
    const h = dx > 0 ? 'right' : 'left', v = dy > 0 ? 'down' : 'up';
    const order = Math.abs(dx) >= Math.abs(dy) ? [h, v] : [v, h];
    const b = order.find((x) => !tried.has(`${cur}:${x}`)) || order[n % 2];
    tried.add(`${cur}:${b}`);
    await play.tap(b, { after: 2, len: 3, settle: 7 });
    s = await play.state();
  }
  throw new Error(`build: the cursor never reached target ${target} (at ${s['hoardwake.cursor']})`);
}
/** walk to a target, then confirm at a frame (or at once) */
async function choose(play, target, at) {
  await walkTo(play, target);
  if (at) await play.tapAt(at, 'south');
  else await play.tap('south', { after: 2, len: 3, settle: 6 });
}
/** one scene's steps: a step that cannot be reached marks MISSED and the build carries on */
async function step(play, name, fn) {
  try { await fn(); } catch (e) { await play.mark(`MISSED ${name}: ${String((e && e.message) || e).slice(0, 160)}`); }
}

export const captures = {
  // One person (Wren) on one pad against one Normal computer burglar (Corvin), short beats (HOARDWAKE_FAST) so a whole
  // game fits. The how-to-play card, then the person's first turn waits on the narration: a card bought, a walk into
  // the warren and the turn ended, each pressed as its line is spoken (the cursor walked there with the d-pad). After
  // that the person takes the table's suggestion (where the cursor starts) as soon as each choice is offered, fights
  // the first monster offered, and plays the game out. The build marks the first dragon wake, the first treasure taken,
  // the first burglar out, the countdown and the end, and the later scenes start on those marks.
  main: {
    app: 'hoardwake',
    seed: 1,
    env: { HOARDWAKE_SEATS: 'p', HOARDWAKE_RIVALS: '1', HOARDWAKE_SEED: '3', HOARDWAKE_FAST: '1' },
    log: LOG,
    frames: 9600,
    pad: [[602, 'south'], [3578, 'up'], [3590, 'up'], [3708, 'south'], [4251, 'left'], [4417, 'south'], [4485, 'right'], [4497, 'right'], [4509, 'right'], [4521, 'down'], [4591, 'south'], [5174, 'south'], [5193, 'south'], [5344, 'south'], [5363, 'south'], [5382, 'south'], [5401, 'south'], [5536, 'south'], [5555, 'south'], [5706, 'south'], [5725, 'south'], [5744, 'south'], [5779, 'south'], [5898, 'south'], [5917, 'south'], [5936, 'south'], [5967, 'south'], [6142, 'south'], [6161, 'south'], [6180, 'south'], [6199, 'south'], [6350, 'south'], [6369, 'south'], [6388, 'south'], [6407, 'south'], [6426, 'south'], [6577, 'south'], [6668, 'south'], [6687, 'south'], [6826, 'south'], [6845, 'south'], [6940, 'south'], [6959, 'south'], [6978, 'south'], [6997, 'south'], [7136, 'south'], [7155, 'south'], [7174, 'south'], [7193, 'south'], [7300, 'south'], [7319, 'south'], [7486, 'south']],
    expect: [
      { frame: M['scene goal'] + 30, state: { 'hoardwake.help': 1, 'hoardwake.matches': 1 }, why: 'the how-to-play card is open' },
      { frame: M['scene table'] + 30, state: { 'hoardwake.help': 0, 'hoardwake.ready': 1, 'hoardwake.turn': 0 }, why: 'the card closed; Wren is choosing' },
      { frame: M['scene walk'], state: { 'hoardwake.owned': (o) => o[0] === 11 }, why: 'Wren bought a card' },
      { frame: M['scene tunnels'], state: { 'hoardwake.room': (r) => r[0] !== 29 }, why: 'Wren walked into the warren' },
      { frame: 4700, state: { 'hoardwake.phase': 4, 'hoardwake.turn': 1 }, why: 'the dragon wakes after Corvin\'s first turn' },
      { frame: M.over + 60, state: { 'hoardwake.over': 1, 'hoardwake.winner': (w) => w === 0 || w === 1 }, why: 'the game ends with a winner' },
      { frame: 9600, state: { 'hoardwake.over': 1 }, why: 'the result stays up' },
    ],
    shots: [...new Set([M['scene goal'] + 60, M['scene table'] + 120, M['scene turn'] + fr(T.turn.at[3] + 3), M['scene turn'] + fr(T.turn.at[4] + 1),
      M['scene walk'] + fr(T.walk.at[0] + 4), M['scene walk'] + fr(T.walk.at[1] + 3), M['scene tunnels'] + 90, M.fight + 20, M.wake - 20, M.wake + 40,
      M.wake + 120, M.treasure + 10, M.escape + 10, M.countdown + 40, M.over + 90, M['scene tips'] + 120].filter((f) => f > 0 && f <= 9600))].sort((a, b) => a - b),
    async build(play) {
      // the how-to-play card opens with the match: the goal scene runs over it, and it closes near the scene's end
      let G = 0;
      await step(play, 'goal', async () => {
        const s = await play.waitFor((x) => x['hoardwake.matches'] >= 1 && x['hoardwake.help'] === 1, { every: 2, what: 'the how-to-play card' });
        G = s['cw.frame'];
        await play.mark('scene goal');
        await play.tapAt(G + fr(T.goal.dur - 0.6), 'south');
      });
      // the table tour over Wren's first turn (her cards already played for her)
      let A = 0;
      await step(play, 'table', async () => {
        const s = await play.waitFor(ready, { every: 2, limit: 3000, what: "Wren's first turn" });
        A = Math.max(s['cw.frame'], G + fr(T.goal.dur));
        await play.until(A);
        await play.mark('scene table');
      });
      // the turn: a card bought on its line
      const U = A + fr(T.table.dur);
      await step(play, 'turn', async () => {
        await play.until(U);
        await play.mark('scene turn');
        const s = await play.state(), t = targetsOf(s), cur = t[s['hoardwake.cursor']];
        const buys = t.filter((x) => x.on && (x.move === MV.BUY || x.move === MV.RESERVE));
        const pick = cur && buys.includes(cur) ? cur : buys.find((x) => x.kind === TG.ROW) || buys[0];
        if (!pick) throw new Error('build: nothing to buy on the first turn');
        await play.until(U + fr(T.turn.at[3] + 0.4));
        await choose(play, pick.i, U + fr(T.turn.at[3] + 2.6));
      });
      // the walk and the end of the turn: on the first turn with boots, else the next one that has them
      await step(play, 'walk', async () => {
        await play.until(U + fr(T.turn.dur));
        let s = await play.waitFor(ready, { every: 2, limit: 600, what: 'the buy played' });
        if (!targetsOf(s).some((x) => x.on && x.kind === TG.ROOM)) {
          // no boots this turn: end it, and walk on the next
          const end = targetsOf(s).find((x) => x.kind === TG.PLATE && x.value === 0);
          await choose(play, end.i);
          s = await play.waitFor((x) => ready(x) && targetsOf(x).some((y) => y.on && y.kind === TG.ROOM), { every: 4, limit: 4000, what: 'a turn with boots' });
        }
        const W = s['cw.frame'];
        await play.mark('scene walk');
        const t = targetsOf(s), cur = t[s['hoardwake.cursor']];
        const rooms = t.filter((x) => x.on && x.kind === TG.ROOM && x.move === MV.GO);
        const pick = cur && rooms.includes(cur) ? cur : rooms[0];
        await play.until(W + fr(T.walk.at[0] + 0.6));
        await choose(play, pick.i, W + fr(T.walk.at[0] + 3.4));
        await play.waitFor(ready, { every: 2, limit: 600, what: 'the walk played' });
        s = await play.state();
        const end = targetsOf(s).find((x) => x.kind === TG.PLATE && x.value === 0);
        await play.until(W + fr(T.walk.at[1] - 0.2));
        await choose(play, end.i, W + fr(T.walk.at[1] + 1.6));
        await play.until(W + fr(T.walk.dur));
      });
      await play.mark('scene tunnels');
      // the rest of the game: the table's suggestion as soon as it is offered; the first monster offered is fought
      const seen = {};
      const events = (s) => {
        const e = [];
        if (!seen.wake && s['hoardwake.phase'] === 4) e.push('wake');
        if (!seen.treasure && s['hoardwake.carried'].some((c) => c > 0)) e.push('treasure');
        if (!seen.escape && s['hoardwake.status'].some((c) => c === 1)) e.push('escape');
        if (!seen.countdown && s['hoardwake.cd_step'] > 0) e.push('countdown');
        return e;
      };
      let tipsMarked = false;
      await step(play, 'game', async () => {
        for (;;) {
          const s = await play.waitFor((x) => x['hoardwake.over'] === 1 || ready(x) || events(x).length > 0, { every: 4, limit: 5000, what: 'the next choice' });
          for (const e of events(s)) { seen[e] = true; await play.mark(e); }
          if (s['hoardwake.over'] === 1) { await play.mark('over'); break; }
          if (s['cw.frame'] > 9300) throw new Error('build: the game did not end by frame 9300');
          if (!tipsMarked && s['cw.frame'] > M['scene tunnels'] + 900 && ready(s)) { tipsMarked = true; await play.mark('scene tips'); }
          if (!ready(s)) continue;
          const t = targetsOf(s);
          const fight = !seen.fight && t.find((x) => x.on && (x.move === MV.FIGHT || x.move === MV.RAT));
          if (fight) {
            seen.fight = true;
            await play.mark('fight');
            await choose(play, fight.i);
          } else await play.tap('south', { after: 2, len: 3, settle: 6 });
        }
      });
      const f = await play.now();
      await play.until(Math.min(9590, Math.max(f + 300, f)));
      await play.mark('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the HUD is drawn on a 1280x720 stage scaled 1.5 times, and the camera stays
// on the whole board, so the warren, the tray and the bag stay put too (measured on the game's own screenshots, before
// the latest polish: re-measure before the final recording).
export const targets = {
  helpCard: { box: [105, 105, 1710, 810] },
  helpGoal: { box: [140, 176, 1640, 72] },
  players: { box: [12, 12, 477, 330] },        // two burglars' panels
  wrenPanel: { box: [12, 12, 477, 162] },
  wrenHand: { box: [26, 128, 452, 46] },       // the five cards she plays next turn
  wrenHealth: { box: [26, 60, 340, 32] },      // ten pips, wounds red
  dragonPanel: { box: [12, 705, 477, 363] },
  anger: { box: [24, 768, 446, 50] },
  bagLine: { box: [24, 846, 466, 38] },
  countdown: { box: [24, 886, 446, 44] },
  treasuresLeft: { box: [24, 962, 470, 42] },
  board: { box: [490, 228, 946, 632] },
  depths: { box: [500, 236, 930, 280] },       // past the orange deep line
  gate: { box: [500, 650, 230, 200] },
  deepRow: { box: [1436, 14, 478, 616] },
  reserve: { box: [1440, 642, 472, 170] },
  caveRat: { box: [1680, 744, 232, 64] },
  focus: { box: [1436, 830, 478, 238] },
  pools: { box: [502, 928, 448, 140] },
  endPlate: { box: [1200, 996, 228, 66] },
  takePlate: { box: [966, 926, 228, 66] },
  tray: { box: [548, 168, 180, 80] },
  bag: { box: [1262, 142, 96, 96] },
  dragon: { box: [790, 0, 330, 240] },
  status: { box: [700, 850, 526, 60] },
  banner: { box: [600, 10, 726, 62] },
  result: { box: [510, 222, 906, 288] },
};

const from = (name, back = 0) => Math.max(1, M[name] - back);

// Clips: game frames of the main capture, from the build's marks. The fast moments (the wake, a treasure taken, the
// escape) play at half speed or slower so the narration can follow them.
export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome! Let\'s learn how to play Hoardwake.' },
    { text: 'A dragon sleeps on its gold under the hill. Sneak in, grab a treasure, and get back out before it catches you.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: from('scene goal') }, lines: [
    { text: 'Most points wins. Treasures, gold, cards, and getting out alive all score.', ring: 'helpGoal' },
    { text: 'You play the first burglar. Here, one computer burglar plays against you.' },
  ] },
  { id: 'table', clip: { capture: 'main', from: from('scene table') }, lines: [
    { text: 'The burglars sit on the left. Each panel shows health, noise, points, and the five cards that burglar plays next turn, face up.',
      ring: [{ target: 'players', for: 4.5 }, { target: 'wrenHand', at: 4.8 }] },
    { text: 'The warren fills the middle: rooms joined by tunnels, with each treasure marked by its points.', ring: 'board' },
    { text: 'You start outside the gate, down here. Beyond the orange line lie the depths, where the best treasures wait.',
      ring: [{ target: 'gate', for: 3.0 }, { target: 'depths', at: 3.4 }] },
    { text: 'On the right is the deep row: six cards to buy or fight. Below it, the reserve always offers the same four.',
      ring: [{ target: 'deepRow', for: 4.2 }, { target: 'reserve', at: 4.6 }] },
    { text: 'And the dragon\'s panel shows how many cubes it draws when it wakes.', ring: 'dragonPanel', caption: 'top' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: from('scene turn') }, lines: [
    { text: 'Your turn begins by itself: your five cards are played for you.', ring: 'wrenPanel' },
    { text: 'They add up to skill, swords and boots for this turn.', ring: 'pools', caption: 'top' },
    { text: 'Some cards also give gold, healing, an extra card, or a rune step: one step to the next room, whatever its tunnel holds.', ring: 'pools', caption: 'top' },
    { text: 'Skill buys cards. A card you buy goes to your discards, and later into your deck.', ring: ['deepRow', 'reserve'] },
    { text: 'The cursor starts on a good choice, and this panel explains whatever it is on.', ring: 'focus' },
  ] },
  { id: 'walk', clip: { capture: 'main', from: from('scene walk') }, lines: [
    { text: 'Boots walk the tunnels. The footprints on a tunnel show how many boots it costs.', ring: 'board' },
    { text: 'When you\'re done, end your turn. Then you draw your next five cards, face up for everyone to see.', ring: [{ target: 'endPlate', for: 3.2 }, { target: 'wrenHand', at: 3.4 }] },
    { text: 'When your deck runs out, your discards are shuffled into a new one, with the cards you bought.', ring: 'wrenPanel' },
  ] },
  { id: 'tunnels', clip: { capture: 'main', from: from('scene tunnels') }, lines: [
    { text: 'Watch the tunnels. A fang wounds you unless you pay a sword for it.', ring: 'board' },
    { text: 'A lock needs a key, and a crystal cave stops your walking for the rest of the turn.', ring: 'board' },
  ] },
  { id: 'fight', clip: { capture: 'main', from: from('fight', 10), speed: 0.6 }, lines: [
    { text: 'Swords fight monsters: the ones in the deep row, and the Cave Rat in the reserve. The reward is yours right away.', ring: [{ target: 'deepRow', for: 2.4 }, { target: 'caveRat', at: 2.6 }] },
  ] },
  { id: 'wake', clip: { capture: 'main', from: 4600, to: 4780, speed: 0.5 }, lines: [
    { text: 'Some cards make noise. Each point of noise drops one of your cubes into the tray.', ring: 'tray' },
    { text: 'When a new card in the row shows the dragon\'s mark, the dragon wakes.', ring: ['deepRow', 'dragon'] },
    { text: 'Every cube in the tray goes into its bag. Then it draws cubes, and each one of yours is a wound.', ring: [{ target: 'bag', for: 3.0 }, { target: 'bagLine', at: 3.2 }] },
    { text: 'Its anger grows with each treasure taken, so it draws more and more.', ring: 'anger' },
    { text: 'Ten wounds knock you out.', ring: 'wrenHealth' },
  ] },
  { id: 'treasure', clip: { capture: 'main', from: from('treasure', 90), speed: 0.5 }, lines: [
    { text: 'Stand in a treasure\'s room to take it. Then turn around and head for the gate.', ring: [{ target: 'board', for: 3.4 }, { target: 'treasuresLeft', at: 3.6 }] },
    { text: 'On the way, a shop sells keys, satchels and crowns for seven gold, and secret caches hold small rewards.', ring: 'board' },
  ] },
  { id: 'escape', clip: { capture: 'main', from: from('escape', 60), speed: 0.5 }, lines: [
    { text: 'Walk out through the gate holding a treasure, and you\'re safe, with twenty points more.', ring: 'gate' },
    { text: 'The first burglar out starts the countdown. Each of their turns wakes the dragon again, and on the fourth, everyone still inside is knocked out.', ring: 'countdown' },
    { text: 'Knocked out in the depths, you score nothing. Above them, the villagers drag you out, and you keep your points.', ring: 'depths' },
  ] },
  { id: 'ending', clip: { capture: 'main', from: from('over', 30) }, lines: [
    { text: 'The game ends when nobody is left inside.', ring: 'board' },
    { text: 'Treasures, gold, card points, caches and crowns all add up. Most points wins!', ring: 'result' },
  ] },
  { id: 'tips', clip: { capture: 'main', from: from('scene tips') }, lines: [
    { text: 'A few tips. Quiet cards take your cubes back out of the tray, so the dragon has fewer to draw.', ring: 'tray' },
    { text: 'Get boots early. The depths are a long walk, there and back.', ring: 'reserve' },
    { text: 'And don\'t get greedy. Take a treasure you can carry home, and leave before the countdown ends.', ring: 'gate' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to sneak in. Have fun!' },
  ] },
];
