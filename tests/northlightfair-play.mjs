// Northlight Fair played through romdev on GL and on WebGPU, as people play it, with pictures to look at.
//
//   node tests/northlightfair-play.mjs [--gpu gl|webgpu|gl,webgpu] [--out out/northlightfair]
//
// Per GPU:
//   - the title (a load with no seats switch): How to play and Credits open their pages and back returns to the title;
//   - a match of two hot seats and an Easy computer trader (seed 3): the how-to card is up at the start and confirm
//     closes it; then every kind of move a person makes (draw a good, ring the bell, bid a stone, pass) is played with
//     the PAD and with the POINTER, and after each the rules state shows it: a draw puts a good on the row or a light
//     on the sky board (or ends the season), a ring opens a sale called by that seat, a bid makes that seat the best
//     bid (or wins the row), a pass marks the seat passed (or closes the sale);
//   - the screen while a person chooses: only legal targets are lit (the computer's turns light none), the ghost shows
//     with the cursor on the bag, the lot panel opens while a person bids, the row's worth on every mat is the rules'
//     worth, and every ledger shows what the rules hold;
//   - `replay`: the match so far again from its own recording reaches the same state and input hash.
// GL and WebGPU end in the same state at the same frame. CONTROLS that must fail: the table never offering a bid
// (NF_TEST_HIDE=bid: no bid is ever played, by either input); the replay with the computer's presses left out of the
// recording (CW_TEST_SET_UNRECORDED=1) and with the pointer left out (CW_TEST_POINTER_UNRECORDED=1) differs; a ledger
// that never follows the rules (NF_TEST_STALE_LEDGER=1) is caught.
// The moves run inside romdev as a bot (tests/lib/bot.mjs: input({op:'policy'}), one request a stretch); the policy op
// takes pads only, so the run stops for each pointer play, plays it here (one input sequence a tap, its look in the same
// call) and goes on (runLegs). The other presses, hovers and waits are one request each (tests/lib/look.mjs).
// Pictures: <out>/<gpu>-<step>.png. Takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one (the pool).
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, gpusArg, ROOT } from './lib/romdev.mjs';
import { KIND, FLOW, NF_SRC, fieldsOf } from './lib/northlightfair.mjs';
import { runLegs } from './lib/bot.mjs';
import { looker } from './lib/look.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'northlightfair-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const outIdx = argv.indexOf('--out');
const OUT = resolve(ROOT, outIdx >= 0 ? argv[outIdx + 1] : 'out/northlightfair');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const caught = (bad, msg) => check(bad, `CONTROL ${msg}: caught`);

async function titlePages(gpu) {
  const h = await openCart('northlightfair', { gpu, seed: 1, tag: `${gpu}-title` });
  const d = await looker(h, ['shell.'], { strip: 'shell.' });
  const sh = () => d.s;
  try {
    let t = await d.step(40);
    check(t.screen === 1, `${gpu}: the title shows with no seats switch (screen ${t.screen})`);
    await d.plan([[5, 'down'], [20, 'south']], 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    await d.plan([[5, 'east'], [25, 'down'], [40, 'south']], 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    await d.plan([[5, 'east']], 30);
    t = await sh();
    check(t.screen === 1, `${gpu}: back returns to the title (screen ${t.screen})`);
  } finally {
    await h.close();
  }
}

/* did the move land as its kind says? (a = before, b = after, seat = who moved) */
function landed(kind, a, b, seat) {
  if (b.moves <= a.moves && b.season === a.season && b.finished === a.finished) return false;
  if (kind === 0) return b.track_n === a.track_n + 1 || b.lights === a.lights + 1 || b.season !== a.season || b.finished > a.finished;
  if (kind === 1) return b.phase === PHASE.BID && b.caller === seat;
  if (kind === 2) return (b.phase === PHASE.BID && b.high_seat === seat && b.high > a.high) || b.sales === a.sales + 1 || b.season !== a.season;
  if (kind === 3) return (b.phase === PHASE.BID && b.bid[seat] === 255) || b.phase !== PHASE.BID || b.season !== a.season;
  return false;
}

const CORNER = [1279, 719]; /* a corner of the screen with nothing on it (canvas px, 1280 wide) */

/* THE MOVES, as a bot: at each person's look a kind still lacking an input (the rarest first), by that input; its state
 * in R (JSON) so a run that stops for a pointer play (A.policy) goes on from R; A.once plays R.pending here */
function* movesMain(A0, f0, R) {
  F = f0;
  const done = R.done_;
  const need = () => KIND.flatMap((_, k) => ['pad', 'pointer'].filter((i) => done[i][k] === 0).map((i) => [k, i]));
  function* move(p) {
    const { kind, input, t, seat } = p;
    const before = fl();
    const after = input === 'pad' ? yield* padTo(before, t) : yield* pointTo(before, t);
    if (!after) { R.bad.push(`${KIND[kind]} by ${input}: the cursor never reached target ${t}`); return; }
    /* the match counted a move of that kind from that input; when nothing else moved since, the rules show it too */
    const by = input === 'pad' ? 'by_pad' : 'by_pointer';
    const counted = after[by][kind] === before[by][kind] + 1;
    if (counted && (after.moves !== before.moves + 1 || landed(kind, before, after, seat))) done[input][kind]++;
    else R.bad.push(`${KIND[kind]} by ${input} on target ${t}: the rules did not show it (moves ${before.moves} to ${after.moves}, phase ${after.phase})`);
  }
  if (A.once) { const p = R.pending; R.pending = null; yield* move(p); return; }
  const control = A.control;
  for (; R.guard < 240 && need().length; R.guard++) {
    let f = yield* waitPerson();
    if (f.flow === FLOW.RESULTS) break;
    if (f.flow === FLOW.SEASON) { yield* act([{ frames: 70 }]); yield* press('south', 20); continue; }
    if (f.flow !== FLOW.PLAY) { yield* act([{ frames: 30 }]); continue; }
    R.looks++;
    const on = lit(f);
    /* only legal targets lit: in a sale the bidder's own stones above the best bid and Pass; else the bag and the bell */
    const okLit = on.every((t) => (f.phase === PHASE.BID ? (t === TG.PASS || (t >= TG.STONE0 && Math.floor((t - TG.STONE0) / 4) === f.bidder)) : t === TG.BAG || t === TG.BELL));
    if (!okLit || on.length === 0) R.wrongLight++;
    for (let p = 0; p < f.players; p++) if (f.track_n > 0 && f.worth_shown[p] !== f.worth[p]) R.worthWrong++;
    if (f.ledger_mismatch) R.ledgerWrong++;
    if ((control === 'stale' || control === 'hide') && R.looks > 24) break;
    if ((control === 'set' || control === 'pointer') && R.looks > 16) break;
    const seat = f.turn;
    /* a kind still lacking an input, offered now (the rarest first) */
    const offered = new Map();
    for (const t of on) { const k = kindOfTarget(t, f.phase); if (k >= 0 && !offered.has(k)) offered.set(k, t); }
    let pick = need().find(([k]) => offered.has(k));
    if (!pick) pick = [offered.has(0) ? 0 : offered.has(3) ? 3 : [...offered.keys()][0], 'pad'];
    if (pick[0] === undefined) { R.bad.push(`nothing offered to seat ${f.turn} in phase ${f.phase}`); break; }
    /* a sale is worth having: ring once the row holds two goods */
    if (f.phase === PHASE.ACT && f.track_n >= 2 && offered.has(1) && (done.pad[1] === 0 || done.pointer[1] === 0)) pick = [1, done.pad[1] === 0 ? 'pad' : 'pointer'];
    const [kind, input] = pick;
    let t = offered.get(kind);
    if (kind === 2) { /* the lowest stone that bids */
      const mine = on.filter((x) => x >= TG.STONE0);
      t = mine[0];
    }
    if (t === TG.BAG && !R.ghostSeen) {
      const g0 = f.ghost_shown;
      const g = yield* padTo(f, TG.BAG, { confirm: false });
      if (g) { const g2 = yield* act([{ frames: 4 }]); R.ghostSeen = g2.ghost_shown > g0; f = g2; }
      if (R.ghostSeen && R.shotsTaken++ < 1 && !control) yield { shot: A.gpu + '-2-ghost' };
    }
    if (f.phase === PHASE.BID && !R.lotSeen) { R.lotSeen = fl().lot_panel > 0; if (R.lotSeen && !control) yield { shot: A.gpu + '-3-bidding' }; }
    if (input === 'pointer' && A.policy) { R.pending = { kind, input, t, seat }; R.guard++; return; }
    yield* move({ kind, input, t, seat });
  }
  R.done = true;
}
const BOT_SRC = [NF_SRC, `const landed = ${landed};`, movesMain.toString().replace('function* movesMain', 'function* main')].join('\n');

async function play(gpu, { control = '' } = {}) {
  const h = await openCart('northlightfair', { gpu, seed: 1, tag: `${gpu}${control ? `-${control}` : ''}` });
  const chk = (ok, msg) => (control ? ok : check(ok, msg));
  const shot = async (name) => { if (!control) await h.shot(join(OUT, `${gpu}-${name}.png`)); };
  try {
    const sw = { hide: ' NF_TEST_HIDE=bid', set: ' CW_TEST_SET_UNRECORDED=1', pointer: ' CW_TEST_POINTER_UNRECORDED=1', stale: ' NF_TEST_STALE_LEDGER=1' }[control] ?? '';
    const seats = control === 'hide' ? 'h,h' : 'h,h,c0';
    await h.command(`env NF_SEATS=${seats} NF_SEED=3 NF_FAST=1${sw}`);
    const d = await looker(h, ['nf.', 'bk.', 'shell.', 'cw.three.missing'], { map: fieldsOf });
    let f = await d.step(60);
    if (!control) chk(f.flow === FLOW.HOWTO, `${gpu}: the how-to card is up at the start (flow ${f.flow})`);
    await shot('1-how-to-play');
    f = await d.press('south', 28, 2);
    if (!control) chk(f.flow === FLOW.PLAY && f.moves === 0, `${gpu}: confirm closes the card without a move (flow ${f.flow}, moves ${f.moves})`);
    const k = (h.loaded.fbWidth || 1280) / 1280;
    if (!control) {
      /* the tooltip follows the pointer at rest: on an empty corner nothing (the control: the pad cursor's box would show if
       * the pointer were ignored), on the target the cursor is not on (the bag or the bell) its words, at once */
      const rest = (x, y) => d.hover(Math.round(x * k), Math.round(y * k), 6);
      await rest(CORNER[0], CORNER[1]);
      const tf = () => { const x = d.F; return [x['bk.tip_focus'], x['bk.tip_pointer'], x['bk.tip_shown']]; };
      const g = d.s;
      const [f0] = tf();
      chk(f0 === -1, `CONTROL ${gpu}: the pointer resting on an empty corner shows no tooltip (focus ${f0}): caught`);
      const t = g.cursor === 0 ? 1 : 0 /* the bag, else the bell */, [, , shown0] = tf();
      await rest(g.target_px[2 * t], g.target_px[2 * t + 1]);
      const [f1, p1, shown1] = tf();
      chk(f1 >= 0 && p1 === 1 && shown1 > shown0, `${gpu}: the pointer resting on target ${t} shows its tooltip (focus ${f1}, by the pointer ${p1}, shown frames ${shown0} to ${shown1})`);
      await rest(CORNER[0], CORNER[1]);
    }
    const R0 = { done_: { pad: [0, 0, 0, 0], pointer: [0, 0, 0, 0] }, guard: 0, looks: 0, wrongLight: 0, worthWrong: 0, ledgerWrong: 0, ghostSeen: false, lotSeen: false, shotsTaken: 0, bad: [], pending: null };
    const { R, fields: last } = await runLegs(h, { src: BOT_SRC, args: { gpu, control, k }, fields: d.names, R: R0, shotDir: control ? null : OUT });
    const done = R.done_, { wrongLight, looks, worthWrong, ledgerWrong, ghostSeen, lotSeen, bad } = R;
    d.F = last;
    f = d.s;
    if (control === 'hide') { caught(done.pad[2] === 0 && done.pointer[2] === 0, `${gpu}: a table that never offers a bid: no bid played (pad ${done.pad[2]}, pointer ${done.pointer[2]})`); return null; }
    if (control === 'stale') { caught(ledgerWrong > 0, `${gpu}: a ledger that never follows the rules disagrees on ${ledgerWrong} looks`); return null; }
    if (!control) {
      for (let k = 0; k < 4; k++) chk(done.pad[k] > 0 && done.pointer[k] > 0, `${gpu}: ${KIND[k]} played with the pad (${done.pad[k]}) and the pointer (${done.pointer[k]}), each shown by the rules`);
      chk(bad.length === 0, `${gpu}: every move landed as its kind says${bad.length ? `: ${bad.slice(0, 3).join('; ')}` : ''}`);
      chk(f.by_pad.reduce((a, b) => a + b, 0) > 0 && f.by_pointer.reduce((a, b) => a + b, 0) > 0 && f.by_cpu.reduce((a, b) => a + b, 0) > 0,
        `${gpu}: the match counted pad, pointer and computer moves (pad ${f.by_pad}, pointer ${f.by_pointer}, computer ${f.by_cpu})`);
      chk(wrongLight === 0 && looks > 8, `${gpu}: on every look (${looks}) only the legal targets were lit (${wrongLight} wrong)`);
      chk(worthWrong === 0, `${gpu}: every mat's row worth was the rules' worth (${worthWrong} wrong)`);
      chk(ledgerWrong === 0, `${gpu}: every ledger showed what the rules hold (${ledgerWrong} wrong looks)`);
      chk(ghostSeen, `${gpu}: the ghost tile shows with the cursor on the bag`);
      chk(lotSeen, `${gpu}: the lot panel opens while a person bids`);
      chk(f.missing === 0, `${gpu}: every draw state has its program (missing ${f.missing})`);
    }
    await shot('4-later');
    const hash = `${f.hash_hi}:${f.hash_lo}`, frame = d.F['cw.frame'];
    await h.command('replay');
    /* a look now and every 300 frames, 20 at most (one request) */
    f = await d.until('(s) => !!s.replay_done', { every: 300, limit: 6000 });
    if (control) caught(f.replay_done === 1 && !(f.replay_match && f.replay_hash_match), `${gpu}: with ${control === 'set' ? 'the computer\'s presses' : 'the pointer'} left out of the recording the replay differs (state ${f.replay_match}, input ${f.replay_hash_match})`);
    else chk(f.replay_done === 1 && f.replay_match === 1 && f.replay_hash_match === 1, `${gpu}: the replay reaches the same state and input hash (done ${f.replay_done}, state ${f.replay_match}, input ${f.replay_hash_match})`);
    return { hash, frame };
  } finally {
    await h.close();
  }
}

const gpus = gpusArg(process.argv);
const runs = {};
for (const gpu of gpus) { await titlePages(gpu); runs[gpu] = await play(gpu); }
if (runs.gl && runs.webgpu) check(runs.gl.hash === runs.webgpu.hash && runs.gl.frame === runs.webgpu.frame, `GL and WebGPU end in the same state (${runs.gl.hash} at frame ${runs.gl.frame}, ${runs.webgpu.hash} at ${runs.webgpu.frame})`);
for (const control of ['hide', 'stale', 'set', 'pointer']) await play(gpus[0], { control });
console.log(failed ? `${failed} failed` : 'northlightfair play: all passed');
process.exit(failed ? 1 : 0);
