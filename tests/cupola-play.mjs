// Cupola played through romdev on GL and on WebGPU, with pictures to look at.
//
//   node tests/cupola-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/cupola]
//
// The title first, on a load of its own: "How to play" opens its page and right turns it to the second (the gifts),
// "Credits" opens its page, and back returns to the title.
// Then one run per GPU (seats: a person on pad 1 as Coral and a Normal CPU as Ink, seed 7):
//   - the setup card: the cursor starts on Begin; two taps on "With gifts" turn gifts on (each seat's gift shows);
//     the pad steps left to "Plain rules" and takes it (gifts off), down to Begin and begins;
//   - the how-to-play card is open at the start; confirm closes it;
//   - the pad sets out both builders (the middle, then one to the right), the CPU sets out its two;
//   - the pad: choose a builder, back out, choose it again, hop to another lit space (a ghost builder shows), step,
//     then build (a ghost level shows first);
//   - the CPU plays its turn through the pad's actions;
//   - the pointer: a tap on a builder and a tap again to take it, the same on a lit space to step and on one to build;
//   - `replay`: the match so far replayed from its own input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame (the rules do not depend on the renderer).
// CONTROLS that must fail: the same replay with CW_TEST_SET_UNRECORDED=1 (the CPU's presses left out of the
// recording) must not match; with CW_TEST_POINTER_UNRECORDED=1 (the taps left out) must not match; with no seats
// switch the title stays put.
// Pictures: <out>/<gpu>-<step>.png. Each run takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cupola-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/cupola');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
const T_TARGETS = 29, OP_PLAY = 1, OP_PICK = 2;

async function titlePages(gpu) {
  const h = await openCart('cupola', { gpu, seed: 1, tag: `${gpu}-title` });
  const sh = async () => { const s = await h.state(); return { screen: s['shell.screen'], page: s['shell.page'] }; };
  const shot = async (name) => h.shot(join(OUT, `${gpu}-${name}.png`));
  try {
    await h.step(40);
    let t = await sh();
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    const a0 = await h.now();
    await h.timeline([tap(a0 + 5, 'down'), tap(a0 + 20, 'south')], a0 + 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-how-to-play');
    const ap = await h.now();
    await h.timeline([tap(ap + 5, 'right')], ap + 30);
    await shot('0-how-to-play-2');
    const a1 = await h.now();
    await h.timeline([tap(a1 + 5, 'east'), tap(a1 + 25, 'down'), tap(a1 + 40, 'south')], a1 + 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await shot('0-credits');
    const a2 = await h.now();
    await h.timeline([tap(a2 + 5, 'east')], a2 + 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('cupola', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const g = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('cu.') || k.startsWith('cw.three')) o[k.slice(k.indexOf('.') + 1)] = v; return o; };
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const k = (h.loaded.fbWidth || 1280) / 1280; /* canvas px (1280 wide) to the cart's pixels */
  const press = async (button, frames = 14) => { const at = await h.now(); await h.timeline([tap(at + 2, button)], at + frames); };
  const point = async (i, frames = 14) => {
    const px = (await g()).target_px;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  /* tap to look, tap again to take */
  const take = async (i) => { if ((await g()).cursor !== i) await point(i); await point(i, 24); };
  const lit = (s, op, want = () => true) => s.target_op.findIndex((o, i) => i < 25 && o === op && want(i));
  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env CUPOLA_SEED=7' : `env CUPOLA_SEATS=p:c1 CUPOLA_SEED=7${sw}`);
    if (control === 'nostart') {
      await h.step(60);
      const sc = (await h.state())['shell.screen'];
      check(sc === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${sc}): caught`);
      return null;
    }
    await h.step(60);
    let s = await g();
    check(s.setup === 1 && s.setup_cursor === 2, `${gpu}: the setup card is up, the cursor on Begin (setup ${s.setup}, cursor ${s.setup_cursor})`);
    /* two taps on With gifts */
    {
      const px = s.target_px, i = T_TARGETS + 1;
      for (let n = 0; n < 2; n++) {
        const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
        await call('input', { op: 'pointer', x, y, left: true }, h.session);
        await h.step(2);
        await call('input', { op: 'pointer', x, y, left: false }, h.session);
        await h.step(14);
      }
    }
    s = await g();
    check(s.gifts === 1 && s.setup === 1, `${gpu}: two taps on With gifts turn gifts on (gifts ${s.gifts})`);
    await shot('1-setup-gifts');
    await press('left');
    await press('south');
    s = await g();
    check(s.gifts === 0, `${gpu}: the pad takes Plain rules (gifts ${s.gifts}, cursor ${s.setup_cursor})`);
    await press('down');
    await press('south', 30);
    s = await g();
    check(s.setup === 0 && s.help === 1 && s.phase === 1 && s.seat === 0, `${gpu}: Begin starts the match on the how-to card (setup ${s.setup}, help ${s.help}, phase ${s.phase})`);
    await shot('2-card');
    await press('south', 20);
    s = await g();
    check(s.help === 0, `${gpu}: confirm closes the card`);
    /* setting out with the pad: the middle, then the next space to the right */
    await press('south', 20);
    await press('right', 12);
    await press('south', 30);
    s = await g();
    check(s.person_moves === 2 && s.seat === 1, `${gpu}: both builders set out with the pad (person moves ${s.person_moves}, seat ${s.seat})`);
    await h.step(500);
    s = await g();
    check(s.cpu_moves === 2 && s.seat === 0 && s.phase === 2, `${gpu}: the CPU set out its two through the pad's actions (cpu moves ${s.cpu_moves}, phase ${s.phase})`);
    await shot('3-set-out');
    /* the pad: choose, back out, choose again, hop, step, build */
    s = await g();
    const b0 = s.cursor;
    check(s.target_op[b0] === OP_PICK, `${gpu}: the cursor starts on a builder that may step (target ${b0}, op ${s.target_op[b0]})`);
    await press('south');
    s = await g();
    const lit1 = s.target_op.filter((o, i) => i < 25 && o === OP_PLAY).length;
    check(lit1 > 0 && s.target_op[b0] !== OP_PICK, `${gpu}: the builder is chosen, ${lit1} spaces lit`);
    await press('east');
    s = await g();
    check(s.target_op[b0] === OP_PICK, `${gpu}: back puts the choice back`);
    await press('south');
    await press('up');
    s = await g();
    check(s.target_op[s.cursor] === OP_PLAY && s.ghost_shown > 0, `${gpu}: the cursor on a lit space shows a ghost builder (ghosts ${s.ghost_shown})`);
    await shot('4-ghost-step');
    await press('south', 50);
    s = await g();
    check(s.person_moves === 3 && s.phase === 4, `${gpu}: stepped with the pad (person moves ${s.person_moves}, phase ${s.phase})`);
    await shot('5-ghost-build');
    const hb = s.heights.reduce((a, b) => a + b, 0);
    await press('south', 50);
    s = await g();
    check(s.person_moves === 4 && s.seat === 1 && s.heights.reduce((a, b) => a + b, 0) === hb + 1, `${gpu}: built with the pad (person moves ${s.person_moves}, levels ${hb} -> ${s.heights.reduce((a, b) => a + b, 0)})`);
    await h.step(600);
    s = await g();
    check(s.cpu_moves === 4 && s.seat === 0, `${gpu}: the CPU stepped and built through the pad's actions (cpu moves ${s.cpu_moves})`);
    await shot('6-after-cpu');
    /* a hover alone (no press) on a space nothing can be done with: its tooltip shows at once, picked by the pointer,
     * and the rules do not move (bk_tip.h) */
    {
      const free = s.target_op.findIndex((o, i) => i < 25 && o === 0 && s.heights[i] < 4);
      const t0 = await h.state();
      await call('input', { op: 'pointer', x: Math.round(s.target_px[2 * free] * k), y: Math.round(s.target_px[2 * free + 1] * k), left: false }, h.session);
      await h.step(4);
      const t1 = await h.state();
      check(free >= 0 && t1['bk.tip_pointer'] === 1 && t1['bk.tip_focus'] >= 0 && t1['bk.tip_shown'] > t0['bk.tip_shown'] && t1['cu.hash'] === t0['cu.hash'],
        `${gpu}: pointer: resting on a space shows its tooltip and changes no rules (space ${free}, focus ${t1['bk.tip_focus']}, by the pointer ${t1['bk.tip_pointer']}, frames shown ${t0['bk.tip_shown']} to ${t1['bk.tip_shown']})`);
      s = await g();
    }
    /* the pointer: a builder, a space, a build */
    const picks0 = s.pointer_picks;
    const pb = lit(s, OP_PICK);
    await take(pb);
    s = await g();
    const ps = lit(s, OP_PLAY);
    check(ps >= 0, `${gpu}: a tap and a tap again on a builder takes it (lit space ${ps})`);
    await take(ps);
    s = await g();
    check(s.person_moves === 5 && s.phase === 4, `${gpu}: two taps on a lit space step there (person moves ${s.person_moves}, phase ${s.phase})`);
    const pbld = lit(s, OP_PLAY);
    await take(pbld);
    await h.step(30);
    s = await g();
    check(s.person_moves === 6 && s.pointer_picks === picks0 + 3, `${gpu}: two taps on a lit space build there (person moves ${s.person_moves}, pointer choices ${picks0} -> ${s.pointer_picks}: builder, step, build)`);
    await h.step(600);
    s = await g();
    await shot('7-later');
    check(s['three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['three.missing']})`);
    const hash = s.hash, frame = h.frame;
    await h.command('replay');
    for (let i = 0; i < 8 && !(await g()).replay_done; i++) await h.step(300);
    s = await g();
    if (control) check(s.replay_done === 1 && !(s.replay_match && s.replay_hash_match), `${gpu} CONTROL: with ${control === 'set' ? 'the CPU presses' : 'the taps'} left out of the recording the replay differs (state ${s.replay_match}, input ${s.replay_hash_match}): caught`);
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
console.log(failed ? `${failed} failed` : 'cupola play: all passed');
process.exit(failed ? 1 : 0);
