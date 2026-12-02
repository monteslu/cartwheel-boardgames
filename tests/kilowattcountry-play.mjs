// Kilowatt Country played through romdev on GL and on WebGPU: a person's choices on the pad, the computer's turns, a
// house built by the pointer, the cities lighting up, and a replay of the match from its own recording, with pictures
// to look at.
//
//   node tests/kilowattcountry-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/kilowattcountry]
//
// One run per GPU (seats: a person on pad 1 as Amber and a Normal computer as Cobalt, seed 3):
//   - the title, on a load of its own: "How to play" and "Credits" open their pages (the shell's screen 6) and back
//     returns to the title; then the play run's test switch starts the match from the shell's menu tick;
//   - the setup card: it opens on the first map with the cursor on Begin; the pad picks another map (up, confirm),
//     the pointer picks France (a tap, a second tap), and the pad walks down to Begin and starts the match there;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad: on the person's first turn (an auction to open) hop left (the cursor moves), then confirm what the
//     cursor offers; every later choice up to the build is confirmed where the cursor starts (the suggestion);
//   - the computer plays its turns through the pad's actions;
//   - the pointer: in the build, tap a city (the cursor and the ghost house go there), tap it again (built);
//   - the round's power lights the houses (kc.lit);
//   - `replay`: the match so far replayed from its input recording (pad and computer presses as actions, the
//     pointer through the engine's pointer channel) must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (set actions, the computer's presses, left out of the recording), with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer left out), and with no seats switch the title stays put; with
// KILOWATTCOUNTRY_TEST_HIDE=map the setup card offers no map plates and the pad cannot change the map. The city names:
// none runs into another or sits on its own city on any map and any set of regions a match can deal there
// (kc.label_overlaps 0 once kc.label_maps covers every map), and no name hides another city or needs a leader that runs
// over another city or name (kc.label_strays 0); CONTROL: KILOWATTCOUNTRY_LABELS=below (every name straight under its
// city, as before) runs names together and leaves misleading names. Every name is nearer its own city's dot than any
// other, or has a leader line to its own (kc.label_misread 0); CONTROL: KILOWATTCOUNTRY_LABELS=footprint (leaders only
// where another city's footprint is as near, the 0.3.0 rule) leaves names a player reads as a neighbour's.
// Every action is one romdev request (tests/lib/play.mjs: an input sequence with its fields read in the same call; a
// wait is one policy call or one sequence with stopWhen; the confirms through the auction and the fuel are one policy call).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'kilowattcountry-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/kilowattcountry');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH = { auction: 0, discard: 1, fuel: 2, build: 3, over: 4 };

// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('kilowattcountry', { gpu, seed: 1, tag: `${gpu}-title` });
  const TT = await player(h, { prefixes: ['shell.'] });
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    let t = await TT.idle(40);
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = await TT.taps([[5, 'down'], [20, 'south']], 50);
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    t = await TT.taps([[5, 'east'], [25, 'down'], [40, 'south']], 70);
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    t = await TT.taps([[5, 'east']], 30);
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('kilowattcountry', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const P = await player(h, { prefixes: ['kc.', 'cw.three'], alias: { screen: 'shell.screen', tip_shown: 'bk.tip_shown', tip_focus: 'bk.tip_focus', tip_pointer: 'bk.tip_pointer' } });
  const TT = P;
  const st = () => P.st();
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  /* step in ranges until seat 0 may choose (its turn, nothing animating) */
  const untilMine = async (limit = 6000) => {
    const s = await st();
    if (!(s.ntargets === 0 || s.turn !== 0 || s.busy || s.over)) return s;
    return P.wait('(s) => !(s.ntargets === 0 || s.turn !== 0 || s.busy || s.over)', {}, { every: 30, maxFrames: limit });
  };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1', nostart: '', labels: ' KILOWATTCOUNTRY_LABELS=below', footprint: ' KILOWATTCOUNTRY_LABELS=footprint', map: ' KILOWATTCOUNTRY_TEST_HIDE=map' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env KILOWATTCOUNTRY_SEED=3' : `env KILOWATTCOUNTRY_SEATS=p,c1 KILOWATTCOUNTRY_SEED=3${sw}`);
    await P.idle(90);
    if (control === 'nostart') {
      const t = (await st()).screen;
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await st();
    if (s.label_maps < 7) s = await P.wait('(s) => s.label_maps >= 7', {}, { every: 10, maxFrames: 100 });
    if (control === 'footprint') {
      check(s.label_maps === 7 && s.label_misread > 0, `CONTROL ${gpu}: leaders drawn by the old footprint rule leave names nearer another city's dot with no leader (${s.label_misread}): caught`);
      return null;
    }
    if (control === 'labels') {
      check(s.label_maps === 7 && s.label_overlaps > 0, `CONTROL ${gpu}: every name straight under its city runs names together on some map (${s.label_overlaps} over ${s.label_maps} maps): caught`);
      check(s.label_strays > 0, `CONTROL ${gpu}: every name straight under its city leaves names that hide a city or point the wrong way (${s.label_strays}): caught`);
      return null;
    }
    check(s.label_maps === 7 && s.label_overlaps === 0, `${gpu}: no city name runs into another or sits on its own city, on all ${s.label_maps} maps and every set of regions a match deals there (${s.label_overlaps}; over another city, a tag or a link: ${s.label_link_hits})`);
    check(s.label_misread === 0, `${gpu}: every city name is nearer its own city's dot than any other, or has a leader line to it, on every map (${s.label_misread} misread)`);
    check(s.label_strays === 0, `${gpu}: no city name hides another city and no leader runs over another city or name, on every map (${s.label_strays})`);
    /* the setup card */
    if (control !== 'map') check(s.setup === 1 && s.map === 0 && s.ntargets === 8 && s.cursor === 7, `${gpu}: the setup card opens on the first map, the cursor on Begin (setup ${s.setup}, map ${s.map}, targets ${s.ntargets}, cursor ${s.cursor})`);
    await shot('1-setup');
    await TT.taps([[5, 'up'], [20, 'south']], 40);
    s = await st();
    if (control === 'map') {
      /* (only Begin is left: the presses start the match, still on the first map) */
      check(s.map === 0 && s.map_picks === 0, `CONTROL ${gpu}: with no map plates the pad cannot change the map (map ${s.map}, picks ${s.map_picks}, targets ${s.ntargets}): caught`);
      return null;
    }
    check(s.setup === 1 && s.map === 6 && s.map_picks === 1, `${gpu}: the pad picks the map above Begin (map ${s.map}, picks ${s.map_picks})`);
    await shot('1-setup-pad');
    const pt = async (i, frames = 12) => { const px = (await st()).target_px; return P.click(px[2 * i], px[2 * i + 1], frames); };
    await pt(3);
    s = await st();
    check(s.cursor === 3 && s.map === 6, `${gpu}: a tap on a map moves the cursor there (cursor ${s.cursor}, map ${s.map})`);
    await pt(3, 20);
    s = await st();
    check(s.map === 3 && s.map_picks === 2 && s.pointer_picks === 1, `${gpu}: a second tap picks it (map ${s.map}, pointer picks ${s.pointer_picks})`);
    await shot('1-setup-pointer');
    await TT.taps([[5, 'down'], [15, 'down'], [25, 'down'], [35, 'down'], [50, 'south']], 90);
    s = await st();
    check(s.setup === 0 && s.map === 3, `${gpu}: the pad walks down to Begin and the match begins on the map picked (setup ${s.setup}, map ${s.map})`);
    check(s.help === 1 && s.round === 1 && s.phase === PH.auction, `${gpu}: the match opens on the how-to-play card in round 1 (help ${s.help}, phase ${s.phase})`);
    await shot('1-card');
    await TT.taps([[5, 'south']], 30);
    s = await untilMine();
    check(s.help === 0 && s.turn === 0 && s.phase === PH.auction, `${gpu}: card closed, Amber's turn in the auction (help ${s.help}, turn ${s.turn})`);
    if (!control) {
      /* the tooltip follows the pointer at rest: on an empty corner nothing (the control: the pad cursor's box would show if
       * the pointer were ignored), on a plant in the market its words, at once */
      const rest = (x, y) => P.hover(x, y, 6);
      await rest(1279, 719);
      const tf = async () => { const x = await st(); return [x.tip_focus, x.tip_pointer, x.tip_shown]; };
      let t = await st();
      const [f0] = await tf();
      check(f0 === -1, `CONTROL ${gpu}: the pointer resting on an empty corner shows no tooltip (focus ${f0}): caught`);
      const i = t.cursor === 0 ? 1 : 0, [, , shown0] = await tf();
      await rest(t.target_px[2 * i], t.target_px[2 * i + 1]);
      const [f1, p1, shown1] = await tf();
      check(f1 >= 0 && p1 === 1 && shown1 > shown0, `${gpu}: the pointer resting on target ${i} shows its tooltip (focus ${f1}, by the pointer ${p1}, shown frames ${shown0} to ${shown1})`);
      await rest(1279, 719);
    }
    const c0 = s.cursor, d0 = s.decisions;
    await TT.taps([[5, 'left']], 20);
    s = await st();
    check(s.cursor !== c0 && s.decisions === d0, `${gpu}: the pad moves the cursor along the market (target ${c0} to ${s.cursor})`);
    await shot('2-market');
    await TT.taps([[5, 'south']], 20);
    s = await st();
    check(s.decisions === d0 + 1, `${gpu}: confirm opens an auction (decisions ${s.decisions})`);
    /* every later choice up to Amber's build: confirm where the cursor starts */
    s = (await P.bot(TO_BUILD_SRC, { shots: !control, name: `${gpu}-3-fuel`, PH }, 40 * 6100, { shotDir: control ? null : OUT })).s; /* one policy call */
    check(s.phase === PH.build && s.turn === 0 && s.cpu_moves >= 1, `${gpu}: through the auction and the fuel to Amber's build (computer moves ${s.cpu_moves}, phase ${s.phase})`);
    /* the pointer: tap the first city target twice */
    const d1 = s.decisions, cities0 = s.cities[0], picks0 = s.pointer_picks;
    await pt(0, 20);
    s = await st();
    check(s.cursor === 0 && s.decisions === d1, `${gpu}: a tap on a city moves the cursor there, the ghost house shows (target ${s.cursor})`);
    await shot('4-ghost-house');
    await pt(0, 60);
    s = await st();
    check(s.pointer_picks === picks0 + 1 && s.cities[0] === cities0 + 1, `${gpu}: a second tap builds there (pointer picks ${s.pointer_picks}, cities ${s.cities[0]})`);
    await shot('5-built');
    /* done building; the round's power lights the houses */
    if (s.round === 1) s = (await P.bot(ROUND_END_SRC, {}, 20 * 620)).s; /* one policy call */
    s = await P.idle(300);
    check(s.round === 2 && s.lit > 0, `${gpu}: round 2, the powered cities glow (houses lit ${s.lit}, lit ${s.powered})`);
    await shot('6-lit');
    check(s['three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['three.missing']})`);
    const hash = s.hash, frame = s.frame;
    await h.command('replay');
    s = await P.look();
    if (!s.replay_done) s = await P.until('kc.replay_done', 1, 12 * 300);
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `CONTROL ${gpu}: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
    else check(s.replay_done === 1 && s.replay_match === 1 && s.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${s.replay_done}, state ${s.replay_match}, input ${s.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

/* the bots for the waits and confirms (tests/lib/play.mjs P.bot): until seat 0 may choose (a look every 30 frames),
 * a confirm press 3 frames in, 12 frames in all */
const WAIT_SRC = `
const mine = (s) => !(s.ntargets === 0 || s.turn !== 0 || s.busy || s.over);
function* untilMine(s, limit) { for (let n = 0; !mine(s) && n < limit; n += 30) s = MAP(yield { steps: [{ frames: 30 }] }); return s; }
const CONFIRM = [{ frames: 3 }, { ports: [{ south: true }], frames: 3 }, { frames: 6 }];
`;
/* every choice up to Amber's build: confirm where the cursor starts (the fuel row pictured) */
const TO_BUILD_SRC = `${WAIT_SRC}
function* main(A0, f, R) {
  let s = MAP(f);
  for (let i = 0; i < 40; i++) {
    s = yield* untilMine(s, 6000);
    if (s.phase === A.PH.build || s.over) break;
    if (s.phase === A.PH.fuel && s.mode === 0 && i < 30 && A.shots) yield { shot: A.name };
    s = MAP(yield { steps: CONFIRM });
  }
}`;
/* done building: confirm on seat 0's turns until round 2 */
const ROUND_END_SRC = `${WAIT_SRC}
function* main(A0, f, R) {
  let s = MAP(f);
  for (let i = 0; i < 20 && s.round === 1; i++) {
    s = yield* untilMine(s, 600);
    if (s.round > 1) break;
    if (s.turn === 0 && !s.busy) s = MAP(yield { steps: CONFIRM });
  }
}`;

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['set', 'pointer', 'nostart', 'labels', 'footprint', 'map']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'kilowattcountry play: all passed');
process.exit(failed ? 1 : 0);
