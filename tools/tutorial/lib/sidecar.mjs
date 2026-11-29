// A capture's sidecar: romdev's frame({op:'video'}) sidecar (format "romdev-video-sidecar" version 1, romdevtools
// AGENTS.md "Video recording"): the video's size, rate and first host frame, and per frame i its tracked targets' boxes
//   { video: { width, height, fps, frames, firstHostFrame }, frames: [ { i, t, hash, targets: { <name>: { x, y, w, h,
//     cx, cy, visible } } } ], marks: [...] }
// in the video's pixels (a box with no width or height counts as not visible). Frame i of the video is the cart's frame firstHostFrame + i (the frame numbers the script's
// clips and pad schedule use). A target that is not visible on a frame has no box there.
import { readFileSync } from 'node:fs';

/** @returns {{has:(name:string,frame:number)=>boolean,fps:number,width:number,height:number,firstFrame:number,frames:number,names:string[],marks:object[],box:(name:string,frame:number)=>number[]|null}} */
export function readSidecar(file) {
  const j = JSON.parse(readFileSync(file, 'utf8'));
  if (j.format !== 'romdev-video-sidecar' || j.version !== 1) throw new Error(`${file}: not a romdev video sidecar (version 1)`);
  const v = j.video || {};
  for (const k of ['fps', 'width', 'height', 'firstHostFrame']) if (!(v[k] > 0)) throw new Error(`${file}: video.${k} missing`);
  if (!Array.isArray(j.frames)) throw new Error(`${file}: no frames list`);
  const rows = new Map(), names = new Set();
  for (const f of j.frames) {
    if (!Number.isInteger(f.i)) throw new Error(`${file}: a frame row with no i`);
    const t = {};
    for (const [n, b] of Object.entries(f.targets || {})) {
      names.add(n);
      // (a hidden node watched through the screen.box field comes back as an empty box: no box there either)
      if (b && b.visible !== false && [b.x, b.y, b.w, b.h].every((x) => typeof x === 'number') && b.w > 0 && b.h > 0) t[n] = [b.x, b.y, b.w, b.h];
    }
    rows.set(f.i + v.firstHostFrame, t);
  }
  /** the target's box at a (fractional) cart frame: interpolated between the frames around it, else the nearest
   * frame within a few that has it */
  function box(name, frame) {
    const a = Math.floor(frame), b = a + 1, t = frame - a;
    const A = rows.get(a)?.[name], B = rows.get(b)?.[name];
    if (A && B) return A.map((x, i) => x + (B[i] - x) * t);
    if (A || B) return A || B;
    for (let d = 1; d <= 4; d++) { const c = rows.get(a - d)?.[name] || rows.get(b + d)?.[name]; if (c) return c; }
    return null;
  }
  /** whether the target has a box on exactly that cart frame */
  const has = (name, frame) => !!rows.get(Math.round(frame))?.[name];
  return { has, fps: v.fps, width: v.width, height: v.height, firstFrame: v.firstHostFrame, frames: j.frames.length, names: [...names], marks: j.marks || [], box };
}
