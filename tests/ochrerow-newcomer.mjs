// Ochre Row: a newcomer plays a whole game with a pad alone, from what the screen offers, on romdev (GL and WebGPU).
//
//   node tests/ochrerow-newcomer.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/ochrerow-newcomer]
//
// The bot is seat 0 (a person on pad 0) against an Easy trader. It closes the how-to-play card with accept, then at
// each decision reads only what the table offers the person to move (or.active: the lit targets, or.kind: what
// choosing each starts, or.active_xy: where they are on screen), walks the cursor there with the d-pad and accepts;
// refines, swaps and paid takes are finished through the targets the table lights next (tests/ochrerow-moves.mjs,
// finish). Its plan is a beginner's: claim a commission whenever one is lit, try every kind of move at least once
// (filling the chest past ten once, to see a put-back), otherwise refine or swap, rest when the hand is spent, gather,
// or take the free trade card.
// Pass: the match ends (or.finished 1) with a legal winner, the person made moves of every kind (gather, refine, swap,
// the free take, a paid take, claim, rest, put back), every move changed the rules as its kind says, and nothing got
// stuck. CONTROL that must fail: a pad that only moves the cursor and never accepts finishes no decision.
// The newcomer plays inside romdev (tests/lib/bot.mjs: input({op:'policy'}), the bot in ochrerow-moves.mjs): a game is
// one request, not one or two a look; the control is one input sequence.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { runBot } from './lib/bot.mjs';
import { looker, planSteps } from './lib/seqlook.mjs';
import { BOT_SRC, orFields } from './ochrerow-moves.mjs';

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const NEED = ['gather', 'refine', 'swap', 'free', 'paid', 'claim', 'rest', 'drop'];

async function play(gpu, OUT) {
  const h = await openCart('ochrerow', { gpu, seed: 1, tag: `${gpu}-newcomer` });
  try {
    await h.command('env OCHREROW_SEATS=p,c0 OCHREROW_SEED=21 OCHREROW_FAST=1');
    const fields = await orFields(h);
    /* the whole game, one request: the card, then a choice at each look, the end waited for */
    const r = await runBot(h, { src: BOT_SRC, args: { bot: 'newcomer', gpu }, fields, maxFrames: 600000, shotDir: OUT });
    const R = r.result, used = R.used || {}, decisions = R.decisions;
    check(R.flow0 === 0, `${gpu}: the how-to-play card is up first`);
    check(R.flow1 === 1, `${gpu}: accept closes it and the game starts`);
    for (const [ok, msg] of R.checks || []) check(ok, msg);
    const s = {};
    for (const [key, v] of Object.entries(r.fields)) if (key.startsWith('or.')) s[key.slice(3)] = v;
    await h.shot(join(OUT, `${gpu}-end.png`));
    check(s.finished === 1 && s.winner >= 0 && s.winner < 2, `${gpu}: the game ended with a legal winner (seat ${s.winner}, scores ${s.score.slice(0, 2)}; the pad reached ${R.reached} targets)`);
    const missing = NEED.filter((n) => !used[n]);
    check(missing.length === 0, `${gpu}: the newcomer used every kind of move${missing.length ? ` (missing ${missing.join(', ')})` : ''}: ${NEED.map((n) => `${n} ${used[n] || 0}`).join(', ')}`);
    check(s.pad_kinds.slice(1, 8).reduce((a, b) => a + b, 0) === decisions && s.pointer_kinds.every((x) => x === 0), `${gpu}: every person move came from the pad (${decisions})`);
  } finally {
    await h.close();
  }
}

/* the control: a pad that walks the cursor about and never accepts */
async function control(gpu) {
  const h = await openCart('ochrerow', { gpu, seed: 1, tag: `${gpu}-newcomer-control` });
  try {
    await h.command('env OCHREROW_SEATS=p,c0 OCHREROW_SEED=21 OCHREROW_FAST=1');
    await h.step(90);
    const s = await looker(h, ['or.decisions', 'or.finished']).run(planSteps(Array.from({ length: 60 }, (_, i) => [2 + i * 10, ['right', 'left', 'up', 'down'][i % 4]]), 620));
    check(s['or.decisions'] === 0 && s['or.finished'] === 0, `CONTROL ${gpu}: a pad that never accepts finishes no decision (${s['or.decisions']}): caught`);
  } finally {
    await h.close();
  }
}

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'ochrerow-newcomer', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const oi = argv.indexOf('--out');
const OUT = resolve(ROOT, oi >= 0 ? argv[oi + 1] : 'out/ochrerow-newcomer');
mkdirSync(OUT, { recursive: true });
for (const gpu of gpusArg(process.argv)) await play(gpu, OUT);
await control(gpusArg(process.argv)[0]);
console.log(failed ? `${failed} failed` : 'ochrerow newcomer: all passed');
process.exit(failed ? 1 : 0);
