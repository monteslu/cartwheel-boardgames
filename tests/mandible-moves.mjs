// Mandible: every kind of move through the real input, on the pad AND the pointer, in the cart through romdev.
//
//   node tests/mandible-moves.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/mandible-moves]
//
// The kinds: place a piece from the hand, step a piece on the table, climb onto a stack, and pass (only when
// nothing else is legal). Seats: people on pads 1 and 2. The debug command `setup` puts a test position on the
// table with Ivory to choose ("moves": a Ram beside Ivory's Empress, which may slide or climb onto her, and a hand
// to place from; "pass": Ivory's one Ram ringed by Ebony's pieces, its Empress still in hand). For each kind and
// each input the test sets the position up and enters the move:
//   - the pad: the shoulder steps the cursor through the lit picks (one press a call, as a player looks), choose
//     takes the piece, the same for the lit space;
//   - the pointer: a tap on the piece, a tap on the space.
// After each move the count of that kind (game.person_kinds) must have gone up by one and no other.
// CONTROL that must fail: a pad step checked as a climb; the climb count does not move, so the check must report it.
// In ranges: the pad's walk to a pick (a press and a look each) is one policy bot inside romdev (tests/lib/bot.mjs), a tap
// one input sequence with its look, a wait one step with its look (tests/lib/look.mjs).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { looker } from './lib/look.mjs';
import { PAD_SRC, runBot } from './lib/bot.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'mandible-moves', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/mandible-moves');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };

const PLACE = 0, STEP = 1, CLIMB = 2, PASS = 3;
const KINDS = ['place from the hand', 'step on the table', 'climb onto a stack', 'pass'];
const drove = (before, after, k) => after.every((v, i) => v === before[i] + (i === k ? 1 : 0));

/* the pad: the shoulder steps the cursor through the lit picks until it is on A.i (a look after each press), then choose */
const PAD_PICK = `${PAD_SRC}
function* main(A, f, R) {
  let F = f;
  for (let n = 0; n < 40 && F['game.cursor'] !== A.i; n++) F = yield { steps: pressSteps('r', 12) };
  R.ok = F['game.cursor'] === A.i;
  if (R.ok) yield { steps: pressSteps('south', 20) };
}`;

async function run(gpu) {
  const h = await openCart('mandible', { gpu, seed: 1, tag: `${gpu}-moves` });
  let d;
  const g = () => d.s;
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const pick = async (how, i) => {
    if (how === 'pad') {
      const r = await runBot(h, { src: PAD_PICK, args: { i }, fields: d.names, maxFrames: 41 * 20 });
      d.F = r.fields;
      return !!r.result.ok;
    }
    const px = g().pick_px;
    await d.tap(Math.round(px[2 * i] * k), Math.round(px[2 * i + 1] * k), 20);
    return true;
  };
  // the first pick whose code passes `want`
  const find = (s, want) => s.pick_code.findIndex((c, i) => i < s.picks && c >= 0 && want(c));
  try {
    await h.command('env MANDIBLE_SEATS=p:p MANDIBLE_SEED=7');
    d = await looker(h, ['game.'], { strip: 'game.' });
    let s = await d.step(60);
    check(s.phase === 1 && s.turn === 0, `${gpu}: a match of two people is in play, Ivory to move (phase ${s.phase}, turn ${s.turn})`);
    const enter = async (how, kind) => {
      await h.command(`setup ${kind === PASS ? 'pass' : 'moves'}`);
      s = await d.step(10);
      const before = [...s.person_kinds];
      const src = find(s, kind === PASS ? (c) => c === 200 : kind === PLACE ? (c) => c >= 100 && c < 200 : (c) => c < 100);
      if (src < 0 || !(await pick(how, src))) return { ok: false, before, after: before, why: `no lit piece for it (${s.pick_code.slice(0, s.picks)})` };
      if (kind !== PASS) {
        s = g();
        const dst = find(s, (c) => c === 1000 + kind);
        if (s.phase !== 2 || dst < 0 || !(await pick(how, dst))) return { ok: false, before, after: before, why: `no lit space for it (phase ${s.phase}, ${s.pick_code.slice(0, s.picks)})` };
      }
      s = await d.step(40);
      return { ok: drove(before, s.person_kinds, kind), before, after: s.person_kinds, why: '' };
    };
    for (const how of ['pad', 'pointer'])
      for (const kind of [PLACE, STEP, CLIMB, PASS]) {
        const r = await enter(how, kind);
        check(r.ok, `${gpu} ${how}: ${KINDS[kind]} (kinds ${r.before} -> ${r.after}) ${r.why}`);
        if (kind === CLIMB) await h.shot(join(OUT, `${gpu}-${how}-climb.png`));
      }
    /* the tooltip: the pointer resting on the Ebony panel (the setup positions close the how-to card) */
    await tipHover(h, check, `${gpu}: the Ebony panel`, 0.84, 0.09);
    /* the control: a step, checked as a climb */
    const r = await enter('pad', STEP);
    check(r.ok, `${gpu}: the control's move was a step (kinds ${r.before} -> ${r.after})`);
    check(!drove(r.before, r.after, CLIMB), `${gpu} CONTROL: a step checked as a climb is reported: caught`);
  } finally {
    await h.close();
  }
}

for (const gpu of gpusArg(process.argv)) await run(gpu);
console.log(failed ? `${failed} failed` : 'mandible moves: all passed');
process.exit(failed ? 1 : 0);
