// Cupola: every kind of decision through the real input, on the pad AND the pointer, in the cart through romdev.
//
//   node tests/cupola-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/cupola-moves]
//
// The kinds: set a builder out, step, step onto a rival (Tide), build, cap with a cupola on a low level (Reef: the
// Level or Cupola stones), skip a gift's extra (Gull's second step), and build first (Rigger). Seats: people on pads
// 1 and 2, gifts off. The debug command `setup` puts a test position on the terrace with Coral to choose. For each
// kind and each input the test sets the position up and enters the decision through what is lit:
//   - the pad: the shoulder steps the cursor through the lit choices (a look after each press, as a player looks), confirm
//     takes the one wanted;
//   - the pointer: a tap on the choice, and a tap again to take it.
// After each decision the count of that kind for that input (cu.pad_kinds / cu.pointer_kinds) must have gone up by
// one and no other, and the rules state must have changed the way the kind says (a builder moved, a level rose, a
// cupola stands).
// CONTROL that must fail: a step checked as a build; the build count does not move, so the check must report it.
// Every action is one romdev request (tests/lib/play.mjs): a tap is one input sequence with its fields read in the same
// call, and the pad's shoulder presses to a choice and its confirm are one policy call.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { player } from './lib/play.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'cupola-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/cupola-moves');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

const PLACE = 0, STEP = 1, ONTO = 2, BUILD = 3, CUPOLA = 4, SKIP = 5, FIRST = 6;
const PICK = 100, OPEN_FIRST = 101, ASK = 102, DOME = 4;
const NAMES = ['set a builder out', 'step', 'step onto a rival', 'build', 'cupola on a low level', 'skip a second step', 'build first'];

async function run(gpu) {
  const h = await openCart('cupola', { gpu, seed: 1, tag: `${gpu}-moves` });
  const P = await player(h, { prefixes: ['cu.'] });
  const g = () => P.st();
  const press = (button, frames = 12) => P.press(button, frames, { lead: 2 });
  const tapAt = async (i, frames) => { const px = (await g()).target_px; return P.click(px[2 * i], px[2 * i + 1], frames); };
  /* take target i through the pad (one policy call: TAKE_SRC) or the pointer */
  const take = async (how, i) => {
    if (how === 'pad') return (await P.bot(TAKE_SRC, { i }, 40 * 12 + 24)).R.ok;
    const s = await g();
    if (s.cursor !== i) await tapAt(i, 12);
    await tapAt(i, 24);
    return true;
  };
  const find = (s, want) => s.target_kind.findIndex((c) => c === want);
  const counts = (s, how) => (how === 'pad' ? s.pad_kinds : s.pointer_kinds);
  try {
    await h.command('env CUPOLA_SEATS=p:p CUPOLA_SEED=7 CUPOLA_GIFTS=0');
    let s = await P.idle(60);
    if (s.help) s = await press('south', 20);
    check(s.phase === 1 && s.seat === 0 && s.help === 0, `${gpu}: a match of two people is in play, Coral to set out (phase ${s.phase}, seat ${s.seat})`);
    /* each kind: the position, the decisions before it (kinds or picks), the one checked, what must change */
    const plan = {
      [PLACE]: { pos: 'place', steps: [PLACE] },
      [STEP]: { pos: 'plain', steps: [PICK, STEP] },
      [ONTO]: { pos: 'tide', steps: [PICK, ONTO], pick: (s) => s.target_kind.findIndex((c, i) => c === PICK && i === 11) },
      [BUILD]: { pos: 'plain', steps: [PICK, STEP, BUILD] },
      [CUPOLA]: { pos: 'reef', steps: [PICK, STEP, ASK, CUPOLA] },
      [SKIP]: { pos: 'gull', steps: [PICK, STEP, SKIP] },
      [FIRST]: { pos: 'rigger', steps: [PICK, OPEN_FIRST, FIRST] },
    };
    const enter = async (how, kind) => {
      const p = plan[kind];
      await h.command(`setup ${p.pos}`);
      s = await P.idle(10);
      let before = [...counts(s, how)], hBefore = [...s.heights], ply0 = s.ply;
      for (const want of p.steps) {
        s = await g();
        const i = p.pick && want === PICK ? p.pick(s) : find(s, want);
        if (i < 0 || !(await take(how, i))) return { ok: false, why: `nothing lit for ${want} (kinds ${s.target_kind})`, before, after: before };
        if (want === kind) break;
        if (want !== PICK && want !== OPEN_FIRST && want !== ASK) before = [...counts(await g(), how)], hBefore = [...(await g()).heights], ply0 = (await g()).ply;
      }
      s = await P.idle(30);
      const after = counts(s, how);
      const one = after.every((v, i) => v === before[i] + (i === kind ? 1 : 0));
      const rose = s.heights.reduce((a, b) => a + b, 0) - hBefore.reduce((a, b) => a + b, 0);
      const changed = kind === BUILD || kind === FIRST ? rose >= 1 : kind === CUPOLA ? s.heights.some((v, i) => v === DOME && hBefore[i] !== DOME) : s.ply > ply0;
      return { ok: one && changed, why: one ? (changed ? '' : 'the rules state did not change') : '', before, after, s };
    };
    for (const how of ['pad', 'pointer'])
      for (const kind of [PLACE, STEP, ONTO, BUILD, CUPOLA, SKIP, FIRST]) {
        const r = await enter(how, kind);
        check(r.ok, `${gpu} ${how}: ${NAMES[kind]} (kinds ${r.before} -> ${r.after}) ${r.why}`);
        if (kind === CUPOLA || kind === FIRST) await h.shot(join(OUT, `${gpu}-${how}-${kind === CUPOLA ? 'cupola' : 'first'}.png`));
      }
    /* the control: a step, checked as a build */
    const r = await enter('pad', STEP);
    check(r.ok, `${gpu}: the control's decision was a step (kinds ${r.before} -> ${r.after})`);
    check(!r.after.every((v, i) => v === r.before[i] + (i === BUILD ? 1 : 0)), `${gpu} CONTROL: a step checked as a build is reported: caught`);
  } finally {
    await h.close();
  }
}

/* the pad: the shoulder steps the cursor through the lit choices (2 frames in, 12 in all), confirm takes the one wanted */
const TAKE_SRC = `
const press = (b, frames) => [{ frames: 2 }, { ports: [{ [b]: true }], frames: 3 }, { frames: frames - 5 }];
function* main(A0, f, R) {
  let s = MAP(f);
  for (let n = 0; n < 40 && s.cursor !== A.i; n++) s = MAP(yield { steps: press('r', 12) });
  if (s.cursor !== A.i) { R.ok = false; return; }
  yield { steps: press('south', 24) };
  R.ok = true;
}`;

for (const gpu of gpusArg(process.argv)) await run(gpu);
console.log(failed ? `${failed} failed` : 'cupola moves: all passed');
process.exit(failed ? 1 : 0);
