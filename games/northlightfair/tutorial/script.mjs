// Northlight Fair's tutorial video: the narration, what the screen shows on each line, and the gameplay it plays.
// The tools in tools/tutorial read this file (tools/tutorial/README.md).

export const meta = {
  game: 'northlightfair',
  title: 'Northlight Fair',
  cover: 'art/cover.jpg',
  logo: 'art/logo.png',
  background: 'art/background.jpg',
  voice: 'af_heart',
  accent: '#6fe3b0',
  tagline: 'Draw goods, ring the bell, and bid your seal stones over three winter seasons.',
};

const LOG = ['nf.flow', 'nf.in_match', 'nf.phase', 'nf.turn', 'nf.season', 'nf.track_n', 'nf.lights', 'nf.high', 'nf.high_seat',
  'nf.bidder', 'nf.caller', 'nf.moves', 'nf.sales', 'nf.cursor', 'nf.cpu_seat', 'nf.score', 'nf.worth_shown', 'nf.up', 'nf.bid'];
const TG = { BAG: 0, BELL: 1, PASS: 2, STONE0: 3 };
const ylvaTurn = (s) => s['nf.flow'] === 1 && s['nf.turn'] === 0 && !s['nf.cpu_seat'] && (s['nf.phase'] === 0 || s['nf.phase'] === 2);

// Each line's start in its scene and each scene's length, in seconds (timing.json from tools/tutorial/tts.mjs): the
// person's presses are timed to the narration with these, so a change to the narration means building the pad
// schedule again
const T = {
  goal: { dur: 12.98, at: [0.6, 8.23] },
  table: { dur: 24.81, at: [0.6, 5.02, 7.92, 16.49, 20.42] },
  turn: { dur: 28.71, at: [0.6, 6.47, 9.92, 12.95, 15.44, 21.76] },
  sale: { dur: 36.35, at: [0.6, 3.07, 8.27, 14.21, 17.19, 23.65, 30.64] },
  light: { dur: 24.16, at: [0.6, 3.7, 8.22, 12.85, 18.53] },
  tips: { dur: 23.22, at: [0.6, 4.99, 11.44, 16.82] },
};
const sec = (base, s) => base + Math.round(s * 60);

// The pieces the overlays follow, boxed by the engine at every frame's end (`screen watch`, at most 16 nodes): the seal
// stones by their number (Stone5 is the five wherever it goes), the first four stalls of the row (a stall's good flies
// in from the bag on an arc) and the first three places on the sky board (a northern light flies up to its place)
const WATCH = ['Stone1', 'Stone2', 'Stone3', 'Stone4', 'Stone5', 'Stone6', 'Stone7', 'Stone8', 'Stone9', 'Tile0', 'Tile1', 'Tile2', 'Tile3',
  'Light0', 'Light1', 'Light2'];
const STONES = WATCH.filter((n) => n.startsWith('Stone'));

export const captures = {
  // A person (Ylva, the first seat) on one pad against a Normal computer trader (Bjorn), fair seed 1: the how-to-play
  // card, the first draws (a hall, a beacon, amber and a frost), the bell and a sale Ylva wins with her five, a northern
  // light drawn and its sale passed, then quicker play to the end of the first season and its scoring card. Ylva waits
  // on each choice while the narration explains it.
  main: {
    app: 'northlightfair',
    seed: 1,
    env: { NF_SEATS: 'p,c1', NF_SEED: '1' },
    log: LOG,
    frames: 9536,
    commands: [`screen watch ${WATCH.join(' ')}`],
    pad: [[751, 'south'], [2498, 'right'], [2630, 'left'], [2658, 'south'], [3047, 'south'], [4077, 'right'], [4161, 'south'], [4906, 'left'], [5002, 'south'], [6396, 'south'], [7209, 'south'], [7684, 'south'], [7787, 'south'], [7880, 'south'], [7973, 'south'], [8056, 'right'], [8133, 'south'], [8226, 'south'], [8319, 'south'], [8412, 'south'], [8510, 'left'], [8587, 'south'], [8680, 'south'], [8783, 'south']],
    expect: [
      { frame: 3080, state: { 'nf.track_n': 4, 'nf.turn': 0, 'nf.worth_shown': (w) => w[0] === 5 && w[1] === 5 }, why: 'two draws each, the row worth five to both' },
      { frame: 4210, state: { 'nf.phase': 2, 'nf.high': 4, 'nf.high_seat': 1 }, why: 'Ylva rang the bell and Bjorn bid four' },
      { frame: 5010, state: { 'nf.sales': 1, 'nf.up': (u) => u[0] === 3 && u[1] === 4 }, why: 'Ylva won the row with her five' },
      { frame: 6460, state: { 'nf.lights': 1, 'nf.phase': 2, 'nf.high': 7 }, why: 'Ylva drew a light and Bjorn bid seven' },
      { frame: 7220, state: { 'nf.sales': 2, 'nf.up': (u) => u[0] === 3 && u[1] === 3 }, why: 'Ylva passed and Bjorn took the row' },
      { frame: 8820, state: { 'nf.flow': 2, 'nf.season': 1, 'nf.score': (sc) => sc[0] === 18 && sc[1] === 8 }, why: 'the first season scored' },
    ],
    shots: [400, 1500, 2280, 2700, 3100, 4300, 5100, 6180, 6500, 7300, 8000, 8900],
    async build(play) {
      const frame = async () => (await play.state())['cw.frame'];
      const scene = async (name) => { await play.mark(`scene ${name}`); };
      const tapAt = async (at, b) => {
        const f = await frame();
        if (at - 4 > f) await play.until(at - 4);
        else console.log(`  late: ${b} wanted at ${at}, now ${f}`);
        await play.tap(b, { after: 4, settle: 4 });
      };
      // walk the cursor (left/right) to a target, the last step landing by `at`
      const walk = async (goal, at) => {
        for (let i = 0; i < 8; i++) {
          const s = await play.state();
          if (s['nf.cursor'] === goal) return;
          const px = s['nf.target_px'] || [];
          const dx = (px[2 * goal] ?? 0) - (px[2 * s['nf.cursor']] ?? 0);
          await tapAt(i === 0 ? at : (await frame()) + 14, dx > 0 ? 'right' : 'left');
          await play.wait(10);
        }
        throw new Error(`build: the cursor never reached target ${goal}`);
      };
      // the how-to-play card, closed at the end of the line about it
      await play.waitFor((s) => s['nf.in_match'] === 1 && s['nf.flow'] === 0, { every: 1, what: 'the how-to-play card' });
      const G = await frame();
      await scene('goal');
      await tapAt(sec(G, T.goal.dur - 0.5), 'south');
      await play.waitFor(ylvaTurn, { every: 2, what: "Ylva's first turn" });
      const TB = sec(G, T.goal.dur), TU = sec(TB, T.table.dur);
      await play.until(TB); await scene('table');
      await play.until(TU); await scene('turn');
      // the cursor shows the bell and comes back, then two draws each
      await tapAt(sec(TU, T.turn.at[0] + 3.2), 'right');
      await tapAt(sec(TU, T.turn.at[0] + 5.4), 'left');
      await tapAt(sec(TU, T.turn.at[1]), 'south');
      await play.waitFor((s) => ylvaTurn(s) && s['nf.track_n'] === 2, { every: 5, what: "Bjorn's first draw" });
      await play.mark('bjorn drew');
      await tapAt(sec(TU, T.turn.at[3]), 'south');
      await play.waitFor((s) => ylvaTurn(s) && s['nf.track_n'] === 4, { every: 5, what: "Bjorn's second draw" });
      await play.mark('bjorn drew frost');
      // the sale: ring, Bjorn bids four, Ylva bids five
      const SA = sec(TU, T.turn.dur);
      await play.until(SA); await scene('sale');
      await walk(TG.BELL, sec(SA, T.sale.at[0] + 0.8));
      await tapAt(sec(SA, T.sale.at[0] + 2.2), 'south');
      await play.waitFor((s) => ylvaTurn(s) && s['nf.phase'] === 2, { every: 5, what: "Bjorn's bid" });
      await play.mark('bjorn bid');
      await walk(TG.STONE0 + 2, sec(SA, T.sale.at[3] + 1.0));
      await tapAt(sec(SA, T.sale.at[3] + 2.6), 'south');
      await play.waitFor((s) => s['nf.sales'] === 1, { every: 2, what: 'the sale' });
      await play.mark('sold');
      // the light: Bjorn draws, Ylva draws the light, Bjorn bids seven, Ylva passes
      const L = sec(SA, T.sale.dur);
      await play.until(L); await scene('light');
      await play.waitFor((s) => ylvaTurn(s) && s['nf.phase'] === 0, { every: 5, what: "Ylva's turn after Bjorn's draw" });
      await tapAt(sec(L, T.light.at[1]), 'south');
      await play.waitFor((s) => ylvaTurn(s) && s['nf.phase'] === 2, { every: 5, what: "Ylva's answer in the light's sale" });
      await play.mark('light sale');
      await walk(TG.PASS, sec(L, T.light.at[3] + 1.0));
      await tapAt(sec(L, T.light.at[3] + T.light.dur * 0 + 4.4), 'south');
      await play.waitFor((s) => s['nf.sales'] === 2, { every: 2, what: "the light's sale" });
      await play.mark('light sold');
      // quicker play to the end of the season: draw, ring a row worth 3 or more once it has four goods, bid the lowest
      // stone that wins a row worth 3 or more, else pass
      const TI = sec(L, T.light.dur);
      await play.until(TI); await scene('tips');
      for (let guard = 0; guard < 200; guard++) {
        const s = await play.waitFor((x) => ylvaTurn(x) || x['nf.flow'] === 2, { every: 5, what: 'a turn or the season card' });
        if (s['nf.flow'] === 2) break;
        const lit = (s['nf.enabled'] || []).map((on, t) => (on ? t : -1)).filter((t) => t >= 0);
        const worth = s['nf.track_n'] > 0 ? s['nf.worth_shown'][0] : 0;
        let goal;
        if (s['nf.phase'] === 0) goal = lit.includes(TG.BELL) && ((s['nf.track_n'] >= 4 && worth >= 3) || !lit.includes(TG.BAG)) ? TG.BELL : TG.BAG;
        else {
          const stones = lit.filter((t) => t >= TG.STONE0);
          goal = stones.length && (worth >= 3 || !lit.includes(TG.PASS)) ? stones[stones.length - 1] : TG.PASS;
        }
        const now = await frame();
        if (s['nf.cursor'] !== goal) await walk(goal, now + 50);
        await tapAt((await frame()) + 60, 'south');
        await play.wait(6);
      }
      await play.mark('season card');
      const SC = await frame();
      await play.until(SC + 60 * 12);
      await scene('end');
    },
  },
};

// Boxes [x, y, w, h] in the 1920x1080 frame: the camera never moves, so the table's parts and the HUD stay put. The
// pieces are tracked: their boxes come from the capture's sidecar frame by frame. A union boxes the tracked members
// whose centre lies `within` an area (the stones on a mat), so it follows them as they move.
export const targets = {
  ...Object.fromEntries(WATCH.map((n, k) => [n, { source: { field: 'screen.box', index: 8 * k } }])),
  ylvaStones: { union: STONES, within: [440, 700, 320, 110], box: [455, 712, 300, 76] },
  bjornStones: { union: STONES, within: [1045, 700, 320, 110], box: [1060, 712, 300, 76] },
  howto: { box: [339, 130, 1240, 820] },
  bag: { box: [200, 335, 235, 250] },
  row: { box: [400, 430, 1125, 126] },
  bell: { box: [1515, 345, 260, 205] },
  sky: { box: [782, 312, 585, 116] },
  matYlva: { box: [440, 622, 526, 350] },
  chipYlva: { box: [758, 630, 120, 52] },
  chipBjorn: { box: [1276, 630, 124, 52] },
  promptLong: { box: [452, 104, 1016, 62] },
  promptShort: { box: [628, 104, 664, 62] },
  bidSpots: { box: [585, 548, 790, 64] },
  lightsHud: { box: [303, 34, 184, 48] },
  seasonCard: { box: [640, 305, 640, 455] },
  // the season card's rows (it is drawn as HUD)
  cardAmber: { box: [676, 465, 568, 40] },
  cardBanners: { box: [676, 516, 568, 40] },
  cardFields: { box: [676, 566, 568, 40] },
  cardCrafts: { box: [676, 616, 568, 40] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [
    { text: 'Welcome to the fair!' },
    { text: 'It is winter in the far north, and you bid for goods at the fair over three seasons.' },
  ] },
  { id: 'goal', clip: { capture: 'main', from: 2 }, lines: [
    { text: 'Everyone starts with ten points. Win rows of goods that score well, and the most points after three seasons wins.' },
    { text: 'This card sums up the rules. You can open it again from the pause menu.', ring: 'howto' },
  ] },
  { id: 'table', clip: { capture: 'main', from: 781 }, lines: [
    { text: 'Here is the table. Goods come out of the bag onto the row of eight stalls.', ring: ['bag', { target: 'row', at: 2.4 }] },
    { text: 'The bell puts every good on the row up for sale.', ring: 'bell' },
    { text: 'Each player has four seal stones. Our stones, on the left, are nine, six, five and two. Bjorn has eight, seven, four and three.',
      ring: ['ylvaStones', { target: 'bjornStones', at: 4.2 }] },
    { text: 'The stone in the middle of the table, the one, is part of the deal too.', ring: 'Stone1' },
    { text: 'And the board above the row counts the northern lights drawn this season.', ring: ['sky', 'lightsHud'] },
  ] },
  { id: 'turn', clip: { capture: 'main', from: 2270 }, lines: [
    { text: 'On your turn, you do just one thing: draw one good from the bag, or ring the bell to sell the row.', ring: 'promptLong' },
    { text: 'We draw first. Out comes a hall. That is a landmark.', ring: { target: 'Tile0', at: 0.2 }, arrow: { target: 'Tile0', at: 0.6, side: 'above' } },
    { text: 'Then Bjorn draws a beacon, another landmark.', ring: 'Tile1' },
    { text: 'We draw amber, worth three points each.', ring: { target: 'Tile2', at: 0.2 } },
    { text: 'Bjorn draws a frost. Frost is a hazard: whoever wins this row loses two rain or fields.', ring: 'Tile3' },
    { text: 'The chip on each mat shows what the row is worth to that trader right now. It is plus five for both of us.',
      ring: ['chipYlva', 'chipBjorn'] },
  ] },
  { id: 'sale', clip: { capture: 'main', from: 3993 }, lines: [
    { text: 'That is a good row, so we ring the bell.', ring: 'bell' },
    { text: 'Everyone bids once, starting with the trader after the ringer. The ringer bids last.', ring: { target: 'bidSpots', at: 1.0 } },
    { text: 'A bid is one of your face-up stones, and it must beat the best bid so far. Or you can pass.', ring: 'ylvaStones' },
    { text: 'Bjorn bid four, so we beat it with our five.', ring: ['Stone4', { target: 'Stone5', at: 1.5, for: 5.2 }] },
    { text: 'The best bid takes the whole row. The frost costs us nothing, because we have no rain or fields yet.', ring: { target: 'matYlva', at: 1.2 } },
    { text: 'Our five goes to the middle, and we take the one that was there, face down. It is ours to use again next season.',
      ring: ['Stone5', { target: 'Stone1', at: 3.0 }] },
    { text: 'If nobody answers your bell, you must bid yourself, so only ring for a row you want.' },
  ] },
  { id: 'light', clip: { capture: 'main', from: 6174 }, lines: [
    { text: 'Bjorn draws brewing, one of the five crafts.', ring: { target: 'Tile0', at: 0.8 } },
    { text: 'Now we draw, and out comes a northern light. It goes up on the sky board.', ring: { target: 'Light0', at: 0.2 }, arrow: { target: 'Light0', at: 0.6 } },
    { text: 'Drawing a light also opens the bidding, but the one who drew it may pass.', ring: 'promptShort' },
    { text: 'Bjorn bid seven. Only our nine beats that, and one craft is not worth it, so we pass.', ring: ['Stone7', { target: 'Stone9', at: 2.0 }] },
    { text: 'The fourth light ends the season at once. So does the last face-up stone being spent.', ring: ['Light0', 'lightsHud'] },
  ] },
  { id: 'tips', clip: { capture: 'main', from: 7624, to: 8806 }, lines: [
    { text: 'Let us keep playing until the season ends. Here are two tips while it plays.' },
    { text: 'First, a low stone can still win a row nobody else wants. Save your big stones for the big rows.', ring: 'ylvaStones' },
    { text: 'Second, the stone you take from the middle can be a big one, so a strong row can pay twice.', ring: [{ target: 'Stone2', for: 4.2 }, { target: 'Stone9', at: 4.5 }] },
    { text: 'And when three lights are out, the next draw could end the season. Think about ringing the bell before it does.',
      ring: ['lightsHud', 'Light0', 'Light1', { target: 'Light2', at: 0.5 }] },
  ] },
  { id: 'scoring', clip: { capture: 'main', from: 8816 }, lines: [
    { text: 'Here the season ends because every face-up stone has been spent.', ring: 'seasonCard' },
    { text: 'At the end of each season, everything you won is scored. Amber is worth three points each.', ring: { target: 'cardAmber', at: 2.6 } },
    { text: 'The most banners scores five, and the fewest loses two.', ring: 'cardBanners' },
    { text: 'Fields and rain tiles score one each, but only if you have at least one rain tile.', ring: 'cardFields' },
    { text: 'You score crafts by how many kinds you hold: three kinds score five, up to fifteen for all five. Holding none costs five.', ring: 'cardCrafts' },
    { text: 'Then amber, rain and crafts are spent. Banners, fields and landmarks stay with you.' },
    { text: 'After the third season, landmarks score for different kinds and for sets of the same kind.' },
    { text: 'And the highest total of stone numbers scores five, while the lowest loses five.' },
  ] },
  { id: 'end', card: 'end', lines: [{ text: 'Have fun at the fair!' }] },
];
