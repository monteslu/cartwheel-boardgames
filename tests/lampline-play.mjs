// Lampline played through romdev on GL and on WebGPU, with pictures to look at.
//
//   node tests/lampline-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/lampline]
//
// One run per GPU (a person first, a Normal CPU second, Europe, seed 9):
//   - the title: "How to play" and "Credits" open their pages (the shell's screen 6) and back returns to the title
//     (a load of its own: the seats switch is read on every menu tick, so a play run sends it first);
//   - the how-to-play card is open at the start; confirm closes it and plays nothing;
//   - the opening tickets: the pointer taps a ticket (the cursor goes there), taps it again (kept); the pad hops and
//     confirms the next (a second decision); confirms finish the opening choice;
//   - the CPU keeps its tickets and plays its turns through the pad's actions;
//   - `replay`: the match so far replayed from its own input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame (the rules do not depend on the renderer).
// CONTROLS that must fail: the same replay with CW_TEST_SET_UNRECORDED=1 (the CPU's presses left out of the
// recording) or CW_TEST_POINTER_UNRECORDED=1 (the pointer left out) must not match; with no seats switch the title
// stays put (the menu tick is what starts a test match).
// Pictures: <out>/<gpu>-<step>.png. Each run takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { fieldNames } from './lib/bot.mjs';
import { looker, planSteps, tapSteps } from './lib/seqlook.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'lampline-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/lampline');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
/* every input below is one input sequence with its look (tests/lib/seqlook.mjs): a press and the state after it, one call */

async function titlePages(gpu) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}-title` });
  const L = looker(h, ['shell.screen', 'shell.page']);
  const sh = (f) => ({ screen: f['shell.screen'], page: f['shell.page'] });
  try {
    let t = sh(await L.run([{ frames: 40 }]));
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    t = sh(await L.run(planSteps([[5, 'down'], [20, 'south']], 50)));
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    t = sh(await L.run(planSteps([[5, 'east'], [25, 'down'], [40, 'south']], 70)));
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    t = sh(await L.run(planSteps([[5, 'east']], 30)));
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('lampline', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env LAMPLINE_MAP=0 LAMPLINE_SEED=9' : `env LAMPLINE_SEATS=p:c1 LAMPLINE_MAP=0 LAMPLINE_SEED=9${sw}`);
    const L = looker(h, [...await fieldNames(h, 'lampline.'), 'cw.three.missing', 'shell.screen', 'bk.tip_shown', 'bk.tip_pointer', 'bk.tip_focus'], 'lampline.');
    let s = await L.run([{ frames: 150 }]);
    if (control === 'nostart') {
      check(s['shell.screen'] === 1 && !s.matches, `CONTROL ${gpu}: with no seats switch the title stays (screen ${s['shell.screen']}, matches ${s.matches}): caught`);
      return null;
    }
    check(s.help === 1 && s.seat === 0 && s.decisions === 0, `${gpu}: the match opens on the how-to card, the person to move (help ${s.help}, seat ${s.seat})`);
    await shot('1-card');
    s = await L.run(planSteps([[5, 'south']], 40));
    check(s.help === 0 && s.decisions === 0 && s.mode === 4, `${gpu}: confirm closes the card and plays nothing; the opening tickets are on offer (help ${s.help}, decisions ${s.decisions}, mode ${s.mode})`);
    const k = (h.loaded.fbWidth || 1280) / 1280;
    const at = (i) => ({ x: Math.round(s.target_px[2 * i] * k), y: Math.round(s.target_px[2 * i + 1] * k) });
    const pt = (i, frames = 12) => { const p = at(i); return L.run(tapSteps(p.x, p.y, frames)); };
    /* the pointer: a ticket the cursor is not on (keep targets are kind 9) */
    const keeps = s.target_kind.map((kd, i) => (kd === 9 && i < s.targets ? i : -1)).filter((i) => i >= 0);
    const pick = keeps.find((i) => i !== s.cursor);

    {
      /* the tooltip (bk_tip.h): the pointer resting on a ticket (no button) shows its box at once, picked by the pointer
       * (bk.tip_pointer), and plays nothing */
      const was = s;
      s = await L.run([{ pointer: { ...at(pick), left: false }, frames: 8 }]);
      check(s['bk.tip_pointer'] === 1 && s['bk.tip_focus'] >= 0 && s['bk.tip_shown'] > was['bk.tip_shown'] && s.decisions === 0,
        `${gpu}: a pointer resting on a ticket shows its tooltip and plays nothing (focus ${s['bk.tip_focus']}, by the pointer ${s['bk.tip_pointer']}, shown ${was['bk.tip_shown']} to ${s['bk.tip_shown']}, decisions ${s.decisions})`);
    }
    s = await pt(pick, 30);
    check(s.decisions === 0 && s.cursor === pick, `${gpu}: a tap on a ticket puts the cursor there (cursor ${s.cursor}, decisions ${s.decisions})`);
    await shot('2-pointer-ticket');
    s = await pt(pick, 60);
    check(s.decisions === 1 && s.tickets[0] === 1, `${gpu}: a second tap keeps it (decisions ${s.decisions}, tickets ${s.tickets[0]})`);
    /* the pad: hop the cursor and confirm what it lands on */
    const before = s.cursor;
    s = await L.run(planSteps([[5, 'down']], 30));
    check(s.cursor !== before, `${gpu}: the pad moves the cursor (${before} to ${s.cursor})`);
    await shot('3-pad-cursor');
    s = await L.run(planSteps([[5, 'south']], 60));
    check(s.decisions === 2, `${gpu}: confirm plays the target under the cursor (decisions ${s.decisions})`);
    /* confirms finish the opening choice and a first turn; the CPU keeps its tickets and plays (one plan, one call) */
    s = await L.run(planSteps(Array.from({ length: 8 }, (_, i) => [10 + i * 80, 'south']), 2400));
    check(s.cpu_moves >= 3 && s.turns >= 2, `${gpu}: the CPU kept tickets and played its turn through the pad's actions (cpu moves ${s.cpu_moves}, decisions ${s.decisions}, turns ${s.turns})`);
    await shot('4-after-cpu');
    check(s['cw.three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['cw.three.missing']})`);
    const hash = s.hash, frame = L.frameCount;
    await h.command('replay');
    /* one range that stops when the replay is done (looked at every 400 frames, 8 at most, as before) */
    s = await L.look();
    if (!s.replay_done) s = await L.run([{ frames: 3200 }], { field: 'lampline.replay_done', equals: 1, every: 400 });
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `CONTROL ${gpu}: with ${control === 'set' ? 'set actions' : 'the pointer'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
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
console.log(failed ? `${failed} failed` : 'lampline play: all passed');
process.exit(failed ? 1 : 0);
