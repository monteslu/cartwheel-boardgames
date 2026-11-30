// Wealdmark played through romdev on GL and on WebGPU: every kind of move through the real controls, on the pad and on
// the pointer, the computer's turns, the title's pages, and a replay of the match from its own recording, with pictures
// to look at.
//
//   node tests/wealdmark-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/wealdmark]
//
// The title (a load of its own, no seats switch): How to play and Credits open their pages and back returns.
// The match (seats: a person on pad 1, a hot seat played with the pointer, a Normal computer; game seed 5). Each move
// kind is made by the pad (seat 1) and by the pointer (seat 2), and each must change the rules state as expected (the
// state hash, the move count and the person's count of that kind); a step that only aims (a hop, a first tap, a turn
// of the ghost) must leave the state alone:
//   - a tile laid on a square where it fits one way round (one choice);
//   - a tile laid on a square where it fits more ways, turned first (pad: the turn buttons; pointer: a turn mark);
//   - the tile taken back up in the warden step (pad: back; pointer: the "take back" chip): the state returns to
//     the one before the tile was laid;
//   - a warden stood on the tile; and "no warden";
//   - the how-to card opens and closes without changing the state; the computer plays through the pad's actions;
//   - the pointer resting (no click) on the second seat's plate shows its tooltip at once (bk.tip_focus is that
//     plate's region, bk.tip_pointer 1, bk.tip_shown rising); CONTROL: resting on bare table shows none;
//   - `replay`: the match so far replayed from its input recording must reach the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_SET_UNRECORDED=1 (the computer's presses left out of the recording) or CW_TEST_POINTER_UNRECORDED=1 (the
// pointer left out) must not match; with no seats switch the title stays put.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'wealdmark-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/wealdmark');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
// the game's choice kinds (src/game.h) and the person's move counts (game.person_kinds)
const CELL = 1, TURN = 2, SEG = 3, HOME = 4, BACK = 5;
const KIND = (id) => id >> 12;
const PK = { once: 0, turned: 1, warden: 2, home: 3, back: 4, shoulder: 5 };
const PLACE = 1, WARDEN = 2;

async function titlePages(gpu) {
  const h = await openCart('wealdmark', { gpu, seed: 1, tag: `${gpu}-title` });
  const sh = async () => { const s = await h.state(); return { screen: s['shell.screen'], page: s['shell.page'] }; };
  try {
    await h.step(40);
    let t = await sh();
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    await h.shot(join(OUT, `${gpu}-0-title.png`));
    const a0 = await h.now();
    await h.timeline([tap(a0 + 5, 'down'), tap(a0 + 20, 'south')], a0 + 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    const a1 = await h.now();
    await h.timeline([tap(a1 + 5, 'east'), tap(a1 + 25, 'down'), tap(a1 + 40, 'south')], a1 + 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    const a2 = await h.now();
    await h.timeline([tap(a2 + 5, 'east')], a2 + 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('wealdmark', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const st = async () => {
    const s = await h.state(); const o = {};
    for (const [k, v] of Object.entries(s)) if (k.startsWith('game.') || k.startsWith('cw.three')) o[k.slice(k.indexOf('.') + 1)] = v;
    o.screen = s['shell.screen'];
    return o;
  };
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const targets = (s, kind) => { const out = []; for (let i = 0; i < Math.min(s.ntargets, 64); i++) if (KIND(s.target_code[i]) === kind) out.push(i); return out; };
  /* step in ranges until `seat` may choose (its turn, nothing moving, nothing chosen yet) */
  const until = async (seat, limit = 9000) => {
    let s = await st();
    for (let n = 0; (s.players !== 3 || s.ntargets === 0 || s.turn !== seat || s.busy || s.over || s.plen !== 0 || s.help) && n < limit; n += 20) { await h.step(20); s = await st(); }
    return s;
  };
  const settle = async (s) => { for (let w = 0; s.busy && w < 400; w += 10) { await h.step(10); s = await st(); } return s; };
  const pad = async (button, frames = 20) => { const at = await h.now(); await h.timeline([tap(at + 3, button)], at + frames); return st(); };
  const padTo = async (i) => {
    let s = await st();
    const want = s.target_code[i];
    for (let n = 0; n < 40 && s.cursor !== want; n++) {
      const ci = s.target_code.indexOf(s.cursor), wi = s.target_code.indexOf(want);
      const dx = s.target_px[2 * wi] - s.target_px[2 * ci], dy = s.target_px[2 * wi + 1] - s.target_px[2 * ci + 1];
      s = await pad(Math.abs(dx) >= Math.abs(dy) ? (dx > 0 ? 'right' : 'left') : (dy > 0 ? 'down' : 'up'), 10);
    }
    return s;
  };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const click = async (x, y, frames = 16) => {
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x: Math.round(x * k), y: Math.round(y * k), left: false }, h.session);
    await h.step(frames);
    return st();
  };
  const tapTarget = async (s, i, frames) => click(s.target_px[2 * i], s.target_px[2 * i + 1], frames);
  const ptChoose = async (i, frames = 30) => {
    let s = await st();
    const want = s.target_code[i];
    if (s.cursor !== want) s = await tapTarget(s, i, 12);
    const j = s.target_code.indexOf(want);
    return tapTarget(s, j >= 0 ? j : i, frames);
  };
  const moved = (a, b, kind) => b.state_hash !== a.state_hash && b.moves === a.moves + 1 && b.person_kinds[PK[kind]] === a.person_kinds[PK[kind]] + 1;
  const still = (a, b) => b.state_hash === a.state_hash && b.moves === a.moves;
  /* a lit square where the tile fits n ways round (1, or more), off the cursor when there is a choice */
  const cellWith = (s, many) => { const c = targets(s, CELL).filter((i) => (many ? s.target_turns[i] > 1 : s.target_turns[i] === 1)); return c.find((i) => s.target_code[i] !== s.cursor) ?? c[0]; };

  /* lay the tile on the pad or the pointer, one way or turned; returns the state after, or null when no square fits */
  const lay = async (seat, how, kind, a) => {
    let s = await st();
    const i = cellWith(s, kind === 'turned');
    if (i === undefined) return null;
    if (how === 'pad') {
      s = await padTo(i);
      check(still(a, s) && s.cursor === a.target_code[i], `${gpu}: pad: hops reach a lit square and change no rules`);
      if (kind === 'once') {
        s = await pad('south', 30);
        check(moved(a, s, 'once'), `${gpu}: pad: confirm lays the tile on a square where it fits one way (moves ${a.moves} to ${s.moves})`);
      } else {
        const g0 = s;
        s = await pad('r');
        check(still(a, s) && s.person_kinds[PK.shoulder] === g0.person_kinds[PK.shoulder] + 1, `${gpu}: pad: the turn button turns the ghost and changes no rules`);
        s = await pad('south');
        check(still(a, s) && s.plen === 1 && targets(s, TURN).length > 1, `${gpu}: pad: confirm on a square with more ways round offers the turns (${targets(s, TURN).length})`);
        await shot(`${seat}-turns`);
        s = await pad('r');
        check(still(a, s), `${gpu}: pad: the turn button moves between the turns`);
        s = await pad('south', 30);
        check(moved(a, s, 'turned'), `${gpu}: pad: confirm lays the turned tile (moves ${s.moves}, turned lays ${s.person_kinds[PK.turned]})`);
      }
    } else {
      if (s.cursor === a.target_code[i]) { /* the cursor is on it already (a tap would lay it): aim elsewhere first */
        const o = targets(s, CELL).find((j) => j !== i);
        if (o !== undefined) s = await tapTarget(s, o, 12);
      }
      s = await tapTarget(s, s.target_code.indexOf(a.target_code[i]), 12);
      check(still(a, s) && s.cursor === a.target_code[i] && s.ghosts >= 1, `${gpu}: pointer: a first tap on a square aims the ghost there (ghosts ${s.ghosts})`);
      if (kind === 'once') {
        s = await tapTarget(s, s.target_code.indexOf(a.target_code[i]), 30);
        check(moved(a, s, 'once'), `${gpu}: pointer: a second tap lays the tile (moves ${s.moves})`);
      } else {
        s = await tapTarget(s, s.target_code.indexOf(a.target_code[i]), 16);
        check(still(a, s) && s.plen === 1, `${gpu}: pointer: a second tap on a square with more ways round offers the turns`);
        const t = targets(s, TURN).find((j) => s.target_code[j] !== s.cursor);
        s = await tapTarget(s, t, 12);
        check(still(a, s) && KIND(s.cursor) === TURN, `${gpu}: pointer: a tap on a turn mark turns the ghost`);
        s = await tapTarget(s, s.target_code.indexOf(s.cursor), 30);
        check(moved(a, s, 'turned'), `${gpu}: pointer: a second tap on it lays the turned tile (moves ${s.moves})`);
      }
    }
    return settle(s);
  };
  /* lay the tile any way (after a take-back) */
  const layAny = async (how) => {
    let s = await st();
    const m0 = s.moves;
    for (let n = 0; n < 6 && s.moves === m0; n++) {
      if (how === 'pad') s = await pad('south', 30);
      else s = await ptChoose(targets(s, CELL)[0] ?? targets(s, TURN)[0]);
    }
    return settle(s);
  };
  /* the warden step */
  const warden = async (how, kind, a) => {
    let s = await st();
    if (kind === 'back') {
      const hashBefore = a.before;
      if (how === 'pad') s = await pad('east', 30);
      else s = await ptChoose(targets(s, BACK)[0]);
      check(s.undos === a.undos + 1 && s.state_hash === hashBefore && s.phase === PLACE, `${gpu}: ${how}: taking the tile back returns the state to before it was laid (undos ${s.undos}, phase ${s.phase})`);
      check(s.person_kinds[PK.back] === a.person_kinds[PK.back] + 1, `${gpu}: ${how}: the take-back counts`);
      return layAny(how);
    }
    if (kind === 'warden') {
      const i = targets(s, SEG).find((j) => s.target_code[j] !== s.cursor) ?? targets(s, SEG)[0];
      if (i === undefined) return null;
      if (how === 'pad') {
        s = await padTo(i);
        check(still(a, s) && s.ghosts >= 1, `${gpu}: pad: a hop to a place on the tile shows the ghost warden (ghosts ${s.ghosts})`);
        await shot('warden-ghost');
        s = await pad('south', 40);
      } else {
        s = await tapTarget(s, i, 12);
        check(still(a, s) && s.ghosts >= 1, `${gpu}: pointer: a first tap on a place shows the ghost warden`);
        s = await tapTarget(s, s.target_code.indexOf(a.target_code[i]), 40);
      }
      check(moved(a, s, 'warden'), `${gpu}: ${how}: a warden stands on the tile (moves ${s.moves}, wardens by people ${s.person_kinds[PK.warden]})`);
      return s;
    }
    const i = targets(s, HOME)[0];
    if (how === 'pad') { s = await padTo(i); s = await pad('south', 40); } else s = await ptChoose(i, 40);
    check(moved(a, s, 'home'), `${gpu}: ${how}: "no warden" ends the turn (moves ${s.moves}, keep-homes ${s.person_kinds[PK.home]})`);
    return s;
  };

  try {
    const sw = { set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1' }[control] ?? '';
    await h.command(control === 'nostart' ? 'env WEALDMARK_SEED=5' : `env WEALDMARK_SEATS=p,h,c1 WEALDMARK_SEED=5${sw}`);
    if (control === 'nostart') {
      await h.step(200);
      const s = await st();
      check(s.screen === 1 && !s.players, `CONTROL ${gpu}: with no seats switch the title stays (screen ${s.screen}, players ${s.players}): caught`);
      return null;
    }
    let s = await until(0);
    check(s.phase === PLACE && KIND(s.target_code[0]) === CELL, `${gpu}: the match opens with seat 1 laying a tile (phase ${s.phase})`);
    await shot('1-start');
    /* the how-to card */
    let a = s;
    s = await pad('north');
    check(s.help === 1 && still(a, s), `${gpu}: pad: north opens the how-to card (help ${s.help})`);
    await shot('2-help');
    s = await pad('south');
    check(s.help === 0 && still(a, s), `${gpu}: pad: confirm closes it and plays nothing`);
    /* a tap on bare table picks nothing */
    s = await click(8, 700);
    check(still(a, s) && s.pointer_picks === a.pointer_picks, `${gpu}: a tap off every choice picks nothing (picks ${s.pointer_picks})`);
    /* the tooltip under a resting pointer (bk_tip.h): the second seat's plate is HUD region 72 + 28 + 1 (tips.c) */
    const tip = async () => { const q = await h.state(); return { shown: q['bk.tip_shown'], focus: q['bk.tip_focus'], ptr: q['bk.tip_pointer'] }; };
    const t0 = await tip();
    await call('input', { op: 'pointer', x: Math.round(398 * k), y: Math.round(49 * k) }, h.session);
    await h.step(4);
    const t1 = await tip();
    check(t1.focus === 1024 + 101 && t1.ptr === 1 && t1.shown > t0.shown, `${gpu}: the pointer resting on the second seat's plate shows its tooltip at once (focus ${t1.focus}, by the pointer ${t1.ptr}, frames shown ${t0.shown} to ${t1.shown})`);
    await shot('2-hover');
    await call('input', { op: 'pointer', x: Math.round(8 * k), y: Math.round(700 * k) }, h.session);
    await h.step(4);
    const t2 = await tip();
    check(t2.focus === -1 && t2.ptr === 0, `CONTROL ${gpu}: resting on bare table shows no tooltip (focus ${t2.focus}): caught`);
    s = await st();
    /* each seat's to-do list: lays both ways, take back, warden, no warden */
    const todo = { 0: ['once', 'turned'], 1: ['once', 'turned'] };
    const wtodo = { 0: ['back', 'warden', 'home'], 1: ['back', 'warden', 'home'] };
    let shots = 0;
    for (let turn = 0; turn < 24 && (todo[0].length || todo[1].length || wtodo[0].length || wtodo[1].length); turn++) {
      const seat = turn % 2, how = seat === 0 ? 'pad' : 'pointer';
      s = await until(seat);
      if (s.over) break;
      a = s;
      const kind = todo[seat].find((kd) => cellWith(s, kd === 'turned') !== undefined) ?? 'once';
      let done = kind, after = await lay(seat, how, kind, a);
      if (!after) done = kind === "once" ? "turned" : "once", after = await lay(seat, how, done, a);
      if (!after) { check(false, `${gpu}: seat ${seat + 1} finds no lit square`); break; }
      if (after.person_kinds[PK[done]] > a.person_kinds[PK[done]]) todo[seat] = todo[seat].filter((kd) => kd !== done);
      s = await settle(after);
      if (s.phase !== WARDEN || s.turn !== seat) continue;
      if (shots++ < 2) await shot(`3-warden-step-${seat}`);
      let w = { ...s, before: a.state_hash };
      let wk = wtodo[seat][0] ?? 'home';
      if (wk === 'warden' && targets(s, SEG).length === 0) wk = 'home';
      s = await warden(how, wk, w);
      if (wk === 'back') {
        s = await settle(s);
        w = { ...s };
        const wk2 = targets(s, SEG).length ? 'warden' : 'home';
        s = await warden(how, wk2, w);
        wtodo[seat] = wtodo[seat].filter((x) => x !== 'back' && x !== wk2);
      } else if (s) wtodo[seat] = wtodo[seat].filter((x) => x !== wk);
    }
    for (const seat of [0, 1]) check(!todo[seat].length && !wtodo[seat].length, `${gpu}: seat ${seat + 1} made every kind of move (left: ${[...todo[seat], ...wtodo[seat]].join(', ') || 'none'})`);
    s = await st();
    check(s.cpu_moves >= 2, `${gpu}: the computer played through the pad's actions (computer moves ${s.cpu_moves})`);
    await h.step(120);
    s = await st();
    await shot('4-after');
    check(s.nplaced >= 6 && s.tiles_moving === 0, `${gpu}: the land grew (${s.nplaced} tiles, ${s.tiles_moving} still falling)`);
    check(s['three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['three.missing']})`);
    const hash = s.state_hash, frame = h.frame;
    await h.command('replay');
    try {
      for (let i = 0; i < 60 && !(await st()).replay_done; i++) await h.step(300);
    } catch (e) {
      const ev = await h.events().catch(() => null);
      const last = JSON.stringify(ev).slice(-1500);
      if (control === 'set' && /never landed/.test(last)) {
        check(true, `CONTROL ${gpu}: with set actions left out of the recording the replay cannot play the computer's moves (bk_cpu stops the cart): caught`);
        return null;
      }
      console.log(last);
      throw e;
    }
    s = await st();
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
if (!argv.includes('--no-controls')) for (const control of ['set', 'pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'wealdmark play: all passed');
process.exit(failed ? 1 : 0);
