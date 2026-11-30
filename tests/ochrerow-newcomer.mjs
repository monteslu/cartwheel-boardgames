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
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { driver, offered, finish, effect } from './ochrerow-moves.mjs';

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const NEED = ['gather', 'refine', 'swap', 'free', 'paid', 'claim', 'rest', 'drop'];
const sum = (s, seat) => s.goods.slice(seat * 4, seat * 4 + 4).reduce((x, y) => x + y, 0);

async function play(gpu, OUT) {
  const h = await openCart('ochrerow', { gpu, seed: 1, tag: `${gpu}-newcomer` });
  const d = await driver(h);
  const used = {};
  try {
    await h.command('env OCHREROW_SEATS=p,c0 OCHREROW_SEED=21 OCHREROW_FAST=1');
    await h.step(90);
    let s = await d.st();
    check(s.flow === 0, `${gpu}: the how-to-play card is up first`);
    await d.press('south', 20);
    s = await d.st();
    check(s.flow === 1, `${gpu}: accept closes it and the game starts`);
    let decisions = 0, shot = 0;
    for (let iter = 0; iter < 900; iter++) {
      s = await d.st();
      if (s.over || s.flow === 2) break;
      if (s.seat !== 0) { await h.step(30); continue; } /* the Easy trader's turn */
      const off = offered(s);
      if (!Object.keys(off).length) { await h.step(4); continue; }
      let want;
      if (s.phase === 1) want = 'drop';
      else if (off.claim) want = 'claim';
      else {
        want = ['rest', 'refine', 'swap', 'paid', 'free', 'gather'].find((n) => off[n] && !used[n]);
        if (!used.drop && sum(s, 0) >= 8 && off.gather) want = 'gather';
        if (!want) want = off.refine ? 'refine' : off.swap ? 'swap' : off.rest && s.hands[0] < 2 ? 'rest' : off.gather ? 'gather' : off.free ? 'free' : Object.keys(off)[0];
      }
      const target = want === 'paid' ? off.paid[0] : off[want][0];
      const before = s;
      if (!check(await d.choose('pad', target), `${gpu}: the pad reaches a lit ${want} target (${target})`)) break;
      if (!(await finish(d, 'pad', (ok, m) => check(ok, `${gpu}: ${want}: ${m}`), before.decisions))) break;
      const after = await d.st();
      if (!check(after.decisions > before.decisions && effect(want, before, after, 0), `${gpu}: ${want}: the rules changed as expected (decisions ${before.decisions} to ${after.decisions})`)) break;
      used[want] = (used[want] || 0) + 1;
      decisions++;
      if (decisions % 25 === 0 && shot < 4) await h.shot(join(OUT, `${gpu}-mid-${++shot}.png`));
    }
    for (let i = 0; i < 40 && !(s = await d.st()).finished; i++) await h.step(60);
    await h.shot(join(OUT, `${gpu}-end.png`));
    check(s.finished === 1 && s.winner >= 0 && s.winner < 2, `${gpu}: the game ended with a legal winner (seat ${s.winner}, scores ${s.score.slice(0, 2)})`);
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
    const at = await h.now();
    const tl = [];
    for (let i = 0; i < 60; i++) tl.push({ frame: at + 2 + i * 10, buttons: [['right', 'left', 'up', 'down'][i % 4]], until: at + 5 + i * 10 });
    await h.timeline(tl, at + 620);
    const s = await h.state();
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
