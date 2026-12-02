// Sevenfold Vale played through romdev on GL and on WebGPU, with pictures to look at.
//
//   node tests/sevenfoldvale-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/sevenfoldvale]
//
// One run per GPU (seats: a person on pad 1 and a Normal CPU, seed 7):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6)
//     and back returns to the title; then the test switch starts the match from the shell's menu tick;
//   - the how-to-play card is up at the start and the confirm action closes it;
//   - the pointer: two taps on the highlighted folk plaque choose that folk (a pointer pick, recorded);
//   - the pad: the person confirms whatever the cursor offers, decision after decision, and once takes a reshape back
//     with the back action (undo) while the cottage is asked; the CPU plays its turns through the pad's actions;
//   - pictures: the card, the folk plaques, a cottage's ghost and its cost over the hex, later in the game;
//   - `replay`: the match so far replayed from its own input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the CPU's presses left out of the recording) must not match; with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer channel left out) neither; and with no seats switch the title stays.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';
import { PAD_SRC, runBot } from './lib/bot.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'sevenfoldvale-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/sevenfoldvale');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH = { FOLK: 0, PLACE: 1, START_BOON: 2, ACT: 3, BUILDQ: 4, SPADE: 6, LEECH: 9, OVER: 10 };

// the title's pages, on a load of their own (the seats switch is read on every menu tick, so a play run sends it first)
async function titlePages(gpu) {
  const h = await openCart('sevenfoldvale', { gpu, seed: 1, tag: `${gpu}-title` });
  const d = await looker(h, ['shell.'], { strip: 'shell.' });
  const sh = () => d.s;
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    let t = await d.step(40);
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    await d.plan([[5, 'down'], [20, 'south']], 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    await d.plan([[5, 'east'], [25, 'down'], [40, 'south']], 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    await d.plan([[5, 'east']], 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

/* the pad's stretch of the match, as a bot inside romdev (tests/lib/bot.mjs: input({op:'policy'}), one request): confirm
 * what the cursor offers, take one reshape back while the cottage is asked, a picture of the ghost once */
const PAD_BOT = `${PAD_SRC}
const PH = ${JSON.stringify(PH)};
function* main(A, f, R) {
  let F = f;
  const sv = () => { const o = {}; for (const k in F) if (k.startsWith('sv.') || k.startsWith('cw.three')) o[k.slice(k.indexOf('.') + 1)] = F[k]; return o; };
  const press = function* (b, frames = 26) { F = yield { steps: pressSteps(b, frames) }; };
  R.ghostShot = false; R.undone = false; R.checks = [];
  let guard = 0;
  while (guard++ < 200) {
    const s = sv();
    if (s.phase === PH.OVER || (s.pad_moves >= 30 && R.undone && R.ghostShot)) break;
    if (s.turn !== 0) { F = yield { steps: [{ frames: 60 }] }; continue; }
    if (s.phase === PH.ACT && !R.ghostShot && s.ghost_shown > 0 && s.round >= 2) { F = yield { steps: [{ frames: 4 }] }; if (A.shots) yield { shot: A.gpu + '-3-ghost' }; R.ghostShot = true; }
    if (s.phase === PH.BUILDQ && !R.undone) {
      yield* press('east');
      const t = sv();
      R.checks.push([t.undos === 1 && (t.phase === PH.ACT || t.phase === PH.SPADE) ? 1 : 0, A.gpu + ': back takes the reshape back while the cottage is asked (undos ' + t.undos + ', phase ' + t.phase + ')']);
      R.undone = true;
      continue;
    }
    yield* press('south');
  }
}`;

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('sevenfoldvale', { gpu, seed: 1, tag: `${gpu}${control ? '-control' : ''}` });
  let d;
  const sv = () => d.s;
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const press = (button, frames = 26) => d.press(button, frames - 2, 2);
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env SEVENFOLDVALE_SEED=7' : `env SEVENFOLDVALE_SEATS=p,c1 SEVENFOLDVALE_SEED=7${sw}`);
    d = await looker(h, ['sv.', 'cw.three', 'shell.'], { strip: ['sv.', 'cw.three'] });
    let s = await d.step(60);
    if (control === 'nostart') {
      const t = d.F['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    check(s.help === 1 && s.phase === PH.FOLK && s.turn === 0, `${gpu}: the how-to-play card is up, seat 1 to choose a folk (help ${s.help}, phase ${s.phase}, turn ${s.turn})`);
    await shot('1-help');
    s = await press('south', 30);
    check(s.help === 0 && s.decisions === 0, `${gpu}: confirm closes the card without playing a move (help ${s.help}, decisions ${s.decisions})`);
    await shot('2-folks');
    /* the pointer: tap the highlighted plaque twice (look, then play) */
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const tap = () => { const px = sv().target_px; return d.tap(Math.round(px[0] * k), Math.round(px[1] * k), 10); };
    await tap();
    s = await tap();
    check(s.pointer_picks === 1 && s.decisions === 1, `${gpu}: two taps on the highlighted plaque choose a folk (pointer picks ${s.pointer_picks}, decisions ${s.decisions})`);
    /* the pad: confirm what the cursor offers; take one reshape back while the cottage is asked (one policy run) */
    const r = await runBot(h, { src: PAD_BOT, args: { gpu, shots: !control }, fields: d.names, maxFrames: 200 * 60, shotDir: control ? null : OUT });
    for (const [ok, msg] of r.result.checks) check(ok, msg);
    const ghostShot = r.result.ghostShot;
    s = await d.look();
    check(s.pad_moves >= 12 && s.cpu_moves >= 6, `${gpu}: the person and the CPU both play (pad moves ${s.pad_moves}, CPU moves ${s.cpu_moves})`);
    check(ghostShot && s.ghost_shown > 0 && s.cost_shown > 0, `${gpu}: a ghost and the reshaping cost show before a move (ghost frames ${s.ghost_shown}, cost frames ${s.cost_shown})`);
    check(s.buildings_landed > 0 && s.reshapes_shown > 0 && s.tokens_flown > 0, `${gpu}: buildings land, land is reshaped and power tokens fly (buildings ${s.buildings_landed}, reshapes ${s.reshapes_shown}, tokens ${s.tokens_flown})`);
    await shot('4-later');
    check(s['three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['three.missing']})`);
    const hash = s.hash, frame = d.F['cw.frame'];
    await h.command('replay');
    /* a look now and every 300 frames, 10 at most (one request) */
    s = await d.until('(s) => !!s.replay_done', { every: 300, limit: 3000 });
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
console.log(failed ? `${failed} failed` : 'sevenfoldvale play: all passed');
process.exit(failed ? 1 : 0);
