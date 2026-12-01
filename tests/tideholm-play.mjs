// Tideholm played through romdev on GL and on WebGPU, with pictures to look at.
//
//   node tests/tideholm-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/tideholm] [--map wild|outer|cross|saltwaste|scattered]
//   (--map: the map the pointer picks on the setup card, Wild coast by default; a sea map plays the same checks there)
//
// One run per GPU (seats: a person on pad 1 and two Normal CPUs, seed 7):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6)
//     and back returns to the title; then the test switch starts the match from the shell's menu tick;
//   - the how-to-play card is up at the start and the confirm action closes it;
//   - the pointer: a tap on a lit corner away from the cursor moves the cursor there, a second places the hamlet (a
//     pointer pick, recorded);
//   - the pad: the person confirms whatever the cursor offers, decision after decision, and once takes a hamlet back
//     with the back action (undo) while its path is asked; the CPUs play their turns through the pad's actions;
//   - pictures: the card, the island at the start, a ghost before a move, later in the game;
//   - `replay`: the match so far replayed from its own input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the CPU's presses left out of the recording) must not match; with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer channel left out) neither; and with no seats switch the title stays.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'tideholm-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/tideholm');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH = { SETUP_HAMLET: 0, SETUP_PATH: 1, ROLL: 2, MAIN: 8, OVER: 13 };
const MAPS = ['wild', 'classic', 'outer', 'cross', 'saltwaste', 'scattered']; /* rules.h TH_MAP_* */
const mapIdx = argv.indexOf('--map');
const MAP = MAPS.indexOf(mapIdx >= 0 ? argv[mapIdx + 1] : 'wild');
if (MAP < 0) { console.error(`--map: one of ${MAPS.join(', ')}`); process.exit(2); }

const tapB = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });

// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('tideholm', { gpu, seed: 1, tag: `${gpu}-title` });
  const sh = async () => { const s = await h.state(); return { screen: s['shell.screen'], page: s['shell.page'] }; };
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    await h.step(40);
    let t = await sh();
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    const a0 = await h.now();
    await h.timeline([tapB(a0 + 5, 'down'), tapB(a0 + 20, 'south')], a0 + 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    const a1 = await h.now();
    await h.timeline([tapB(a1 + 5, 'east'), tapB(a1 + 25, 'down'), tapB(a1 + 40, 'south')], a1 + 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    const a2 = await h.now();
    await h.timeline([tapB(a2 + 5, 'east')], a2 + 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('tideholm', { gpu, seed: 1, tag: `${gpu}${control ? '-control' : ''}` });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('th.') || k.startsWith('cw.three')) o[k.slice(k.indexOf('.') + 1)] = v; return o; };
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const press = async (button, frames = 26) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons: [button], until: at + 5 }], at + frames); };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env TIDEHOLM_SEED=7' : `env TIDEHOLM_SEATS=p,c1,c1 TIDEHOLM_SEED=7${sw}`);
    await h.step(60);
    if (control === 'nostart') {
      const t = (await h.state())['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await st();
    /* the setup card: the island's two maps, the cursor on Classic; the pointer chooses Wild coast (a tap to look, a tap to play) */
    check(s.setup === 1 && s.map === 1, `${gpu}: the setup card is up, the cursor on the Classic island (setup ${s.setup}, map ${s.map})`);
    await shot('0-setup');
    {
      const kk = (h.loaded.fbWidth || 1280) / 1280;
      const wild = s.target_code.findIndex((c) => c === 105000 + MAP);
      const wx = s.tpx[2 * wild], wy = s.tpx[2 * wild + 1];
      const tapw = async () => {
        await call('input', { op: 'pointer', x: Math.round(wx * kk), y: Math.round(wy * kk), left: true }, h.session);
        await h.step(2);
        await call('input', { op: 'pointer', x: Math.round(wx * kk), y: Math.round(wy * kk), left: false }, h.session);
        await h.step(10);
      };
      await tapw();
      await tapw();
      await h.step(20);
      s = await st();
      check(wild >= 0 && s.setup === 0 && s.map === MAP && s.map_picks === 1, `${gpu}: two taps on the ${MAPS[MAP]} plaque deal that map (setup ${s.setup}, map ${s.map}, picks ${s.map_picks})`);
    }
    check(s.help === 1 && s.phase === PH.SETUP_HAMLET && s.turn === 0, `${gpu}: the how-to-play card is up, seat 1 to place a hamlet (help ${s.help}, phase ${s.phase}, turn ${s.turn})`);
    await shot('1-help');
    await press('south', 30);
    s = await st();
    check(s.help === 0 && s.decisions === 0, `${gpu}: confirm closes the card without playing a move (help ${s.help}, decisions ${s.decisions})`);
    await shot('2-island');
    /* the pointer resting over a player's hand (no press): the band names what is there, and nothing is played */
    {
      const kk = (h.loaded.fbWidth || 1280) / 1280;
      const shown0 = (await h.state())['bk.tip_shown'];
      await call('input', { op: 'pointer', x: Math.round(120 * kk), y: Math.round(78 * kk), left: false }, h.session);
      await h.step(6);
      const t = await st(), tip = await h.state();
      check(t.decisions === 0, `${gpu}: a pointer resting on a hand plays nothing (decisions ${t.decisions})`);
      check(tip['bk.tip_shown'] > shown0 && tip['bk.tip_pointer'] === 1 && tip['bk.tip_focus'] >= 1024,
        `${gpu}: the pointer resting on a hand shows its tooltip (shown ${shown0} to ${tip['bk.tip_shown']}, focus ${tip['bk.tip_focus']}, by the pointer ${tip['bk.tip_pointer']})`);
      await shot('2b-hover');
    }
    /* the pointer: tap a lit corner away from the cursor twice (the first looks: the cursor moves there; the second plays) */
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const lit = s.target_code.map((c, i) => ({ i, c })).filter((t) => t.c >= 1000 && t.c < 2000 && t.i !== s.target);
    const cur = [s.tpx[2 * s.target], s.tpx[2 * s.target + 1]];
    lit.sort((a, b) => Math.hypot(s.tpx[2 * b.i] - cur[0], s.tpx[2 * b.i + 1] - cur[1]) - Math.hypot(s.tpx[2 * a.i] - cur[0], s.tpx[2 * a.i + 1] - cur[1]));
    const aim = lit[0].i, ax = s.tpx[2 * aim], ay = s.tpx[2 * aim + 1];
    const tap = async () => {
      await call('input', { op: 'pointer', x: Math.round(ax * k), y: Math.round(ay * k), left: true }, h.session);
      await h.step(2);
      await call('input', { op: 'pointer', x: Math.round(ax * k), y: Math.round(ay * k), left: false }, h.session);
      await h.step(10);
    };
    await tap();
    s = await st();
    check(s.target === aim && s.decisions === 0, `${gpu}: a first tap on another lit corner moves the cursor there and plays nothing (cursor ${s.target}, decisions ${s.decisions})`);
    await tap();
    s = await st();
    check(s.pointer_picks === 1 && s.decisions === 1, `${gpu}: a second tap on it places the hamlet (pointer picks ${s.pointer_picks}, decisions ${s.decisions})`);
    /* the pad: confirm what the cursor offers; take the second hamlet back while its path is asked */
    let ghostShot = false, undone = false, guard = 0;
    while (guard++ < 200) {
      s = await st();
      if (s.phase === PH.OVER || (s.pad_moves >= 25 && undone && ghostShot)) break;
      if (s.turn !== 0) { await h.step(60); continue; }
      if (!ghostShot && s.phase >= PH.ROLL && s.ghost_shown > 0 && s.turns >= 2 && s.target_code[s.target] >= 1000 && s.target_code[s.target] < 100000) { await h.step(4); await shot('3-ghost'); ghostShot = true; }
      if (s.phase === PH.SETUP_PATH && !undone && s.decisions >= 2) {
        await press('east');
        const t = await st();
        check(t.undos === 1 && t.phase === PH.SETUP_HAMLET, `${gpu}: back takes the hamlet back while its path is asked (undos ${t.undos}, phase ${t.phase})`);
        undone = true;
        continue;
      }
      await press('south');
    }
    s = await st();
    check(s.pad_moves >= 12 && s.cpu_moves >= 6, `${gpu}: the person and the CPU both play (pad moves ${s.pad_moves}, CPU moves ${s.cpu_moves})`);
    check(ghostShot && s.ghost_shown > 0 && s.cost_shown > 0, `${gpu}: a ghost and the cost show before a move (ghost frames ${s.ghost_shown}, cost frames ${s.cost_shown})`);
    check(s.buildings_landed > 0 && s.dice_thrown > 0 && s.cards_flown > 0, `${gpu}: buildings land, dice are thrown and cards fly to the hands (buildings ${s.buildings_landed}, dice ${s.dice_thrown}, cards ${s.cards_flown})`);
    await shot('4-later');
    check(s['three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['three.missing']})`);
    const hash = s.hash, frame = h.frame;
    await h.command('replay');
    try {
      for (let i = 0; i < 40 && !(await st()).replay_done; i++) await h.step(300);
    } catch (e) { /* the cart stopped: its last words, then the failure */
      console.log(JSON.stringify(await h.events().catch(() => null)).slice(-3000));
      throw e;
    }
    s = await st();
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `${gpu} CONTROL: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
    else check(s.replay_done === 1 && s.replay_match === 1 && s.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${s.replay_done}, state ${s.replay_match}, input ${s.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

/* the pad on the setup card: confirm takes the Classic island the cursor starts on */
async function padMap(gpu) {
  const h = await openCart('tideholm', { gpu, seed: 1, tag: `${gpu}-map` });
  try {
    await h.command('env TIDEHOLM_SEATS=p,c1,c1 TIDEHOLM_SEED=9');
    await h.step(60);
    const at = await h.now();
    await h.timeline([{ frame: at + 2, buttons: ['south'], until: at + 5 }], at + 40);
    const s = await h.state();
    check(s['th.setup'] === 0 && s['th.map'] === 1 && s['th.map_picks'] === 1, `${gpu}: confirm on the setup card deals the Classic island (setup ${s['th.setup']}, map ${s['th.map']})`);
    await h.timeline([{ frame: at + 50, buttons: ['south'], until: at + 53 }], at + 90);
    await h.shot(join(OUT, `${gpu}-0-classic.png`));
  } finally {
    await h.close();
  }
}

const gpus = gpusArg(process.argv);
for (const gpu of gpus) await padMap(gpu);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['set', 'pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'tideholm play: all passed');
process.exit(failed ? 1 : 0);
