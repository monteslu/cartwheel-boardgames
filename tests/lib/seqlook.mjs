// A scripted gate's input in ranges: one input({op:'sequence'}) runs a plan's steps (pads, the pointer) and reads the
// debug fields in the same request, so a press and its look are ONE call (the old press helpers made three: now,
// timeline, state). A wait for the cart ("until it is my turn") is one sequence with stopWhen, checked every `every`
// frames as the old step-and-read loops did.
//
//   const L = looker(h, await fieldNames(h, 'ki.'), 'ki.');
//   let s = await L.run(pressSteps('south', 25));          // the look after: {cursor, turn, ...} (prefix taken off)
//   s = await L.run([{ frames: 6000 }], { field: 'ki.turn', equals: 0, every: 30 });
//   s = await L.run(tapSteps(x, y, 12));                    // a tap: pointer down 2 frames, up, `frames` more
//   L.raw                                                  // the last look with the full field names
//   L.frameCount                                           // the host's frame count after the last run
import { call } from './romdev.mjs';

/* a press: 2 frames released, 3 held, the rest released (the old helpers' timeline: held on at+2..at+4 of `frames`) */
export const pressSteps = (b, frames = 8, port = 0) => {
  const p = {};
  for (const x of (Array.isArray(b) ? b : [b])) p[x] = true;
  const on = [{}, {}, {}, {}].slice(0, port + 1);
  on[port] = p;
  return [{ frames: 2 }, { ports: on, frames: 3 }, { frames: frames - 5 }];
};
/* presses on a plan of absolute offsets: [[at, button], ...] over `frames` (the old timeline([tap(a+5,'down'), ...], a+frames)) */
export const planSteps = (plan, frames) => {
  const out = [];
  let t = 0;
  for (const [at, b, len = 3] of plan) {
    const p = {};
    for (const x of (Array.isArray(b) ? b : [b])) p[x] = true;
    if (at > t) out.push({ frames: at - t });
    out.push({ ports: [p], frames: len });
    t = at + len;
  }
  if (frames > t) out.push({ frames: frames - t });
  return out;
};
/* a tap: the pointer pressed for 2 frames, released, then `frames` more (the old pointer op, step 2, pointer op, step) */
export const tapSteps = (x, y, frames = 8) => [{ pointer: { x, y, left: true }, frames: 2 }, { pointer: { x, y, left: false }, frames }];

export function looker(h, fields, prefix = '') {
  const L = {
    raw: null, frameCount: null, stopped: null,
    async run(steps, stopWhen) {
      const n = steps.reduce((a, s) => a + s.frames, 0);
      const r = await call('input', {
        op: 'sequence', fields,
        steps: steps.map((s) => ({ input: { ports: s.ports || [{}], ...(s.pointer ? { pointer: s.pointer } : {}) }, frames: s.frames })),
        ...(stopWhen ? { stopWhen } : {}),
      }, h.session, { timeoutMs: 600000 + n * 3000 });
      L.raw = r.fields || {};
      L.frameCount = r.frameCount;
      L.stopped = r.stopped || null;
      return L.strip(L.raw);
    },
    /* the look with the prefix taken off (other fields keep their names) */
    strip(f) {
      const o = {};
      for (const [k, v] of Object.entries(f)) o[prefix && k.startsWith(prefix) ? k.slice(prefix.length) : k] = v;
      return o;
    },
    look() { return L.run([{ frames: 0 }]); },
  };
  return L;
}
