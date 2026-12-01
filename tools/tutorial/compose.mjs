// The composer: captured gameplay + its per-frame target boxes + the narration -> the finished tutorial video.
//
//   node tools/tutorial/compose.mjs <game> [--script FILE] [--capture name=video.mp4,sidecar.json ...] [--out FILE]
//        [--from S --to S] [--stills t,t,...] [--no-duck] [--game-audio FILE]
//
// Reads the game's script (scenes, lines, targets), timing.json and narration.wav (tts.mjs), and for each capture a video
// (out/tutorial/<game>/capture-<name>.mp4) with its sidecar (capture-<name>.json; lib/sidecar.mjs reads it). Draws each
// scene (a title or end card, or a clip of a capture), the caption of every line, highlight rings and arrows on the
// targets a line names (following the target's box frame by frame), eased zooms, crossfades between scenes; ducks the game
// audio under every line; encodes H.264 (crf 18, yuv420p) with AAC 192k 48 kHz and +faststart, then normalises the
// loudness (two-pass loudnorm to -16 LUFS, true peak -1.5 dB) with the video copied as it is.
// --from/--to render part of the timeline (a quick look); --stills writes PNGs at those times instead of a video.
// --game-audio FILE keeps the game's sound track as mixed under the narration (ducked, before the loudness pass): duck.mjs
// measures it.
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, resolve } from 'node:path';
import { createCanvas, GlobalFonts, ImageData, loadImage } from '@napi-rs/canvas';
import { FONTS, VIDEO, finalDir, loadScript, parseArgs, readTiming, run, workDir, writeWav } from './lib/common.mjs';
import { readSidecar } from './lib/sidecar.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: compose.mjs <game> [--script FILE] [--capture name=video,sidecar] [--out FILE]'); process.exit(2); }
const S = await loadScript(game, args.script);
const { meta, scenes, captures, targets } = S;
const voice = meta.voice || 'af_heart';
const timing = readTiming(game, scenes, voice);
const WORK = workDir(game);
const { w: W, h: H, fps: FPS } = VIDEO;
const ACCENT = meta.accent || '#f2b84a';
const RING = meta.ring || '#ffe07a';

GlobalFonts.registerFromPath(join(FONTS, 'FiraSans-Regular.ttf'), 'Tut Sans');
GlobalFonts.registerFromPath(join(FONTS, 'FiraSans-Bold.ttf'), 'Tut Sans Bold');

// ---- easing and fades: everything swells and fades, nothing blinks ----
const clamp = (x, a = 0, b = 1) => Math.max(a, Math.min(b, x));
const smooth = (x) => { x = clamp(x); return x * x * (3 - 2 * x); };
/** 0..1..0 over [t0, t1] with `fade` seconds of ease at each end */
const window1 = (t, t0, t1, fade) => Math.min(smooth((t - t0) / fade), smooth((t1 - t) / fade));

// ---- the captures: video frames in order, boxes per frame ----
const capFiles = {};
for (const spec of [].concat(args.capture || [])) {
  const [name, files] = String(spec).split('=');
  const [video, sidecar] = files.split(',');
  capFiles[name] = { video: resolve(video), sidecar: resolve(sidecar) };
}
const usedCaps = [...new Set(scenes.filter((s) => s.clip).map((s) => s.clip.capture))];
const caps = {};
for (const name of usedCaps) {
  const f = capFiles[name] || { video: join(WORK, `capture-${name}.mp4`), sidecar: join(WORK, `capture-${name}.json`) };
  if (!existsSync(f.video)) throw new Error(`capture "${name}": no ${f.video} (record it, or pass --capture ${name}=video.mp4,sidecar.json)`);
  if (!existsSync(f.sidecar)) throw new Error(`capture "${name}": no sidecar ${f.sidecar}`);
  const sc = readSidecar(f.sidecar);
  const probe = JSON.parse(run('ffprobe', ['-v', 'error', '-select_streams', 'v:0', '-count_packets', '-show_entries', 'stream=width,height,r_frame_rate,nb_read_packets', '-of', 'json', f.video])).streams[0];
  const [n, d] = probe.r_frame_rate.split('/').map(Number);
  const fps = n / d;
  if (Math.abs(fps - sc.fps) > 0.01) throw new Error(`capture "${name}": the video runs at ${fps} fps, its sidecar says ${sc.fps}`);
  caps[name] = { ...f, sc, fps, frames: probe.nb_read_packets, srcW: probe.width, srcH: probe.height };
  console.log(`capture ${name}: ${basename(f.video)} ${probe.width}x${probe.height} ${fps} fps, ${probe.nb_read_packets} frames from game frame ${sc.firstFrame}, ${sc.names.length} tracked targets`);
}

/** frames of one capture, read in order through ffmpeg (a seek reopens it) */
class FrameSource {
  constructor(cap) { this.cap = cap; this.proc = null; this.next = -1; this.buf = Buffer.alloc(0); this.bytes = W * H * 4; this.last = null; this.lastIdx = -1; }
  open(i) {
    this.close();
    const ss = Math.max(0, (i - 0.5) / this.cap.fps);
    this.proc = spawn('ffmpeg', ['-v', 'error', '-ss', ss.toFixed(4), '-i', this.cap.video, '-an', '-vf', `scale=${W}:${H}:flags=lanczos`, '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'], { stdio: ['ignore', 'pipe', 'pipe'] });
    // its errors are shown unless this side closed it (a seek, or the end of the run)
    const p = this.proc; let err = ''; p.stderr.on('data', (d) => { err += d; }); p.on('close', (code) => { if (code && !p.closedByUs) process.stderr.write(err); });
    this.chunks = []; this.have = 0; this.waiter = null; this.ended = false;
    this.proc.stdout.on('data', (c) => { this.chunks.push(c); this.have += c.length; if (this.have > this.bytes * 3) this.proc.stdout.pause(); this.wake(); });
    this.proc.stdout.on('end', () => { this.ended = true; this.wake(); });
    this.next = i;
  }
  wake() { if (this.waiter) { const w = this.waiter; this.waiter = null; w(); } }
  async readOne() {
    while (this.have < this.bytes && !this.ended) { this.proc.stdout.resume(); await new Promise((r) => { this.waiter = r; }); }
    if (this.have < this.bytes) return null;
    const all = Buffer.concat(this.chunks); const frame = all.subarray(0, this.bytes);
    this.chunks = [all.subarray(this.bytes)]; this.have -= this.bytes;
    if (this.have < this.bytes * 2) this.proc.stdout.resume();
    return Buffer.from(frame);
  }
  /** the frame at video index i (held at the last frame past the end) */
  async get(i) {
    i = Math.max(0, Math.min(this.cap.frames - 1, Math.round(i)));
    if (i === this.lastIdx) return this.last;
    if (!this.proc || i < this.next || i > this.next + 90) this.open(i);
    let f = null;
    while (this.next <= i) { f = await this.readOne(); if (!f) throw new Error(`capture ${this.cap.video}: no frame ${this.next}`); this.next++; }
    this.last = f; this.lastIdx = i;
    return f;
  }
  close() { if (this.proc) { this.proc.closedByUs = true; this.proc.stdout.destroy(); this.proc.kill('SIGKILL'); this.proc = null; } }
}

// ---- the timeline: scenes, their clips, their overlays ----
const XF = 0.45; // crossfade between scenes (seconds)
const plan = scenes.map((sc, i) => {
  const tm = timing.scenes[i];
  const p = { sc, start: tm.start, dur: tm.dur, lines: tm.lines, items: [] };
  if (sc.clip) {
    const cap = caps[sc.clip.capture];
    const from = sc.clip.from, to = sc.clip.to ?? Infinity;
    // at normal speed, held on `to` (or the capture's end); `fit: true` speeds or slows it so `to` comes at the scene's end
    if (sc.clip.fit && !Number.isFinite(to)) throw new Error(`scene ${sc.id}: fit needs to`);
    const speed = sc.clip.speed ?? (sc.clip.fit ? clamp((to - from) / cap.fps / tm.dur, 0.5, 4) : 1);
    p.clip = { cap, from, to, speed };
  }
  sc.lines.forEach((l, li) => {
    const t0 = tm.lines[li].at, t1 = t0 + tm.lines[li].dur;
    p.items.push({ kind: 'caption', text: l.text, pos: l.caption || sc.caption || 'bottom', t0: t0 - 0.12, t1: t1 + 0.2 });
    for (const kind of ['ring', 'arrow', 'zoom'])
      for (const o of [].concat(l[kind] || [])) {
        const spec = typeof o === 'string' || Array.isArray(o) ? { target: o } : o;
        const a = t0 + (spec.at ?? (kind === 'zoom' ? -0.2 : 0.15));
        const b = spec.until === 'scene' ? tm.dur - 0.2 : spec.for ? a + spec.for : t1 + (kind === 'zoom' ? 0.3 : 0.35);
        p.items.push({ kind, target: spec.target, t0: a, t1: b, side: spec.side, scale: spec.scale });
      }
  });
  // consecutive zooms on one target stay zoomed between lines
  const zs = p.items.filter((x) => x.kind === 'zoom').sort((a, b) => a.t0 - b.t0);
  for (let k = zs.length - 1; k > 0; k--)
    if (JSON.stringify(zs[k].target) === JSON.stringify(zs[k - 1].target) && zs[k].t0 - zs[k - 1].t1 < 1.2) { zs[k - 1].t1 = zs[k].t1; zs[k].dead = true; }
  p.items = p.items.filter((x) => !x.dead);
  return p;
});
// a clip that carries on where the one before stopped (same capture, the next frame, nothing held) is not crossfaded
for (let i = 1; i < plan.length; i++) {
  const a = plan[i - 1], b = plan[i];
  if (!a.clip || !b.clip || a.clip.cap !== b.clip.cap) continue;
  const end = a.clip.from + a.dur * a.clip.cap.fps * a.clip.speed;
  b.continues = end <= a.clip.to && Math.abs(b.clip.from - end) <= 3;
}
const TOTAL = timing.total;

/** the game frame a clip shows at scene time t */
const gameFrameAt = (p, t) => Math.min(p.clip.to, p.clip.from + Math.max(0, t) * p.clip.cap.fps * p.clip.speed);

/** a target's box [x, y, w, h] in output pixels at a game frame (null when the sidecar has none there) */
let missingBoxes = 0;
/** a sidecar target's box in output pixels at a game frame, padded (null when it has none there) */
function sideBox(p, name, gf, pad = 0) {
  if (!p.clip) return null;
  const b = p.clip.cap.sc.box(name, gf);
  if (!b) return null;
  const k = W / p.clip.cap.sc.width;
  return [b[0] * k - pad, b[1] * k - pad, b[2] * k + 2 * pad, b[3] * k + 2 * pad];
}
function boxOf(p, target, gf) {
  if (Array.isArray(target) && typeof target[0] === 'number') return target;
  const def = targets[target];
  if (!def) throw new Error(`no target ${target}`);
  const pad = def.pad ?? 0;
  // a member of a union or a first list: another target of the script, or a name in the sidecar (a watched piece)
  const member = (m) => (targets[m] ? boxOf(p, m, gf) : sideBox(p, m, gf, pad));
  let b = null;
  if (def.union) {
    // the box around the members that have one there (those whose centre lies in `within`, when given): a pair of
    // dice, the stones on one mat
    let u = null;
    if (p.clip) for (const m of def.union) {
      const q = member(m);
      if (!q) continue;
      const cx = q[0] + q[2] / 2, cy = q[1] + q[3] / 2, w = def.within;
      if (w && !(cx >= w[0] && cx < w[0] + w[2] && cy >= w[1] && cy < w[1] + w[3])) continue;
      // (u holds the corners: x0, y0, x1, y1)
      u = u ? [Math.min(u[0], q[0]), Math.min(u[1], q[1]), Math.max(u[2], q[0] + q[2]), Math.max(u[3], q[1] + q[3])] : [q[0], q[1], q[0] + q[2], q[1] + q[3]];
    }
    if (u) b = [u[0], u[1], u[2] - u[0], u[3] - u[1]];
  } else if (def.first) {
    // the first member that has a box there: one piece through the nodes that show it in turn (a stall's tile, the tile
    // in flight, the stored tile), each visible only while it holds the piece
    for (const m of def.first) if ((b = member(m))) break;
  } else if (def.box && !def.source && !def.track) {
    // a fixed box: the script's own (the sidecar's rect is a copy of it from the capture, so a box measured again on the
    // recorded frames takes effect without recording again)
    b = p.clip ? [def.box[0] - pad, def.box[1] - pad, def.box[2] + 2 * pad, def.box[3] + 2 * pad] : def.box;
  } else {
    // the sidecar's box for it (capture.mjs records every target: fixed boxes as rects, sources tracked), else its own box
    b = sideBox(p, def.track || target, gf, pad);
  }
  if (b) return b;
  if (def.box) return def.box;
  missingBoxes++;
  return null;
}

/** 0..1: a tracked piece's highlight swells in as the piece appears and fades as it goes (a piece that comes into view
 * mid-line never pops its ring in): the frames it has been, and will stay, on the picture within 0.35 s */
function shownFor(p, target, gf) {
  const def = typeof target === 'string' ? targets[target] : null;
  if (!p.clip || !def || def.box || !(def.source || def.track || def.first || def.union)) return 1;
  const sc = p.clip.cap.sc, n = Math.round(0.35 * sc.fps);
  // on the picture at frame f: a sidecar name, a tracked target, or any member of a union or first list
  const present = (name, f) => {
    const d = targets[name];
    if (!d) return sc.has(name, f);
    if (d.first || d.union) return (d.first || d.union).some((m) => present(m, f));
    return d.source || d.track ? sc.has(d.track || name, f) : true;
  };
  // (a first list hands its piece from node to node: a gap of a few frames there is the same piece)
  const on = (f) => present(target, f) || (!!def.first && [1, 2, 3].some((d) => present(target, f - d) && present(target, f + d)));
  if (!on(gf)) return 0;
  let back = 0, ahead = 0;
  while (back < n && on(gf - back - 1)) back++;
  while (ahead < n && on(gf + ahead + 1)) ahead++;
  return smooth(Math.min(back, ahead) / n);
}

/** the view (source rect in output pixels) at scene time t: eased zooms */
function viewAt(p, t, gf) {
  let v = [0, 0, W, H];
  for (const it of p.items) {
    if (it.kind !== 'zoom') continue;
    const e = window1(t, it.t0, it.t1, 0.9);
    if (e <= 0) continue;
    const b = boxOf(p, it.target, gf);
    if (!b) continue;
    const s = it.scale ?? 1.5; // the box takes 1/1.5 of the view
    let vw = Math.max(b[2] * s, b[3] * s * (W / H), W / 2.6);
    vw = Math.min(vw, W);
    const vh = vw * (H / W);
    const cx = clamp(b[0] + b[2] / 2, vw / 2, W - vw / 2), cy = clamp(b[1] + b[3] / 2, vh / 2, H - vh / 2);
    const z = [cx - vw / 2, cy - vh / 2, vw, vh];
    v = v.map((x, k) => x + (z[k] - x) * e);
  }
  return v;
}
const toScreen = (b, v) => { const k = W / v[2]; return [(b[0] - v[0]) * k, (b[1] - v[1]) * k, b[2] * k, b[3] * k]; };

// ---- drawing ----
const canvas = createCanvas(W, H), ctx = canvas.getContext('2d');
const srcCanvas = createCanvas(W, H), srcCtx = srcCanvas.getContext('2d');
const snap = createCanvas(W, H), snapCtx = snap.getContext('2d');
const gameRoot = S.root;
const img = async (rel) => (rel && existsSync(join(gameRoot, rel)) ? loadImage(join(gameRoot, rel)) : null);
const art = { cover: await img(meta.cover), logo: await img(meta.logo), background: await img(meta.background) };

function roundRect(c, x, y, w, h, r) { c.beginPath(); c.roundRect(x, y, w, h, r); }
function wrap(c, text, maxW) {
  const words = text.split(/\s+/), lines = [];
  let cur = '';
  for (const w of words) { const t = cur ? cur + ' ' + w : w; if (c.measureText(t).width > maxW && cur) lines.push(cur), cur = w; else cur = t; }
  if (cur) lines.push(cur);
  return lines;
}

function drawCard(p, t) {
  const kind = p.sc.card;
  ctx.fillStyle = '#0b0f18'; ctx.fillRect(0, 0, W, H);
  if (art.background) {
    const k = 1.02 + 0.03 * (t / Math.max(1, p.dur)); // a slow drift, eased by the length
    const bw = W * k, bh = H * k;
    ctx.drawImage(art.background, (W - bw) / 2, (H - bh) / 2, bw, bh);
  }
  const g = ctx.createLinearGradient(0, 0, W, 0);
  g.addColorStop(0, 'rgba(6,9,16,0.88)'); g.addColorStop(1, 'rgba(6,9,16,0.55)');
  ctx.fillStyle = g; ctx.fillRect(0, 0, W, H);
  const a = smooth(t / 0.8);
  ctx.globalAlpha = a;
  if (kind === 'title') {
    if (art.cover) {
      const ch = 820, cw = ch * (art.cover.width / art.cover.height), cx = W - 170 - cw, cy = 110;
      ctx.save(); ctx.shadowColor = 'rgba(0,0,0,0.6)'; ctx.shadowBlur = 40; ctx.shadowOffsetY = 12;
      roundRect(ctx, cx, cy, cw, ch, 18); ctx.fillStyle = '#000'; ctx.fill(); ctx.restore();
      ctx.save(); roundRect(ctx, cx, cy, cw, ch, 18); ctx.clip(); ctx.drawImage(art.cover, cx, cy, cw, ch); ctx.restore();
    }
    const left = 150, maxW = art.cover ? 900 : 1500;
    ctx.fillStyle = ACCENT; ctx.font = '40px "Tut Sans"'; ctx.textBaseline = 'alphabetic';
    ctx.fillText('How to play', left, 330);
    if (art.logo) {
      // at most 200 px tall, so a tall logo stays clear of the tagline under it
      const lw = Math.min(maxW, art.logo.width, 200 * art.logo.width / art.logo.height), lh = lw * (art.logo.height / art.logo.width);
      ctx.drawImage(art.logo, left, 370, lw, lh);
    } else { ctx.fillStyle = '#fff4dc'; ctx.font = '110px "Tut Sans Bold"'; ctx.fillText(meta.title, left, 470); }
    if (meta.tagline) {
      ctx.fillStyle = '#e8ecf4'; ctx.font = '44px "Tut Sans"';
      wrap(ctx, meta.tagline, maxW).forEach((l, i) => ctx.fillText(l, left, 620 + i * 58));
    }
  } else {
    if (art.logo) {
      // at most 230 px tall, so a tall logo stays clear of the line under it
      const lw = Math.min(1100, art.logo.width, 230 * art.logo.width / art.logo.height), lh = lw * (art.logo.height / art.logo.width);
      ctx.drawImage(art.logo, (W - lw) / 2, 300, lw, lh);
    } else { ctx.fillStyle = '#fff4dc'; ctx.font = '110px "Tut Sans Bold"'; ctx.textAlign = 'center'; ctx.fillText(meta.title, W / 2, 420); ctx.textAlign = 'left'; }
    ctx.fillStyle = ACCENT; ctx.font = '120px "Tut Sans Bold"'; ctx.textAlign = 'center';
    ctx.globalAlpha = a * smooth((t - 0.6) / 0.8);
    ctx.fillText(meta.endText || 'Have fun!', W / 2, 640);
    ctx.textAlign = 'left';
  }
  ctx.globalAlpha = 1;
}

async function drawClip(p, t, srcs) {
  const gf = gameFrameAt(p, t);
  const cap = p.clip.cap;
  const vi = (gf - cap.sc.firstFrame) * 1; // video index (the sidecar's frames are the video's)
  const frame = await srcs[p.sc.clip.capture].get(vi);
  const v = viewAt(p, t, gf);
  if (v[2] === W) ctx.putImageData(new ImageData(new Uint8ClampedArray(frame.buffer, frame.byteOffset, frame.length), W, H), 0, 0);
  else {
    srcCtx.putImageData(new ImageData(new Uint8ClampedArray(frame.buffer, frame.byteOffset, frame.length), W, H), 0, 0);
    ctx.imageSmoothingEnabled = true; ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(srcCanvas, v[0], v[1], v[2], v[3], 0, 0, W, H);
  }
  for (const it of p.items) {
    if (it.kind !== 'ring' && it.kind !== 'arrow') continue;
    const a = window1(t, it.t0, it.t1, 0.35) * shownFor(p, it.target, gf);
    if (a <= 0) continue;
    const b0 = boxOf(p, it.target, gf);
    if (!b0) continue;
    const b = toScreen(b0, v);
    if (it.kind === 'ring') drawRing(b, a); else drawArrow(b, a, it.side, smooth((t - it.t0) / 0.5));
  }
}

function drawRing(b, a) {
  const pad = 12, r = Math.min(26, Math.min(b[2], b[3]) / 2 + pad);
  ctx.save();
  ctx.globalAlpha = a;
  roundRect(ctx, b[0] - pad, b[1] - pad, b[2] + 2 * pad, b[3] + 2 * pad, r);
  ctx.lineWidth = 13; ctx.strokeStyle = 'rgba(0,0,0,0.55)'; ctx.stroke();
  ctx.shadowColor = RING; ctx.shadowBlur = 16;
  ctx.lineWidth = 6; ctx.strokeStyle = RING; ctx.stroke();
  ctx.restore();
}

function drawArrow(b, a, side, slide) {
  const cx = b[0] + b[2] / 2, cy = b[1] + b[3] / 2;
  side ||= (cy > H * 0.55 ? 'above' : cx < W / 2 ? 'right' : 'left');
  const dir = { above: [0, -1], below: [0, 1], left: [-1, 0], right: [1, 0] }[side];
  if (!dir) throw new Error(`arrow side ${side}: above, below, left or right`);
  const edge = [cx + dir[0] * (b[2] / 2 + 16), cy + dir[1] * (b[3] / 2 + 16)];
  const len = 150, off = 40 * (1 - slide);
  const tip = [edge[0] + dir[0] * off, edge[1] + dir[1] * off], tail = [tip[0] + dir[0] * len, tip[1] + dir[1] * len];
  ctx.save(); ctx.globalAlpha = a; ctx.lineCap = 'round'; ctx.lineJoin = 'round';
  const path = () => {
    ctx.beginPath(); ctx.moveTo(tail[0], tail[1]); ctx.lineTo(tip[0] + dir[0] * 26, tip[1] + dir[1] * 26);
    const nx = -dir[1], ny = dir[0];
    ctx.moveTo(tip[0] + dir[0] * 40 + nx * 26, tip[1] + dir[1] * 40 + ny * 26); ctx.lineTo(tip[0], tip[1]); ctx.lineTo(tip[0] + dir[0] * 40 - nx * 26, tip[1] + dir[1] * 40 - ny * 26);
  };
  path(); ctx.lineWidth = 20; ctx.strokeStyle = 'rgba(0,0,0,0.55)'; ctx.stroke();
  path(); ctx.lineWidth = 10; ctx.strokeStyle = RING; ctx.shadowColor = RING; ctx.shadowBlur = 12; ctx.stroke();
  ctx.restore();
}

const CAP_FONT = 46, CAP_LH = 60, CAP_MAXW = 1560, CAP_EDGE = 28, CAP_HALFW = W / 2 - 40; // a corner caption: within its half
function drawCaption(p, t) {
  for (const it of p.items) {
    if (it.kind !== 'caption') continue;
    const a = window1(t, it.t0, it.t1, 0.18);
    if (a <= 0) continue;
    ctx.font = `${CAP_FONT}px "Tut Sans"`;
    // a corner position ('top-left', 'top-right', 'bottom-left', 'bottom-right') keeps the caption in that half of the
    // picture, clear of a panel the game draws in the other half
    const [vpos, hpos] = it.pos.includes('-') ? it.pos.split('-') : [it.pos, 'center'];
    if (!['top', 'bottom'].includes(vpos) || !['left', 'right', 'center'].includes(hpos)) throw new Error(`caption position ${it.pos}: top, bottom, or top-left, top-right, bottom-left, bottom-right`);
    const maxW = hpos === 'center' ? CAP_MAXW : CAP_HALFW - 64;
    // balanced: the narrowest width that keeps the same number of lines (no lone word on the last line)
    let lines = wrap(ctx, it.text, maxW);
    if (lines.length > 1) {
      let lo = 300, hi = maxW;
      while (hi - lo > 8) { const mid = (lo + hi) / 2; if (wrap(ctx, it.text, mid).length > lines.length) lo = mid; else hi = mid; }
      lines = wrap(ctx, it.text, hi);
    }
    const bw = Math.max(...lines.map((l) => ctx.measureText(l).width)) + 64, bh = lines.length * CAP_LH + 34;
    const bx = hpos === 'center' ? (W - bw) / 2 : hpos === 'left' ? CAP_EDGE + (CAP_HALFW - bw) / 2 : W - CAP_EDGE - CAP_HALFW + (CAP_HALFW - bw) / 2;
    const by = vpos === 'top' ? 24 : (p.sc.card ? H - 60 - bh : H - 72 - bh); // above the game's prompt bar
    ctx.save(); ctx.globalAlpha = a;
    roundRect(ctx, bx, by, bw, bh, 18); ctx.fillStyle = 'rgba(8,11,20,0.84)'; ctx.fill();
    ctx.lineWidth = 2; ctx.strokeStyle = 'rgba(242,184,74,0.55)'; ctx.stroke();
    ctx.fillStyle = '#fbf6ea'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
    lines.forEach((l, i) => ctx.fillText(l, bx + bw / 2, by + 17 + CAP_LH * (i + 0.5) + 2));
    ctx.restore();
  }
}

const sceneAt = (T) => { let i = 0; while (i < plan.length - 1 && T >= plan[i + 1].start) i++; return i; };

/** one output frame at video time T into ctx */
async function render(T, srcs, state) {
  const i = sceneAt(T), p = plan[i], t = T - p.start;
  if (p.sc.card) drawCard(p, t); else await drawClip(p, t, srcs);
  // the crossfade: the last picture of the scene before, fading out over this one
  if (i > 0 && t < XF && state.snapFor === i - 1 && !p.continues) {
    ctx.save(); ctx.globalAlpha = 1 - smooth(t / XF); ctx.drawImage(snap, 0, 0); ctx.restore();
  }
  // keep this scene's picture (without its captions) for the next crossfade
  if (i < plan.length - 1 && T + 1 / FPS >= plan[i + 1].start) { snapCtx.drawImage(canvas, 0, 0); state.snapFor = i; }
  drawCaption(p, t);
  if (i > 0 && t < XF && !p.continues) { // the previous scene's last caption fades with it
    const q = plan[i - 1];
    ctx.save(); ctx.globalAlpha = 1; drawCaption(q, q.dur + t); ctx.restore();
  }
}

// ---- audio: the game's sound under the narration, ducked under every line ----
const AR = 48000;
function gameAudio() {
  const n = Math.ceil(TOTAL * AR), L = new Float32Array(n), R = new Float32Array(n);
  const pcm = {};
  for (const [name, cap] of Object.entries(caps)) {
    const raw = run('ffmpeg', ['-v', 'error', '-i', cap.video, '-vn', '-ac', '2', '-ar', String(AR), '-f', 'f32le', '-'], { encoding: 'buffer' });
    pcm[name] = new Float32Array(raw.buffer, raw.byteOffset, raw.length / 4);
  }
  const base = meta.gameVolume ?? 0.7, duck = args['no-duck'] ? base : meta.gameDucked ?? 0.16; // --no-duck: a test's control
  for (const p of plan) {
    if (!p.clip || !pcm[p.sc.clip.capture] || Math.abs(p.clip.speed - 1) > 0.05) continue; // sped or slowed clips play silent
    const src = pcm[p.sc.clip.capture], cap = p.clip.cap;
    const s0 = Math.round(p.start * AR), s1 = Math.min(n, Math.round((p.start + p.dur) * AR));
    for (let s = s0; s < s1; s++) {
      const t = s / AR - p.start;
      const gf = p.clip.from + t * cap.fps;
      if (gf > p.clip.to) break;
      const si = Math.round(((gf - cap.sc.firstFrame) / cap.fps) * AR);
      if (si < 0 || 2 * si + 1 >= src.length) continue;
      let g = base * Math.min(smooth(t / 0.15), smooth((p.dur - t) / 0.15));
      let d = 0;
      for (const l of p.lines) d = Math.max(d, window1(t, l.at - 0.25, l.at + l.dur + 0.35, 0.3));
      g *= 1 - (1 - duck / base) * d;
      L[s] = src[2 * si] * g; R[s] = src[2 * si + 1] * g;
    }
  }
  return [L, R];
}

// ---- main ----
const srcs = Object.fromEntries(Object.entries(caps).map(([k, c]) => [k, new FrameSource(c)]));
const state = { snapFor: -1 };
if (args.stills) {
  const dir = resolve(args['stills-dir'] || join(WORK, 'stills'));
  mkdirSync(dir, { recursive: true });
  for (const s of String(args.stills).split(',').map(Number).sort((a, b) => a - b)) {
    // a crossfade needs the scene before's last picture: render it first
    const i = sceneAt(s);
    if (i > 0 && s - plan[i].start < XF) await render(plan[i].start - 1 / FPS, srcs, state);
    await render(s, srcs, state);
    writeFileSync(join(dir, `t${s.toFixed(2).padStart(7, '0')}.png`), canvas.toBuffer('image/png'));
  }
  for (const s of Object.values(srcs)) s.close();
  console.log(`stills in ${dir}`);
  process.exit(0);
}

const from = +(args.from || 0), to = Math.min(TOTAL, +(args.to || TOTAL));
const out = resolve(args.out || join(finalDir(game), `${game}.mp4`));
mkdirSync(dirname(out), { recursive: true });
const raw = join(WORK, 'compose-raw.mp4'), gameWav = args['game-audio'] ? resolve(args['game-audio']) : join(WORK, 'game-audio.wav');
writeWav(gameWav, AR, gameAudio());
const narr = join(WORK, 'narration.wav');
const ff = spawn('ffmpeg', ['-y', '-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s', `${W}x${H}`, '-r', String(FPS), '-i', '-',
  '-ss', String(from), '-t', String(to - from), '-i', narr, '-ss', String(from), '-t', String(to - from), '-i', gameWav,
  '-filter_complex', '[1:a]aresample=48000,pan=stereo|c0=c0|c1=c0[n];[2:a][n]amix=inputs=2:normalize=0:duration=longest[a]',
  '-map', '0:v', '-map', '[a]',
  '-c:v', 'libx264', '-preset', 'medium', '-crf', '18', '-pix_fmt', 'yuv420p', '-r', String(FPS),
  '-c:a', 'aac', '-b:a', '192k', '-ar', '48000', '-movflags', '+faststart', '-metadata', `title=${meta.title}: how to play`, raw],
  { stdio: ['pipe', 'inherit', 'inherit'] });
const ffDone = new Promise((r, j) => ff.on('close', (c) => (c === 0 ? r() : j(new Error(`ffmpeg encode exited ${c}`)))));
const nFrames = Math.round((to - from) * FPS);
const t0 = Date.now();
for (let k = 0; k < nFrames; k++) {
  const T = from + k / FPS;
  await render(T, srcs, state);
  const data = ctx.getImageData(0, 0, W, H).data;
  if (!ff.stdin.write(Buffer.from(data.buffer, data.byteOffset, data.byteLength))) await new Promise((r) => ff.stdin.once('drain', r));
  if (k % 600 === 0) console.log(`frame ${k}/${nFrames}  ${((Date.now() - t0) / 1000).toFixed(0)} s`);
}
ff.stdin.end();
await ffDone;
for (const s of Object.values(srcs)) s.close();
if (missingBoxes) console.log(`note: ${missingBoxes} overlay draws had no box for their target (the sidecar lacked it and no fallback box)`);

// two-pass loudness: measure, then apply with the measured values, the video copied
const stderr = spawnSync('ffmpeg', ['-v', 'info', '-i', raw, '-vn', '-af', 'loudnorm=I=-16:TP=-1.5:LRA=11:print_format=json', '-f', 'null', '-'], { encoding: 'utf8' }).stderr;
const js = JSON.parse(stderr.slice(stderr.lastIndexOf('{'), stderr.lastIndexOf('}') + 1));
const ln = `loudnorm=I=-16:TP=-1.5:LRA=11:measured_I=${js.input_i}:measured_TP=${js.input_tp}:measured_LRA=${js.input_lra}:measured_thresh=${js.input_thresh}:offset=${js.target_offset}:linear=true`;
run('ffmpeg', ['-y', '-v', 'error', '-i', raw, '-c:v', 'copy', '-af', ln, '-ar', '48000', '-c:a', 'aac', '-b:a', '192k', '-movflags', '+faststart', '-metadata', `title=${meta.title}: how to play`, out]);
rmSync(raw, { force: true }); if (!args['game-audio']) rmSync(gameWav, { force: true });
console.log(`wrote ${out}: ${(to - from).toFixed(1)} s, input loudness ${js.input_i} LUFS -> -16, in ${((Date.now() - t0) / 1000).toFixed(0)} s`);
