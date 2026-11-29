// A capture's sidecar: the screen box of each tracked target (a piece, a card, a HUD element) on every frame.
//
// The shape read here (a capture writes it next to its video):
//   { "fps": 60, "width": 1920, "height": 1080, "firstFrame": 1,
//     "frames": [ { "frame": 1, "targets": { "<name>": [x, y, w, h], ... } }, ... ] }
// firstFrame is the game frame of the video's first frame; "frame" is a game frame; boxes are in the video's pixels.
// A target missing on a frame is off screen or gone there.
import { readFileSync } from 'node:fs';

/** @returns {{fps:number,width:number,height:number,firstFrame:number,names:string[],box:(name:string,frame:number)=>number[]|null}} */
export function readSidecar(file) {
  const j = JSON.parse(readFileSync(file, 'utf8'));
  for (const k of ['fps', 'width', 'height', 'firstFrame']) if (!(j[k] > 0)) throw new Error(`${file}: no ${k}`);
  if (!Array.isArray(j.frames)) throw new Error(`${file}: no frames list`);
  const byFrame = new Map(), names = new Set();
  for (const f of j.frames) {
    if (!Number.isInteger(f.frame) || typeof f.targets !== 'object') throw new Error(`${file}: a frame entry needs frame and targets`);
    for (const [n, b] of Object.entries(f.targets)) {
      if (!Array.isArray(b) || b.length !== 4 || b.some((v) => typeof v !== 'number')) throw new Error(`${file}: frame ${f.frame} target ${n}: want [x, y, w, h]`);
      names.add(n);
    }
    byFrame.set(f.frame, f.targets);
  }
  /** the target's box at a (fractional) game frame: interpolated between the frames around it, else the nearest
   * frame within a few that has it */
  function box(name, frame) {
    const a = Math.floor(frame), b = a + 1, t = frame - a;
    const A = byFrame.get(a)?.[name], B = byFrame.get(b)?.[name];
    if (A && B) return A.map((v, i) => v + (B[i] - v) * t);
    if (A || B) return A || B;
    for (let d = 1; d <= 4; d++) { const c = byFrame.get(a - d)?.[name] || byFrame.get(b + d)?.[name]; if (c) return c; }
    return null;
  }
  return { fps: j.fps, width: j.width, height: j.height, firstFrame: j.firstFrame, names: [...names], box };
}
