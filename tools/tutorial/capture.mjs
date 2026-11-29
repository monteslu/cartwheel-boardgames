// Record a tutorial's capture through romdev's video op: the cart reloaded with the capture's seed, its test switches,
// its pad schedule, to an mp4 (H.264 + the game's audio from the same run) and romdev's sidecar of tracked boxes.
// Runs on a GPU: start it through the GPU pool (never on this machine's GPU), from the repository's checkout.
//
//   node tools/tutorial/capture.mjs <game> [--capture main] [--gpu gl|webgpu]          (through the GPU pool)
//   node tools/tutorial/capture.mjs <game> [--capture main] --no-record --check f,f,...  (here, on the files)
//
// Writes out/tutorial/<game>/capture-<name>.mp4 and capture-<name>.json. The schedule's frames are the cart's own
// frame numbers (cw.frame, as scenario.mjs builds them); the op counts from its first frame, so a two-frame probe
// call first learns the host frame the recording starts on (the sidecar's video.firstHostFrame) and the schedule is
// shifted by it. Every fixed-box target of the script goes to the sidecar as a rect; a target with `source` (a romdev
// target source: {field}, {command, path}, {world, viewProj, box}) is tracked by romdev frame by frame.
// --check f,...: screenshots at those cart frames in a separate scenario replay are compared with the video's frame
// there (scenario.mjs check writes them): the recording must match the replay (mean difference under 2 of 255),
// CONTROL: the video's frame 30 frames earlier must differ.
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { call, openCart } from '../../tests/lib/romdev.mjs';
import { loadScript, parseArgs, run, workDir } from './lib/common.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: capture.mjs <game> [--capture main]'); process.exit(2); }
const { captures, targets } = await loadScript(game, args.script);
const name = args.capture || 'main';
const cap = captures[name];
if (!cap) throw new Error(`${game}: no capture "${name}"`);
if (!(cap.frames > 0)) throw new Error(`${game} ${name}: frames is not set`);
const OUT = workDir(game);
const mp4 = join(OUT, `capture-${name}.mp4`), side = join(OUT, `capture-${name}.json`);
// the test switches, then the capture's own start commands (`screen watch <node> ...`: the engine boxes those nodes at every
// frame's end into the debug field screen.box, 8 numbers a node, which `{ field: 'screen.box', index: 8 * k }` sources read)
const commands = [...(cap.env && Object.keys(cap.env).length ? ['env ' + Object.entries(cap.env).map(([k, v]) => `${k}=${v}`).join(' ')] : []), ...(cap.commands || [])];
// a target with `capture` (a name or a list) is recorded only for those captures (a watched node's index means something
// only in the capture that watches it)
const forThis = (d) => !d.capture || [].concat(d.capture).includes(name);
const tsrc = Object.entries(targets).filter(([, d]) => forThis(d)).map(([n, d]) => (d.union || d.first ? null : d.source ? { name: n, ...d.source } : d.box ? { name: n, rect: { x: d.box[0], y: d.box[1], w: d.box[2], h: d.box[3] } } : null)).filter(Boolean);
// the capture's watch windows: [{ at: cart frame, nodes: { <sidecar name>: '<node>' } }]. At each window's frame the cart's
// `screen watch` boxes those nodes (at most 16) into the debug field screen.box at every frame's end; each name is recorded
// from its slot of that field and kept only inside its window (until the next one): a numbered node is a slot, so the
// script names the node that holds its piece then (nodes.mjs finds it). Nodes made when a match starts exist only from then.
const watch = [...(cap.watch || [])].sort((a, b) => a.at - b.at);
const watchSpan = {};
watch.forEach((w, k) => {
  const names = Object.keys(w.nodes);
  if (!names.length || names.length > 16) throw new Error(`watch window at ${w.at}: 1 to 16 nodes, not ${names.length}`);
  names.forEach((n, j) => {
    if (watchSpan[n] || targets[n]) throw new Error(`watch name ${n} is used twice`);
    watchSpan[n] = [w.at, k + 1 < watch.length ? watch[k + 1].at : Infinity];
    // the box (x, y, w, h), and the node's visible flag (the 7th number) as a point (its cx): a hidden node's box is all zeros
    tsrc.push({ name: n, field: 'screen.box', index: 8 * j }, { name: `${n}:visible`, field: 'screen.box', index: 8 * j + 6, layout: 'xy', box: { w: 1, h: 1 } });
  });
});

let first;
if (!args['no-record']) {
const h = await openCart(cap.app, { gpu: args.gpu || cap.gpu || 'gl', seed: cap.seed ?? 1, tag: `tut-cap-${game}-${name}` });
try {
  const probe = join(OUT, `capture-${name}-probe.mp4`);
  const p = await call('frame', { op: 'video', frames: 2, seed: cap.seed ?? 1, commands, path: probe }, h.session, { timeoutMs: 600000 });
  first = p.firstHostFrame;
  rmSync(probe, { force: true }); rmSync(probe.replace(/\.mp4$/, '.json'), { force: true });
  if (!(first >= 1)) throw new Error(`the probe call gave no firstHostFrame (${JSON.stringify(p).slice(0, 300)})`);
  const input = cap.pad.map(([f, b, len = 3]) => {
    if (f < first) throw new Error(`pad press at frame ${f} comes before the recording starts (frame ${first})`);
    return { frame: f - first, buttons: b, hold: len };
  });
  const frames = cap.frames - first + 1;
  // commands posted before a cart frame of the recording (cap.commandsAt: [[frame, command], ...]), answered in that frame:
  // `screen watch` again once a match has begun, when the game makes the watched nodes new at its start
  const commandsAt = (cap.commandsAt || []).map(([f, command]) => {
    if (f < first) throw new Error(`command at frame ${f} comes before the recording starts (frame ${first})`);
    return { frame: f - first, command };
  });
  const t0 = Date.now();
  // and each watch window's `screen watch`
  for (const w of watch) {
    if (w.at - first < 1) throw new Error(`watch window at ${w.at} comes before the recording starts (frame ${first})`);
    commandsAt.push({ frame: w.at - first, command: `screen watch ${Object.values(w.nodes).join(' ')}` });
  }
  const r = await call('frame', { op: 'video', frames, seed: cap.seed ?? 1, commands, ...(input.length ? { input } : {}), ...(commandsAt.length ? { commandsAt } : {}), path: mp4, sidecar: side,
    targets: tsrc, video: { crf: 16, preset: 'medium' } }, h.session, { timeoutMs: 600000 + frames * 200 });
  if (r.firstHostFrame !== first) throw new Error(`the recording started on host frame ${r.firstHostFrame}, the probe on ${first}`);
  console.log(`captured ${name}: ${r.frames} frames ${r.width}x${r.height} at ${r.fps} fps from cart frame ${first}, ${(r.bytes / 1e6).toFixed(1)} MB, ` +
    `audio peak ${r.audio.peak}${r.audio.silent ? ' (SILENT)' : ''}, ${r.timing.captureFps} fps capture, ${((Date.now() - t0) / 1000).toFixed(0)} s; framesHash ${r.framesHash.slice(0, 16)}`);
  if (r.truncated) throw new Error(`the recording was cut short: ${r.truncated}`);
  if (watch.length) { // each watched name only inside its window
    const j = JSON.parse(readFileSync(side, 'utf8'));
    let kept = 0;
    for (const row of j.frames) for (const [n, [a, b]] of Object.entries(watchSpan)) {
      const f = row.i + first, t = row.targets[n], v = row.targets[`${n}:visible`];
      delete row.targets[`${n}:visible`];
      if (!t) continue;
      // (a node shown this frame can carry an empty box for its first frame: not on the picture yet)
      if (f < a || f >= b || !v || !(v.cx >= 0.5) || !(t.w > 0 && t.h > 0)) row.targets[n] = { ...t, visible: false }; else if (t.visible) kept++;
    }
    writeFileSync(side, JSON.stringify(j));
    console.log(`watch: ${watch.length} window(s), ${Object.keys(watchSpan).length} names, ${kept} boxes inside their windows`);
  }
} finally { await h.close(); }
} else first = JSON.parse(readFileSync(side, 'utf8')).video.firstHostFrame;

// the recording against the scenario replay's screenshots: the video's frame nearest each screenshot must be the
// frame the schedule says (the best match among offsets -6..6 within one frame of it: a screenshot and a recorded frame can sit a frame apart); CONTROL: at a moving moment the frames 30
// before and after must match worse (a frame with no motion around it proves nothing and fails the check: pick
// frames where something moves)
if (args.check) {
  let bad = 0;
  const W = 1920, H = 1080, fps = JSON.parse(readFileSync(side, 'utf8')).video.fps;
  const frameAt = (i) => run('ffmpeg', ['-v', 'error', '-ss', ((i - 0.25) / fps).toFixed(4), '-i', mp4, '-vf', `scale=${W}:${H}`, '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], { encoding: 'buffer' });
  const png = (f) => run('ffmpeg', ['-v', 'error', '-i', f, '-vf', `scale=${W}:${H}`, '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], { encoding: 'buffer' });
  const diff = (a, b) => { let s = 0; for (let i = 0; i < a.length; i += 7) s += Math.abs(a[i] - b[i]); return s / Math.ceil(a.length / 7); };
  for (const f of String(args.check).split(',').map(Number)) {
    const shot = join(OUT, `${name}-shots`, `f${String(f).padStart(6, '0')}.png`);
    if (!existsSync(shot)) throw new Error(`no ${shot}: run scenario.mjs check ${game} --capture ${name} --shots ${f} first`);
    const ref = png(shot), at = (o) => diff(frameAt(f - first + o), ref);
    const near = [-6, -3, -1, 0, 1, 3, 6].map((o) => [o, at(o)]).sort((x, y) => x[1] - y[1]);
    const d0 = at(0), far = Math.min(at(-30), at(30));
    const best = near[0][1], moving = far > best + 0.5, ok = Math.abs(near[0][0]) <= 1 && best < 3 && moving;
    if (!ok) bad++;
    console.log(`${ok ? 'ok  ' : 'FAIL'} cart frame ${f}: video frame differs from the replay's screenshot by ${d0.toFixed(2)}, best of offsets -6..6 at ${near[0][0]}; CONTROL 30 frames away: ${far.toFixed(2)}${moving ? '' : ' (nothing moves here: pick another frame)'}`);
  }
  if (bad) process.exit(1);
}
