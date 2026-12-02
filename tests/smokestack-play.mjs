// Smokestack played through romdev on GL and on WebGPU, with pictures to look at.
//
//   node tests/smokestack-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/smokestack]
//
// One run per GPU (seats: a person on pad 1 and a Normal CPU, seed 7):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6)
//     and back returns to the title; then the test switch starts the match from the shell's menu tick;
//   - the how-to-play card is up at the start and the confirm action closes it;
//   - the pointer: two taps on the highlighted plaque drop out of the auction (a pointer pick, recorded);
//   - the pad: the person confirms whatever the cursor offers, decision after decision, and once takes a tile
//     back with the back action (undo) while choosing its exit; the CPU plays its turns through the pad's actions;
//   - pictures: the card, the auction, a tile's ghost preview, a train on its run, later in the game;
//   - `replay`: the match so far replayed from its own input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the CPU's presses left out of the recording) must not match; with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer channel left out) neither; and with no seats switch the title stays.
// The pad's decisions run inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request); the rest is one
// input sequence a step with its look.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames, PAD_SRC, runBot } from './lib/bot.mjs';
import { looker, planSteps, tapSteps } from './lib/seqlook.mjs';
/* every input below is one input sequence with its look (tests/lib/seqlook.mjs): a press and the state after it, one call */
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'smokestack-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/smokestack');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH = { BID: 0, ACTION: 1, BUILD: 3, EXIT: 4, HAUL: 7, OVER: 11 };


// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('smokestack', { gpu, seed: 1, tag: `${gpu}-title` });
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  const L = looker(h, ['shell.screen', 'shell.page']);
  const sh = (f) => ({ screen: f['shell.screen'], page: f['shell.page'] });
  try {
    let t = sh(await L.run([{ frames: 40 }]));
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = sh(await L.run(planSteps([[5, 'down'], [20, 'south']], 50)));
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    t = sh(await L.run(planSteps([[5, 'east'], [25, 'down'], [40, 'south']], 70)));
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    t = sh(await L.run(planSteps([[5, 'east']], 30)));
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

/* the pad's part, as a bot (tests/lib/bot.mjs, run in the policy op): confirm what the cursor offers, decision after
 * decision, and take one tile back while choosing its exit; F is the latest look */
let F = null;
const rl = () => { const o = {}; for (const key in F) if (key.startsWith('rl.')) o[key.slice(3)] = F[key]; return o; };
function* act(steps) { F = yield { steps }; }
function* press(button, frames = 26) { yield* act(pressSteps(button, frames)); }
function* main(A0, f, R) {
  F = f;
  let ghostShot = false, trainShot = false, undone = false, guard = 0;
  R.checks = [];
  while (guard++ < 120) {
    const s = rl();
    if (s.phase === PH.OVER || (s.pad_moves >= 24 && undone && trainShot)) break;
    if (s.turn !== 0) { yield* act([{ frames: 60 }]); continue; }
    if (s.phase === PH.EXIT && !ghostShot) { if (A.shots) yield { shot: `${A.gpu}-3-ghost` }; ghostShot = true; } /* (taken before the next step) */
    if (s.phase === PH.EXIT && !undone) {
      yield* press('east');
      const t = rl();
      R.checks.push([t.undos === 1 && t.phase === PH.BUILD ? 1 : 0, `${A.gpu}: back takes the tile back before it is laid (undos ${t.undos}, phase ${t.phase})`]);
      undone = true;
      continue;
    }
    yield* press('south');
    const t = rl();
    if (!trainShot && t.trains_run > 0) {
      yield* act([{ frames: 40 }]);
      if (A.shots) yield { shot: `${A.gpu}-4-train` };
      yield* act([{ frames: 1 }]); /* (the policy op takes a shot with the next step: one frame, in every run) */
      trainShot = true;
    }
  }
  R.ghostShot = ghostShot; R.trainShot = trainShot;
}
const BOT_SRC = [`const PH = ${JSON.stringify(PH)};`, PAD_SRC, `let F = null; const rl = ${rl}; ${act} ${press} ${main}`].join('\n');

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('smokestack', { gpu, seed: 1, tag: `${gpu}${control ? '-control' : ''}` });
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env SMOKESTACK_SEED=7' : `env SMOKESTACK_SEATS=p,c1 SMOKESTACK_SEED=7${sw}`);
    if (control === 'nostart') {
      const t = (await looker(h, ['shell.screen']).run([{ frames: 60 }]))['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    const fields = await fieldNames(h, 'rl.');
    const L = looker(h, [...fields, 'cw.three.missing'], 'rl.');
    let s = await L.run([{ frames: 60 }]);
    check(s.help === 1 && s.phase === PH.BID && s.turn === 0, `${gpu}: the how-to-play card is up, seat 1 to bid (help ${s.help}, phase ${s.phase}, turn ${s.turn})`);
    await shot('1-help');
    s = await L.run(planSteps([[2, 'south']], 30));
    check(s.help === 0 && s.decisions === 0, `${gpu}: confirm closes the card without playing a move (help ${s.help}, decisions ${s.decisions})`);
    await shot('2-auction');
    if (!control) { await tipHover(h, check, `${gpu}: the second seat's money`, 0.26, 0.085); s = await L.look(); }
    /* the pointer: tap the highlighted plaque twice (look, then play); each tap one sequence with its look */
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const tap = async () => { s = await L.run(tapSteps(Math.round(s.target_px[0] * k), Math.round(s.target_px[1] * k), 10)); };
    await tap();
    await tap();
    check(s.pointer_picks === 1 && s.phase !== PH.BID, `${gpu}: two taps on the highlighted plaque play it (pointer picks ${s.pointer_picks}, phase ${s.phase})`);
    /* the pad: one policy run */
    const r = await runBot(h, { src: BOT_SRC, args: { gpu, shots: !control }, fields, maxFrames: 120 * 80, shotDir: control ? null : OUT });
    for (const [ok, msg] of r.result.checks || []) check(ok, msg);
    s = await L.look();
    check(s.pad_moves >= 12 && s.cpu_moves >= 6, `${gpu}: the person and the CPU both play (pad moves ${s.pad_moves}, CPU moves ${s.cpu_moves})`);
    check(r.result.ghostShot && s.ghost_shown > 0, `${gpu}: a tile's ghost shows before it is laid (ghost frames ${s.ghost_shown})`);
    check(s.tiles_landed > 0 && s.trains_run > 0, `${gpu}: tiles land and a train runs (tiles ${s.tiles_landed}, trains ${s.trains_run})`);
    await shot('5-later');
    check(s['cw.three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['cw.three.missing']})`);
    const hash = s.hash, frame = L.frameCount;
    await h.command('replay');
    /* one range that stops when the replay is done (looked at every 300 frames, 10 at most, as before) */
    s = await L.look();
    if (!s.replay_done) s = await L.run([{ frames: 3000 }], { field: 'rl.replay_done', equals: 1, every: 300 });
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `${gpu} CONTROL: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
    else check(s.replay_done === 1 && s.replay_match === 1 && s.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${s.replay_done}, state ${s.replay_match}, input ${s.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['set', 'pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'smokestack play: all passed');
process.exit(failed ? 1 : 0);
