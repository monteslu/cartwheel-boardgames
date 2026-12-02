// Saltmark's bottom band through romdev: the round, whose turn, what the choice does, the prompt and the last event
// never run into each other, at any length of words.
//
//   node tests/saltmark-foot.mjs [--gpu gl|webgpu]     (a GPU: through the GPU pool)
//
// A computer (Normal) and a person who never presses, so the band shows the computer's turns, its events and the
// person's turn with its prompt in turn. SALTMARK_TEST_FOOT=<n> pads the turn line, the choice line and the event out to
// n characters; each length is a run of its own (the game's own words, then 50, 90, 140 and 260 characters). Every 15
// frames the game's drawn boxes (sm.foot: 8 boxes of the band, in canvas pixels) must not overlap one another and must
// lie inside the band and the canvas; each run must show the event beside a turn line on most samples, so the check
// sees the two together.
// CONTROL that must fail: the event drawn the way it was before (one line, right-aligned on the turn line's row, at its
// old size: its one-line width is sm.foot[33]) overlaps the turn line on the long runs.
// The samples of a run are one request (input({op:'policy'}): a look every 15 frames, sm.foot logged at each), not a
// step and a read each.
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'saltmark-foot', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const gpu = argv.includes('--gpu') ? argv[argv.indexOf('--gpu') + 1] : 'gl';
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const NAMES = ['round', 'ends', 'turn', 'choice', 'prompt', 'event1', 'event2', 'event3'];
const boxes = (f) => NAMES.map((n, i) => ({ n, x: f[4 * i], y: f[4 * i + 1], w: f[4 * i + 2], h: f[4 * i + 3] })).filter((b) => b.w > 0);
const hit = (a, b) => a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;

const LENGTHS = [0, 50, 90, 140, 260];
const SAMPLES = 60, EVERY = 15;
for (const n of LENGTHS) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `foot-${n}` });
  let bad = [], outside = [], together = 0, oldHits = 0, maxLines = 0, longest = 0, samples = 0;
  try {
    await h.command(`env SALTMARK_SEATS=c1,p SALTMARK_SEED=3 SALTMARK_HELP=0${n ? ` SALTMARK_TEST_FOOT=${n}` : ''}`);
    await h.step(60);
    /* the person never presses: a look every EVERY frames, the band's boxes logged at each of SAMPLES looks after the first */
    const script = `(f, hist, t) => (t.look >= ${SAMPLES} ? { ports: [{}], hold: ${EVERY}, log: f['sm.foot'], stop: true } : { ports: [{}], hold: ${EVERY}, ...(t.look ? { log: f['sm.foot'] } : {}) })`;
    const r = await call('input', { op: 'policy', script, fields: ['sm.foot'], every: EVERY, maxFrames: (SAMPLES + 1) * EVERY }, h.session, { timeoutMs: 900000 });
    const logs = (r.logs || []).map((l) => l.log);
    if (logs.length !== SAMPLES) throw new Error(`saltmark-foot: ${logs.length} samples logged, want ${SAMPLES} (${JSON.stringify(r.stopped)})`);
    for (const f of logs) {
      if (!Array.isArray(f) || f.length < 36) throw new Error(`sm.foot is ${JSON.stringify(f)}`);
      const W = f[34], H = f[35];
      if (!(W > 0)) continue; /* (no band drawn yet) */
      samples++;
      const bs = boxes(f);
      for (let i = 0; i < bs.length; i++) {
        const a = bs[i];
        if (a.x < 0 || a.x + a.w > W || a.y < H * 0.87 - 1 || a.y + a.h > H + 1) outside.push(`${a.n} ${a.x.toFixed(0)},${a.y.toFixed(0)} ${a.w.toFixed(0)}x${a.h.toFixed(0)}`);
        for (let j = i + 1; j < bs.length; j++) if (hit(a, bs[j])) bad.push(`${a.n}/${bs[j].n}`);
      }
      const turn = bs.find((b) => b.n === 'turn'), ev = bs.find((b) => b.n === 'event1');
      maxLines = Math.max(maxLines, f[32]);
      if (turn && ev) {
        together++;
        longest = Math.max(longest, f[33]);
        const old = { x: W * 0.985 - f[33], y: H * 0.88, w: f[33], h: ev.h };
        if (hit(old, turn)) oldHits++;
      }
    }
  } finally { await h.close(); }
  const label = n ? `${n} characters` : "the game's own words";
  check(samples >= SAMPLES - 2 && together >= samples / 3, `${gpu} ${label}: the event and a turn line drawn together on ${together} of ${samples} samples`);
  check(bad.length === 0, `${gpu} ${label}: no two boxes of the band overlap (event up to ${maxLines} lines${bad.length ? `; OVERLAPS ${[...new Set(bad)].join(', ')}` : ''})`);
  check(outside.length === 0, `${gpu} ${label}: every box inside the band${outside.length ? `; OUTSIDE ${outside.slice(0, 3).join('; ')}` : ''}`);
  if (n >= 90) check(oldHits > 0, `CONTROL ${gpu} ${label}: the old one-line event (up to ${longest.toFixed(0)} px wide) overlaps the turn line on ${oldHits} of ${together} samples: caught`);
}
console.log(failed ? `${failed} failed` : 'saltmark foot: all passed');
process.exit(failed ? 1 : 0);
