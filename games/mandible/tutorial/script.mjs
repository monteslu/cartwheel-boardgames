// Mandible's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'mandible',
  title: 'Mandible',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#e8b45a',
  ring: '#7fd8ff', // the video's rings: sky blue, apart from the game's own lit rings (gold) and cursor (white)
  tagline: 'Surround the other Empress with carved insect pieces on an open table.',
};

// The game the video plays: two people passing one pad (hot seats), Ivory first. Each row is one turn as the
// cursor sees it, worked out from the rules (src/rules.c, the picks in the order match_picks gives them):
// [the piece's place among the lit pieces, how many are lit, the space's place among the lit spaces, how many,
//  what the piece is (a table piece's id, or 100 + kind from the tray)]. Kinds: 0 Empress, 1 Ram, 2 Locust,
// 3 Weaver, 4 Runner. Spaces are axial hexes (q, r).
const TURNS = [
  [2, 5, 0, 1, 102],  //  0 Ivory: a Locust in the middle (0,0)
  [1, 5, 0, 6, 101],  //  1 Ebony: a Ram touching it (1,0)
  [0, 5, 1, 3, 100],  //  2 Ivory: her Empress (-1,0)
  [2, 5, 0, 3, 102],  //  3 Ebony: a Locust (2,0)
  [0, 5, 4, 5, 101],  //  4 Ivory: a Ram (-1,1)
  [3, 5, 0, 5, 103],  //  5 Ebony: a Weaver (2,-1)
  [3, 6, 0, 6, 104],  //  6 Ivory: a Runner (0,-1)
  [0, 1, 1, 6, 100],  //  7 Ebony, her fourth turn: her Empress must go down (3,0)
  [6, 7, 14, 15, 8],  //  8 Ivory: the Runner slides round the group to (2,1)
  [4, 6, 0, 2, 11],   //  9 Ebony: her Empress steps one space, to (3,-1)
  [5, 7, 1, 4, 1],    // 10 Ivory: the Ram climbs onto her Locust (0,0), which holds the group together
  [3, 6, 2, 4, 104],  // 11 Ebony: a Runner beside her own Empress (3,-2)
  [6, 7, 2, 14, 8],   // 12 Ivory: the Runner runs round to (4,-1), beside Ebony's Empress
  [1, 7, 2, 5, 102],  // 13 Ebony: a Locust (2,-2)
  [1, 7, 6, 8, 102],  // 14 Ivory: a Locust (5,-2)
  [2, 7, 4, 6, 103],  // 15 Ebony: a Weaver (1,-2)
  [6, 7, 0, 1, 4],    // 16 Ivory: the Locust jumps over the Runner to (3,0): five sides covered
  [2, 6, 2, 6, 104],  // 17 Ebony: a Runner (2,-3)
  [2, 8, 4, 8, 103],  // 18 Ivory: a Weaver (4,0)
  [0, 7, 2, 7, 101],  // 19 Ebony: a Ram (1,-3); her Empress cannot squeeze out of the one open space
  [7, 9, 0, 2, 6],    // 20 Ivory: the Weaver walks exactly three spaces to (4,-2): Ebony's Empress is surrounded
];

// Each clip scene's narration (timing.json from tools/tutorial/tts.mjs): its length and its lines' starts, in
// seconds. The presses below are timed to these, so a change to the narration means building the pad schedule
// again and pasting it in.
const NARR = {
  goal: { dur: 15.99, at: [0.60, 5.13, 7.62, 11.80] },
  table: { dur: 18.70, at: [0.60, 3.71, 9.85, 15.11] },
  turn: { dur: 17.10, at: [0.60, 6.87, 12.01] },
  placing: { dur: 18.43, at: [0.60, 3.05, 8.50, 11.87] },
  empress: { dur: 11.53, at: [0.60, 6.74] },
  pieces: { dur: 11.64, at: [0.60, 4.39, 8.28] },
  group: { dur: 16.28, at: [0.60, 7.79, 12.15] },
  closer: { dur: 27.32, at: [0.60, 6.91, 11.34, 17.11, 23.25] },
  gap: { dur: 20.37, at: [0.60, 5.82, 10.27, 15.43] },
  win: { dur: 16.81, at: [0.60, 6.23, 9.29] },
  tips: { dur: 15.88, at: [0.60, 4.92, 11.12] },
};
const CLIPS = ['goal', 'table', 'turn', 'placing', 'empress', 'pieces', 'group', 'closer', 'gap', 'win', 'tips'];
// the game frame where the match first waits for Ivory, the how-to-play card open (from scenario.mjs build)
const BASE = 100;
const FPS = 60;
const START = {};
{ let f = BASE; for (const id of CLIPS) { START[id] = f; f += Math.round(NARR[id].dur * FPS); } START.end = f; }
const at = (id, line, s) => START[id] + Math.round((NARR[id].at[line] + s) * FPS);

// What happens when: [scene, line, seconds after the line starts, action]. An action is a turn (its row in TURNS),
// or 'page' (the card's second page) or 'close' (the card). A turn moves the cursor to the piece, takes it, waits,
// moves to the space and puts it down; `pick`: seconds from taking the piece to the first press on the spaces.
const CUES = [
  ['goal', 2, 1.6, 'page'],
  ['goal', 3, 3.0, 'close'],
  ['turn', 1, 0.5, 0, { pick: 5.0 }],
  ['placing', 0, 0.2, 1],
  ['placing', 1, 0.1, 2],
  ['placing', 1, 2.6, 3],
  ['placing', 2, 0.2, 4],
  ['placing', 3, 0.0, 5],
  ['placing', 3, 2.2, 6],
  ['empress', 1, 2.4, 7],
  ['pieces', 1, 0.3, 8],
  ['pieces', 2, 0.3, 9],
  ['group', 1, 0.3, 10],
  ['closer', 0, 0.4, 11],
  ['closer', 1, 0.3, 12],
  ['closer', 2, 0.2, 13],
  ['closer', 2, 2.4, 14],
  ['closer', 2, 4.6, 15],
  ['closer', 3, 1.0, 16],
  ['gap', 0, 0.2, 17],
  ['gap', 0, 2.4, 18],
  ['gap', 3, 2.0, 19],
  ['win', 0, 0.8, 20, { pick: 2.4 }],
];

// The pieces the narration names, tracked on the screen frame by frame (screen watch, above). A piece's node is
// Piece<id>, its id in the rules (src/rules.c sw_init: each side's 11 in kind order, Empress, Rams, Locusts, Weavers,
// Runners; Ivory 0..10, Ebony 11..21), and a piece placed from the tray is the lowest id of its kind still there
// (first_in_hand), so the ids below follow from TURNS.
const WATCH = [
  ['locustIvory', 3],    // turn 0: the first piece, in the middle; later under the Ram (holds the group together)
  ['ramEbony', 12],      // turn 1
  ['empressIvory', 0],   // turn 2
  ['ramIvory', 1],       // turn 4; climbs onto the Locust on turn 10
  ['runnerIvory', 8],    // turn 6; runs round on turns 8 and 12
  ['empressEbony', 11],  // turn 7; steps on turn 9
  ['runnerEbony', 19],   // turn 11, beside her own Empress
  ['locustEbony', 15],   // turn 13
  ['locustIvory2', 4],   // turn 14; jumps on turn 16
  ['runnerEbony2', 20],  // turn 17
  ['weaverIvory', 6],    // turn 18; walks three spaces to win on turn 20
];
// the game frame where the Weaver comes to rest on the winning move (from the capture's sidecar: its box stops
// moving), and the frame the win scene holds: the clean surrounded board, before the end banner swells in (the game
// waits 1.2 s after the last piece is at rest)
const WIN_LANDED = 9880;
const WIN_HOLD = WIN_LANDED + 55;

const LOG = ['game.turn', 'game.ply', 'game.phase', 'game.cursor', 'game.picks', 'game.help', 'game.help_page', 'game.result', 'game.human_moves'];

export const captures = {
  main: {
    app: 'mandible',
    seed: 1,
    env: { MANDIBLE_SEATS: 'h:h', MANDIBLE_SEED: '7' },
    log: LOG,
    frames: START.end,
    // the engine boxes these pieces on the screen at every frame's end (the debug field screen.box, 8 numbers a node)
    commands: [`screen watch ${WATCH.map(([, n]) => `Piece${n}`).join(' ')}`],
    // built by scenario.mjs build (the build() below), 97 presses
    pad: [
      [653, 'right'], [988, 'south'], [2623, 'r'], [2642, 'r'], [2667, 'south'], [2991, 'south'], [3255, 'r'], [3280, 'south'], [3346, 'south'], [3402, 'south'],
      [3447, 'r'], [3485, 'south'], [3546, 'r'], [3565, 'r'], [3590, 'south'], [3656, 'south'], [3735, 'south'], [3780, 'l'], [3818, 'south'], [3919, 'l'],
      [3938, 'l'], [3963, 'south'], [4029, 'south'], [4051, 'r'], [4070, 'r'], [4089, 'r'], [4114, 'south'], [4180, 'south'], [4867, 'south'], [4912, 'r'],
      [4950, 'south'], [5286, 'l'], [5311, 'south'], [5356, 'l'], [5394, 'south'], [5520, 'l'], [5539, 'l'], [5564, 'south'], [5630, 'south'], [6188, 'l'],
      [6207, 'l'], [6232, 'south'], [6277, 'r'], [6315, 'south'], [6740, 'r'], [6759, 'r'], [6778, 'r'], [6803, 'south'], [6848, 'r'], [6865, 'r'],
      [6903, 'south'], [7113, 'l'], [7138, 'south'], [7183, 'r'], [7200, 'r'], [7238, 'south'], [7372, 'r'], [7397, 'south'], [7442, 'r'], [7459, 'r'],
      [7497, 'south'], [7504, 'r'], [7529, 'south'], [7574, 'l'], [7591, 'l'], [7629, 'south'], [7636, 'r'], [7655, 'r'], [7680, 'south'], [7725, 'l'],
      [7742, 'l'], [7780, 'south'], [7785, 'l'], [7810, 'south'], [7876, 'south'], [8367, 'r'], [8386, 'r'], [8411, 'south'], [8456, 'r'], [8473, 'r'],
      [8511, 'south'], [8516, 'r'], [8535, 'r'], [8560, 'south'], [8605, 'r'], [8622, 'r'], [8639, 'r'], [8656, 'r'], [8694, 'south'], [9371, 'south'],
      [9416, 'r'], [9433, 'r'], [9471, 'south'], [9625, 'l'], [9644, 'l'], [9669, 'south'], [9837, 'south'],
    ],
    expect: [
      { frame: 700, state: { 'game.help': 1, 'game.help_page': 1 }, why: 'the card on its second page' },
      { frame: 1100, state: { 'game.help': 0, 'game.ply': 0 }, why: 'the card closed, nothing played yet' },
      { frame: 3000, state: { 'game.ply': 1 }, why: 'the first piece in the middle' },
      { frame: 4300, state: { 'game.ply': 7, 'game.turn': 1, 'game.picks': 1 }, why: 'Ebony must place her Empress: the only lit piece' },
      { frame: 5000, state: { 'game.ply': 8 }, why: 'Ebony placed her Empress' },
      { frame: 6400, state: { 'game.ply': 11 }, why: 'the Ram climbed' },
      { frame: 9000, state: { 'game.ply': 19, 'game.turn': 1 }, why: 'Ebony to move, her Empress boxed in' },
      { frame: 11503, state: { 'game.ply': 21, 'game.result': 1, 'game.human_moves': 21 }, why: 'Ivory wins on the Weaver\'s move' },
    ],
    shots: [],
    async build(play) {
      const st = async () => play.state();
      const frame = async () => (await st())['cw.frame'];
      // one press at frame `f` (or as soon as possible after it)
      const press = async (f, b) => {
        const now = await frame();
        if (f < now + 2) { console.log(`  late: ${b} wanted at ${f}, at ${now + 2}`); f = now + 2; }
        await play.until(f - 1);
        await play.tap(b, { after: 1, settle: 0 });
      };
      // walk the cursor to pick `want` of `n` (the shorter way round), a press every `gap` frames from frame f
      const walk = async (f, want, n, gap = 16) => {
        let s = await st();
        if (s['game.picks'] !== n) throw new Error(`build: ${n} picks expected, the game lights ${s['game.picks']} (ply ${s['game.ply']})`);
        for (let k = 0; s['game.cursor'] !== want; k++) {
          if (k > n) throw new Error(`build: the cursor never reached pick ${want} (at ${s['game.cursor']})`);
          const fwd = (want - s['game.cursor'] + n) % n;
          await press(f, fwd <= n - fwd ? 'r' : 'l');
          f = (await frame()) + gap;
          s = await st();
        }
        return f;
      };
      const turn = async (f, ply, opt = {}) => {
        const [sel, nsel, tgt, ntgt, src] = TURNS[ply];
        let s = await play.waitFor((x) => x['game.ply'] === ply && x['game.phase'] === 1 && !x['game.help'], { every: 2, what: `turn ${ply}` });
        f = await walk(f, sel, nsel);
        s = await st();
        if (s['game.pick_code'][sel] !== src) throw new Error(`build: turn ${ply}: pick ${sel} is ${s['game.pick_code'][sel]}, want ${src}`);
        await press(f + 6, 'south');
        await play.waitFor((x) => x['game.phase'] === 2, { every: 1, what: `turn ${ply}: the spaces` });
        f = (await frame()) + Math.round((opt.pick ?? 0.7) * FPS);
        f = await walk(f, tgt, ntgt, opt.gap ?? 14);
        await press(f + Math.round((opt.drop ?? 0.35) * FPS), 'south');
        await play.waitFor((x) => x['game.ply'] === ply + 1, { every: 1, what: `turn ${ply}: played` });
        await play.mark(`turn ${ply} played`);
      };
      await play.waitFor((s) => s['game.phase'] === 1 && s['game.help'] === 1 && s['game.ply'] === 0, { every: 1, what: 'the match, the card open' });
      const base = await frame();
      if (base > BASE) throw new Error(`build: the match is ready at frame ${base}, after BASE ${BASE}: set BASE to ${base}`);
      await play.until(BASE);
      let scene = null;
      for (const [id, line, s, what, opt] of CUES) {
        const f = at(id, line, s);
        if (id !== scene) { await play.until(Math.min(f, START[id])); scene = id; }
        if (what === 'page') await press(f, 'right');
        else if (what === 'close') await press(f, 'south');
        else await turn(f, what, opt);
      }
      const s = await st();
      if (s['game.result'] !== 1) throw new Error(`build: the game ended with result ${s['game.result']}, want 1 (Ivory wins)`);
      await play.until(START.end);
      await play.mark('end');
    },
  },
};

// Fixed boxes [x, y, w, h] in the 1920x1080 frame for what is drawn flat (the HUD, the card, the banner), read off the
// replay's screenshots, and the one open space beside Ebony's Empress (a space, not a piece: the camera is at rest
// while the lines that name it play).
export const targets = {
  card: { box: [330, 178, 1280, 680] },
  panelIvory: { box: [22, 22, 560, 164] },
  panelEbony: { box: [1338, 22, 560, 164] },
  meterIvory: { box: [468, 58, 104, 104] },
  meterEbony: { box: [1784, 58, 104, 104] },
  trayIvory: { box: [456, 250, 272, 740] },      // the table scene's camera
  trayEbony: { box: [1200, 266, 266, 724] },
  prompt: { box: [630, 1000, 664, 64] },
  status: { box: [560, 12, 800, 52] },
  gapSpace: { box: [1080, 384, 124, 112] },
  stack: { track: 'ramIvory', pad: 16 },       // the Ram on top of the Locust (its box, a little wider)
  banner: { box: [589, 17, 742, 158] },          // the end banner, at the top between the panels
  ...Object.fromEntries(WATCH.map(([name], k) => [name, { source: { field: 'screen.box', index: 8 * k }, pad: 4 }])),
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to Mandible.' },
    { text: 'Two players, eleven carved insect pieces each, and no board at all.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: START.goal }, lines: [
    { text: 'Your goal is simple: surround your opponent\'s Empress on all six sides.', ring: 'card' },
    { text: 'Any pieces count, yours or theirs.' },
    { text: 'This card has the rules, and its second page covers every piece.', ring: 'card' },
    { text: 'You can open it again whenever you like, from the bar at the bottom.' },
  ] },
  { id: 'table', clip: { capture: 'main', from: START.table }, lines: [
    { text: 'Ivory and Ebony each have a panel at the top.', ring: ['panelIvory', 'panelEbony'] },
    { text: 'It shows the pieces left in your tray, and six small spaces that fill up as your Empress is surrounded.', ring: ['panelIvory', { target: 'meterIvory', at: 3.2 }] },
    { text: 'The trays sit on each side of the table, with Ivory on the left and Ebony on the right.', ring: [{ target: 'trayIvory', at: 2.6, for: 2.4 }, { target: 'trayEbony', at: 4.4 }] },
    { text: 'And the bar at the bottom always shows what you can do.', ring: 'prompt', caption: 'top' },
  ] },
  { id: 'turn', clip: { capture: 'main', from: START.turn }, lines: [
    { text: 'On your turn, you do one thing: place a new piece from your tray, or move one of yours that is on the table.' },
    { text: 'Choose a piece, and the spaces it can go to light up. A ghost shows where it will land.', ring: { target: 'locustIvory', at: 0.9 } },
    { text: 'Then confirm, and the piece goes there. The very first piece goes in the middle.', ring: 'locustIvory' },
  ] },
  { id: 'placing', clip: { capture: 'main', from: START.placing }, lines: [
    { text: 'The second piece just has to touch it.', ring: { target: 'ramEbony', at: 0.4 } },
    { text: 'After that, a new piece must touch your own pieces, and it can\'t touch any of the other player\'s.' },
    { text: 'So new pieces always join the group on your own side.', ring: { target: 'ramIvory', at: 0.4 } },
    { text: 'Ivory has put her Empress down already. Ebony is saving her Empress for later.', hold: 1.0,
      ring: [{ target: 'empressIvory', for: 2.4 }, { target: 'empressEbony', at: 2.6 }] },
  ] },
  { id: 'empress', clip: { capture: 'main', from: START.empress }, lines: [
    { text: 'Your Empress must be on the table by your fourth turn. Until she is, none of your pieces can move.' },
    { text: 'This is Ebony\'s fourth turn, so the game makes her place her Empress now.', ring: [{ target: 'status', for: 2.6 }, { target: 'empressEbony', at: 2.6 }], caption: 'bottom' },
  ] },
  { id: 'pieces', clip: { capture: 'main', from: START.pieces }, lines: [
    { text: 'Now the pieces can move, and each kind moves its own way.' },
    { text: 'The Runner slides around the outside of the group as far as it likes.', ring: { target: 'runnerIvory', at: 0.3 } },
    { text: 'The Empress moves just one space at a time.', ring: { target: 'empressEbony', at: 0.3 } },
  ] },
  { id: 'group', clip: { capture: 'main', from: START.group }, lines: [
    { text: 'Ivory\'s Locust doesn\'t light up. It holds the group together, and the group can never be split, not even for a moment.', ring: { target: 'locustIvory', at: 0.3 } },
    { text: 'The Ram moves one space too, but it can climb on top of other pieces.', ring: { target: 'ramIvory', at: 0.3 } },
    { text: 'A piece with another on top of it is stuck until it\'s uncovered.', ring: 'stack' },
  ] },
  { id: 'closer', clip: { capture: 'main', from: START.closer }, lines: [
    { text: 'Ebony places a Runner right next to her own Empress. Careful: your own pieces count against you too.', ring: { target: 'runnerEbony', at: 0.6 } },
    { text: 'Ivory\'s Runner races around to Ebony\'s other side.', hold: 0.8, ring: { target: 'runnerIvory', at: 0.3 } },
    { text: 'Ebony adds a Locust, and Ivory sets one down as well.', hold: 2.0, ring: [{ target: 'locustEbony', at: 0.3, for: 2.0 }, { target: 'locustIvory2', at: 2.5 }] },
    { text: 'The Locust jumps in a straight line over any number of pieces, and lands in the first empty space.', ring: { target: 'locustIvory2', at: 0.6 } },
    { text: 'Five sides are covered now, and Ebony\'s panel shows it.', ring: ['empressEbony', 'meterEbony'] },
  ] },
  { id: 'gap', clip: { capture: 'main', from: START.gap }, lines: [
    { text: 'Ebony places another Runner, and Ivory brings in a Weaver.', hold: 1.5, ring: [{ target: 'runnerEbony2', at: 0.3, for: 2.0 }, { target: 'weaverIvory', at: 2.5 }] },
    { text: 'Now look at Ebony\'s Empress. One space beside her is still open.', ring: [{ target: 'empressEbony', at: 0.4, for: 2.6 }, { target: 'gapSpace', at: 3.0 }] },
    { text: 'But pieces slide to move, and she can\'t squeeze through a gap that narrow. So she\'s stuck.', ring: 'gapSpace' },
    { text: 'Ebony could still open a space by moving her Runner away, but she misses it.', ring: { target: 'runnerEbony', at: 1.6, for: 2.2 } },
  ] },
  // the winning move, then the clean surrounded board held while the win is said; the banner comes after
  { id: 'win', clip: { capture: 'main', from: START.win, to: WIN_HOLD }, lines: [
    { text: 'The Weaver always moves exactly three spaces around the group, no more and no less.', zoom: { target: 'empressEbony', scale: 3.6 }, ring: { target: 'weaverIvory', at: 1.0 } },
    { text: 'Six sides covered, so Ivory wins the game!', zoom: { target: 'empressEbony', scale: 3.6 }, ring: 'empressEbony' },
  ] },
  { id: 'over', clip: { capture: 'main', from: WIN_HOLD }, lines: [
    { text: 'If both Empresses are surrounded at the same time, or the same position comes up three times, the game is a draw.', ring: { target: 'banner', at: 1.1 } },
  ] },
  { id: 'tips', clip: { capture: 'main', from: START.tips }, lines: [
    { text: 'A few tips. Get your Empress down early, but keep some room around her.' },
    { text: 'Watch the six spaces on each panel. When five are filled, that Empress is one piece from losing.', ring: ['meterIvory', 'meterEbony'] },
    { text: 'And Runners and Locusts are great for reaching the other Empress fast.' },
  ] },
  { id: 'end', card: 'end', lines: [
    { text: 'Now you\'re ready to play. Have fun!' },
  ] },
];

// spellings the voice says right (the speech check hears these as the captions' words)
const SAY = [[/Empress/g, 'Em-priss'], [/Locust/g, 'Lowkest']];
for (const sc of scenes)
  for (const l of sc.lines) {
    const said = SAY.reduce((t, [re, w]) => t.replace(re, w), l.say ?? l.text);
    if (said !== l.text) l.say = said;
  }
