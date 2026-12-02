// Crokinole played through romdev on GL and on WebGPU, every move type through the real UI, with pictures to look at.
//
//   node tests/crokinole-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/crokinole-play]
//
// One run per GPU (a person on pad 1 against a Normal CPU, one round, Spin on, seed 3):
//   - the title (a load of its own, no switch): "How to play" and "Credits" open their pages (the shell's screen 6) and
//     back returns to the title;
//   - the how-to card is up at the start and a mouse click closes it;
//   - the pad, on the person's turns: the d-pad slides the disc along the line, the shoulders turn the aim, up and down
//     set spin, south held charges and east puts the charge down (no shot), south held and let go flicks; north replays
//     the last shot;
//   - the pointer: the mouse drags along the arc to slide the disc, and a finger pulls back from the disc and lets go
//     (a pointer shot); a finger landing beside the board picks nothing up (no shot);
//   - the rest of the round on the pad, then a tap on the result card starts the next match;
//   - `input_replay`: the session so far replayed from its own input recording reaches the same state and input hash.
// Both GPUs must end in the same state hash at the same frame. CONTROLS that must fail: the same replay with
// CW_TEST_POINTER_UNRECORDED=1 (the pointer left out of the recording: the click, the drags and the tap are lost) must
// not match, and with no seats switch the title stays.
// Every action is one romdev request (tests/lib/play.mjs: an input sequence, a gesture included, with its fields read
// in the same call; a wait for the person's turn is one policy call, the rest of the round one policy call).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER && !process.env.CW_SUITE_LOCK_HELD) { /* a pool job (or a suite) already holds its GPU */
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'crokinole-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/crokinole-play');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const PH = { AIM: 0, FLIGHT: 1, RESULT: 2, ROUND: 3, OVER: 4 };

async function titlePages(gpu) {
  const h = await openCart('crokinole', { gpu, seed: 1, tag: `${gpu}-title` });
  const TT = await player(h, { prefixes: ['shell.'] });
  try {
    let t = await TT.idle(40);
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    await h.shot(join(OUT, `${gpu}-0-title.png`));
    t = await TT.taps([[5, 'down'], [20, 'south']], 50);
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    t = await TT.taps([[5, 'east'], [25, 'down'], [40, 'south']], 70);
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    t = await TT.taps([[5, 'east']], 30);
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('crokinole', { gpu, seed: 1, tag: `${gpu}${control ? '-' + control : ''}` });
  const RP = await player(h, { prefixes: ['game.', 'aim.', 'crk.', 'match.', 'board.', 'cw.three', 'shell.'] });
  const st = async () => { await RP.st(); return RP.raw; }; /* the debug fields by their full names */
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  const P = (v) => Math.round(v * RP.k);
  /* a hold 2 frames in, `frames` long, then `after` frames */
  const hold = (button, frames, after = 20) => RP.seq([{ frames: 2 }, { ports: [{ [button]: true }], frames }, { frames: after }]);
  /* a pointer gesture: down at the first point, moved through the rest (a few frames each), up after the last: one sequence */
  const down = (pts, id) => pts.map(([x, y], i) => ({ pointer: { id, x: P(x), y: P(y), left: true, right: false, active: true }, frames: i === 0 ? 3 : 4 }));
  const up = (x, y, id) => ({ pointer: { id, x: P(x), y: P(y), left: false, right: false, active: id === 0 }, frames: 4 });
  const gesture = (pts, id = 0) => { const [x, y] = pts[pts.length - 1]; return RP.seq([...down(pts, id), up(x, y, id)]); };
  /* wait (one policy call, a look every 60 frames) until it is the person's turn to aim, or the round card is up */
  const myTurn = async () => {
    let s = await st();
    if (!mine(s, PH)) { await RP.bot(MY_TURN_SRC, { PH }, 80 * 60); s = RP.raw; }
    if (!mine(s, PH)) throw new Error(`${gpu}: the person's turn never came`);
    return s;
  };
  const seq = (steps) => RP.seq(steps.map(([b, n]) => ({ ports: [b ? { [b]: true } : {}], frames: n })));
  try {
    const sw = control === 'pointer' ? ' CW_TEST_POINTER_UNRECORDED=1' : '';
    await h.command(control === 'nostart' ? 'env CRK_SEED=3' : `env CRK_SEATS=p,c1 CRK_SEED=3 CRK_TARGET=1 CRK_IDLE=0 CRK_SPIN=1${sw}`);
    await RP.idle(60);
    if (control === 'nostart') {
      const t = (await st())['shell.screen'];
      check(t === 1, `CONTROL ${gpu}: with no seats switch the title stays (screen ${t}): caught`);
      return null;
    }
    let s = await st();
    check(s['game.overlay'] === 1 && s['game.spin_on'] === 1, `${gpu}: the how-to card is up at the start, Spin on (overlay ${s['game.overlay']}, spin ${s['game.spin_on']})`);
    await shot('1-howto');
    await RP.idle(30);
    await gesture([[640, 360]]); /* a click on the card */
    s = await st();
    check(s['game.overlay'] === 0 && s['game.shots'] === 0, `${gpu}: a click closes the card without a shot (overlay ${s['game.overlay']}, shots ${s['game.shots']})`);

    /* the pad: slide, aim, spin, charge and put down, then the flick */
    s = await myTurn();
    const pos0 = s['aim.pos'], aim0 = s['aim.aim'];
    await hold('right', 14);
    s = await st();
    check(s['aim.pos'] > pos0 && s['game.slides'] > 0, `${gpu}: the d-pad slides the disc along the line (place ${pos0} -> ${s['aim.pos']})`);
    await hold('r', 20);
    s = await st();
    check(s['aim.aim'] < aim0, `${gpu}: the right shoulder turns the aim (aim ${aim0} -> ${s['aim.aim']})`);
    await hold('l', 10);
    await hold('up', 1);
    await hold('up', 1);
    s = await st();
    check(s['aim.spin'] === 2 && s['game.spins'] === 2, `${gpu}: up sets spin (spin ${s['aim.spin']})`);
    await hold('down', 1);
    s = await st();
    check(s['aim.spin'] === 1, `${gpu}: down takes spin back (spin ${s['aim.spin']})`);
    /* south held, east while it charges: the charge is put down (south frames 2 to 39, east 30 to 32, 60 in all) */
    await RP.seq([{ frames: 2 }, { ports: [{ south: true }], frames: 28 }, { ports: [{ south: true, east: true }], frames: 3 }, { ports: [{ south: true }], frames: 7 }, { frames: 20 }]);
    s = await st();
    check(s['game.cancels'] === 1 && s['game.shots'] === 0 && s['aim.charging'] === 0, `${gpu}: east puts the charge down, no shot (cancels ${s['game.cancels']}, shots ${s['game.shots']})`);
    await seq([[null, 2], ['south', 64]]); /* the last frame still holds south: the charge is on screen */
    s = await st();
    check(s['aim.charging'] === 1 && s['aim.meter'] > 40, `${gpu}: south held charges the meter (meter ${s['aim.meter']})`);
    await shot('2-charge');
    await seq([[null, 10]]);
    s = await st();
    check(s['game.pad_shots'] === 1, `${gpu}: letting go flicks (pad shots ${s['game.pad_shots']})`);
    await RP.idle(40);
    await shot('3-flight');

    /* north: the last shot again */
    s = await myTurn();
    const rep0 = s['game.replays'];
    await hold('north', 3, 30);
    s = await st();
    check(s['game.replays'] === rep0 + 1 && s['game.phase'] === PH.FLIGHT, `${gpu}: north replays the last shot (replays ${s['game.replays']}, phase ${s['game.phase']})`);
    await shot('4-replay');
    s = await myTurn();

    /* the pointer: the mouse slides along the arc, a finger beside the board does nothing, a finger pulls and lets go */
    const dx = s['aim.disc_wx'], dy = s['aim.disc_wy'], posA = s['aim.pos'];
    await gesture([[dx + 160, dy - 10], [dx + 120, dy - 6], [dx + 60, dy - 2], [dx + 60, dy - 2]]);
    s = await st();
    check(s['aim.pos'] !== posA, `${gpu}: the mouse drags the disc along the arc (place ${posA} -> ${s['aim.pos']})`);
    const ps0 = s['game.pointer_shots'], sh0 = s['game.shots'];
    await gesture([[60, 700], [70, 704], [90, 710]], 2);
    s = await st();
    check(s['game.pointer_shots'] === ps0 && s['game.shots'] === sh0, `${gpu}: a finger beside the board makes no shot (shots ${s['game.shots']})`);
    const ex = s['aim.disc_wx'], ey = s['aim.disc_wy'];
    {
      /* the pull, held at its end for a picture of the charge it shows */
      const pts = [[ex, ey], [ex + 6, ey + 20], [ex + 12, ey + 45], [ex + 16, ey + 60]];
      await RP.seq(down(pts, 1));
      s = await st();
      check(s['aim.charging'] === 1 && s['aim.meter'] > 0, `${gpu}: a finger pulling back from the disc charges (meter ${s['aim.meter']})`);
      await shot('5-pull');
      await RP.seq([up(ex + 16, ey + 60, 1)]);
    }
    s = await st();
    check(s['game.pointer_shots'] === ps0 + 1, `${gpu}: letting go flicks by touch (pointer shots ${s['game.pointer_shots']})`);

    /* the rest of the round on the pad (firm shots straight in), then a tap on the card */
    await RP.bot(REST_SRC, { PH }, 30 * (80 * 60 + 150)); /* one policy call */
    s = await myTurn();
    check(s['game.phase'] === PH.OVER && s['match.finished'] === 1, `${gpu}: the round is played out and the match won (phase ${s['game.phase']}, finished ${s['match.finished']}, score ${s['match.score']})`);
    await RP.idle(100);
    await shot('6-result');
    const m0 = s['game.matches'];
    await gesture([[640, 400]], 1);
    s = await st();
    check(s['game.matches'] === m0 + 1 && s['game.phase'] === PH.AIM, `${gpu}: a tap on the result card starts the next match (matches ${s['game.matches']})`);
    check(s['cw.three.missing'] === 0, `${gpu}: every draw state has its program (missing ${s['cw.three.missing']})`);

    /* the replay of the whole session */
    const hash = s['game.hash'], frame = s['cw.frame'];
    await h.command('input_replay');
    s = await RP.look().then(() => RP.raw);
    if (!s['crk.replay_done']) { await RP.until('crk.replay_done', 1, 40 * 300); s = RP.raw; }
    if (control) check(s['crk.replay_done'] === 1 && !(s['crk.replay_match'] && s['crk.replay_hash_match']), `${gpu} CONTROL: with the pointer left out of the recording the replay differs (state ${s['crk.replay_match']}, input ${s['crk.replay_hash_match']}): caught`);
    else check(s['crk.replay_done'] === 1 && s['crk.replay_match'] === 1 && s['crk.replay_hash_match'] === 1, `${gpu}: the replay reaches the same state and input hash (done ${s['crk.replay_done']}, state ${s['crk.replay_match']}, input ${s['crk.replay_hash_match']})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

/* the person's turn to aim, or the round card up (f: the debug fields by their full names) */
const mine = (f, PH) => f['game.phase'] === PH.ROUND || f['game.phase'] === PH.OVER || (f['game.phase'] === PH.AIM && f['game.turn'] === 0 && !f['aim.cpu'] && !f['game.overlay']);
/* the waits (tests/lib/play.mjs P.bot): a look every 60 frames until the person's turn; the rest of the round: firm
 * flicks straight in (south held 110 frames 2 in, then 34 frames) on each of the person's turns */
const MY_TURN_SRC = `const mine = ${mine};
function* untilMine(f) { for (let i = 0; i < 80 && !mine(f, A.PH); i++) f = yield { steps: [{ frames: 60 }] }; return f; }
function* main(A0, f, R) { yield* untilMine(f); }`;
const REST_SRC = `const mine = ${mine};
function* untilMine(f) { for (let i = 0; i < 80 && !mine(f, A.PH); i++) f = yield { steps: [{ frames: 60 }] }; return f; }
function* main(A0, f, R) {
  for (let i = 0; i < 30; i++) {
    f = yield* untilMine(f);
    if (!mine(f, A.PH)) return;
    if (f['game.phase'] === A.PH.ROUND || f['game.phase'] === A.PH.OVER) break;
    f = yield { steps: [{ frames: 2 }, { ports: [{ south: true }], frames: 110 }, { frames: 34 }] };
  }
}`;

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); console.log(`${gpu}: ends in state ${runs[gpu].hash} at frame ${runs[gpu].frame}`); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['pointer', 'nostart']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'crokinole play: all passed');
process.exit(failed ? 1 : 0);
