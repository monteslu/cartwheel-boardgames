// A tutorial's gameplay scenario through romdev: build its pad schedule once, then check that the schedule replays.
// Runs on a GPU: start it through the GPU pool (never on this machine's GPU), from the repository's checkout.
//
//   node tools/tutorial/scenario.mjs build <game> [--capture main]
//        plays the capture's build(play) (games/<game>/tutorial/script.mjs) against the cart, the person's presses
//        chosen from what the game shows; writes out/tutorial/<game>/<capture>-built.json: the pad schedule (paste it
//        into the script's capture as `pad`), the frames each step began and the game's state there; when build(play)
//        throws: <capture>-build-failed.json (the marks and presses so far, the state) and <capture>-build-failed.png
//   node tools/tutorial/scenario.mjs check <game> [--capture main] [--every 30] [--shots f,f,...] [--pad built.json]
//        replays the capture's fixed pad schedule from load to `frames`, in ranges of --every frames, logging the
//        state fields the capture names (`log`) whenever they change, checking every `expect` entry, and saving a
//        screenshot at each frame of `shots` (and --shots). Writes out/tutorial/<game>/<capture>-check.json.
//        CONTROL (--control): the same run with the schedule's presses all one action off (confirm becomes back), or
//        with the capture's controlEnv switches (a capture with no presses), whose expect entries must fail.
// Exit 0 when every expect entry holds (and with --control, when the control fails); 1 otherwise.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openCart } from '../../tests/lib/romdev.mjs';
import { loadScript, parseArgs, workDir } from './lib/common.mjs';

const args = parseArgs();
const [mode, game] = args._;
if (!['build', 'check'].includes(mode) || !game) { console.error('usage: scenario.mjs build|check <game> [--capture main]'); process.exit(2); }
const { captures } = await loadScript(game);
const capName = args.capture || 'main';
const cap = captures[capName];
if (!cap) throw new Error(`${game}: no capture "${capName}"`);
const OUT = workDir(game);
const SHOTS = join(OUT, `${capName}-shots`);
mkdirSync(SHOTS, { recursive: true });

/** the engine's input timeline from a pad schedule: [frame, button, frames held = 3] */
export const timelineOf = (pad) => pad.map(([frame, b, len = 3]) => ({ frame, buttons: [b], until: frame + len }));
const envCmd = (env) => 'env ' + Object.entries(env).map(([k, v]) => `${k}=${v}`).join(' ');

async function open(env = cap.env) {
  const h = await openCart(cap.app, { gpu: cap.gpu || 'gl', seed: cap.seed ?? 1, tag: `tut-${game}-${capName}` });
  if (env && Object.keys(env).length) await h.command(envCmd(env));
  return h;
}
const pick = (s, keys) => Object.fromEntries(keys.map((k) => [k, s[k]]));

if (mode === 'build') {
  if (typeof cap.build !== 'function') throw new Error(`${game}: capture "${capName}" has no build(play)`);
  const h = await open();
  const pad = [], marks = [], late = [];
  const play = {
    h,
    state: () => h.state(),
    now: () => h.now(),
    /** run to frame `to` with nothing pressed */
    async until(to) { const f = await h.now(); if (to > f) await h.step(to - f); },
    async wait(n) { if (n > 0) await h.step(n); },
    /** press a button `after` frames from now, hold it `len` frames, then run `settle` frames more */
    async tap(button, { after = 4, len = 3, settle = 12 } = {}) {
      const f = await h.now(), at = f + after;
      pad.push(len === 3 ? [at, button] : [at, button, len]);
      await h.timeline([{ frame: at, buttons: [button], until: at + len }], at + len + settle);
    },
    /** press a button at an absolute frame (now + 4 when that frame has passed: logged as late) */
    async tapAt(at, button, { len = 3, settle = 8 } = {}) {
      const f = await h.now();
      if (at < f + 1) { console.log(`  late: ${button} wanted at frame ${at}, pressed at ${f + 4}`); late.push({ button, want: at, got: f + 4 }); at = f + 4; }
      pad.push(len === 3 ? [at, button] : [at, button, len]);
      await h.timeline([{ frame: at, buttons: [button], until: at + len }], at + len + settle);
    },
    /** step in ranges of `every` frames until pred(state) holds (at most `limit` frames) */
    async waitFor(pred, { every = 15, limit = 6000, what = 'a condition' } = {}) {
      let s = await h.state();
      for (let n = 0; !pred(s); n += every) {
        if (n >= limit) throw new Error(`build: ${what} never came in ${limit} frames (frame ${s['cw.frame']})`);
        await h.step(every); s = await h.state();
      }
      return s;
    },
    /** note a moment: its frame and the state there */
    async mark(name) { const s = await h.state(); marks.push({ name, frame: s['cw.frame'], state: pick(s, cap.log || []) }); console.log(`${String(s['cw.frame']).padStart(6)} ${name}`); },
  };
  try {
    await cap.build(play);
    const s = await h.state();
    const out = { capture: capName, endFrame: s['cw.frame'], end: pick(s, cap.log || []), pad, marks, late };
    writeFileSync(join(OUT, `${capName}-built.json`), JSON.stringify(out, null, 1));
    console.log(`built: ${pad.length} presses to frame ${out.endFrame}, ${late.length} late; ${join(OUT, `${capName}-built.json`)}`);
    console.log(`pad: ${JSON.stringify(pad)}`);
  } catch (e) {
    // where it stopped: the marks and presses so far, the state and a screenshot there, then the failure
    let st = {};
    try { st = await h.state(); await h.shot(join(OUT, `${capName}-build-failed.png`)); } catch {}
    writeFileSync(join(OUT, `${capName}-build-failed.json`), JSON.stringify({ capture: capName, error: String(e && e.message || e), frame: st['cw.frame'], state: pick(st, cap.log || []), pad, marks, late }, null, 1));
    console.log(`build failed at frame ${st['cw.frame']}: ${e && e.message}; ${join(OUT, `${capName}-build-failed.json`)}, ${capName}-build-failed.png`);
    throw e;
  } finally { await h.close(); }
  process.exit(0);
}

// check: the fixed schedule, replayed in ranges
async function replay({ control = false, shots = [] } = {}) {
  const swap = { south: 'east' };
  // --pad FILE: a built schedule (<capture>-built.json) instead of the script's, so a run can check what it just built
  const fixed = args.pad ? JSON.parse(readFileSync(args.pad, 'utf8')).pad : cap.pad;
  const pad = control && !cap.controlEnv ? fixed.map(([f, b, l]) => [f, swap[b] || b, l]) : fixed;
  const tl = timelineOf(pad);
  const h = await open(control && cap.controlEnv ? { ...cap.env, ...cap.controlEnv } : cap.env);
  const every = +(args.every || 30);
  const stops = [...new Set([...(cap.expect || []).map((e) => e.frame), ...shots, cap.frames])].sort((a, b) => a - b);
  const log = [], fails = [];
  let last = null;
  try {
    let f = await h.now();
    while (f < cap.frames) {
      const next = Math.min(cap.frames, stops.find((x) => x > f) ?? Infinity, f + every);
      const span = tl.filter((e) => e.frame >= f && e.frame < next);
      if (span.length) await h.timeline(span.map((e) => ({ ...e, until: Math.min(e.until, next) })), next);
      else await h.step(next - f);
      // a press held across the range end: hold it into the next range
      for (const e of tl) if (e.frame < next && e.until > next) e.frame = next;
      f = await h.now();
      if (f !== next) throw new Error(`replay: at frame ${f}, want ${next}`);
      const s = await h.state();
      const row = pick(s, cap.log || []);
      const key = JSON.stringify(row);
      if (key !== last) log.push({ frame: f, ...row }), last = key;
      for (const e of (cap.expect || []).filter((x) => x.frame === f))
        for (const [k, v] of Object.entries(e.state)) {
          const got = s[k];
          const ok = typeof v === 'function' ? v(got) : JSON.stringify(got) === JSON.stringify(v);
          if (!ok) fails.push(`frame ${f}: ${k} ${JSON.stringify(got)}, want ${typeof v === 'function' ? v.toString() : JSON.stringify(v)}${e.why ? ` (${e.why})` : ''}`);
        }
      if (!control && shots.includes(f)) await h.shot(join(SHOTS, `f${String(f).padStart(6, '0')}.png`));
    }
  } finally { await h.close(); }
  return { log, fails };
}

const shots = [...new Set([...(cap.shots || []), ...(args.shots ? String(args.shots).split(',').map(Number) : [])])];
const r = await replay({ shots });
writeFileSync(join(OUT, `${capName}-check.json`), JSON.stringify(r, null, 1));
for (const row of r.log) console.log(JSON.stringify(row));
let bad = r.fails.length;
for (const m of r.fails) console.log(`FAIL ${m}`);
console.log(`${bad ? 'FAIL' : 'ok  '} ${game} ${capName}: ${(cap.expect || []).length} expect entries over ${cap.frames} frames, ${shots.length} shots in ${SHOTS}`);
if (args.control) {
  const c = await replay({ control: true });
  const caught = c.fails.length > 0;
  const what = cap.controlEnv ? `the switches ${JSON.stringify(cap.controlEnv)}` : 'the schedule with confirm pressed as back';
  console.log(caught ? `ok   CONTROL: ${what} misses ${c.fails.length} expect entries (${c.fails[0]})`
    : `FAIL CONTROL: ${what} still met every expect entry: the entries check nothing`);
  if (!caught) bad++;
}
process.exit(bad ? 1 : 0);
