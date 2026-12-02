// Northlight Fair through romdev: what the table offers the seat to move (the debug fields nf.*), and a person's two
// ways of doing it: the pad (the cursor walked with the d-pad toward a lit target, then confirm) and the pointer (a tap
// on the target moves the cursor there, a tap on the target the cursor stands on plays it). Used by
// tests/northlightfair-play.mjs and tests/northlightfair-newcomer.mjs.
//
// The helpers are written for a bot (tests/lib/bot.mjs): NF_SRC is generator functions that run inside romdev's
// sandbox (input({op:'policy'}): a whole stretch of presses and looks in one request) or, for a pointer play, here (one
// input sequence a tap, its look in the same call). `F` is the latest look; `fl()` the nf.* fields as one object.
import { PAD_SRC } from './bot.mjs';

export const TG = { BAG: 0, BELL: 1, PASS: 2, STONE0: 3 };
export const KIND = ['draw', 'call', 'bid', 'pass'];
export const FLOW = { HOWTO: 0, PLAY: 1, SEASON: 2, RESULTS: 3 };
export const PHASE = { ACT: 0, DRAW: 1, BID: 2, OVER: 3 };
export const stoneTarget = (seat, slot) => TG.STONE0 + seat * 4 + slot;
export const kindOfTarget = (t, phase) => (t === TG.BAG ? 0 : t === TG.BELL ? 1 : t === TG.PASS ? 3 : t >= TG.STONE0 && phase === PHASE.BID ? 2 : -1);
export const lit = (f) => f.enabled.map((on, t) => (on ? t : -1)).filter((t) => t >= 0);

/* the nf.* fields of a look as one object (prefix dropped) */
export function fieldsOf(F) {
  const o = {};
  for (const k in F) if (k.startsWith('nf.')) o[k.slice(3)] = F[k];
  o.missing = F['cw.three.missing'] ?? 0;
  return o;
}
/* the debug fields the helpers read (one request) */
export async function nfFields(h) {
  return Object.keys(await h.state()).filter((k) => k.startsWith('nf.') || k.startsWith('bk.') || k.startsWith('shell.') || k === 'cw.three.missing' || k === 'cw.frame');
}

let F = null;
const fl = () => fieldsOf(F);
const xy = (f, t) => [f.target_px[2 * t], f.target_px[2 * t + 1]];
function* act(steps) { F = yield { steps }; return fl(); }
/* the old press: the button at +2 for 3 frames, the run to +frames */
function* press(button, frames = 14) { return yield* act(pressSteps(button, frames)); }

/* walk the cursor to `goal` with the d-pad (the way that brings it nearest on screen), then confirm. Returns the fields
 * after the confirm, or null when the cursor never got there. */
function* padTo(f, goal, { confirm = true } = {}) {
  for (let i = 0; i < 16 && f.cursor !== goal; i++) {
    const [gx, gy] = xy(f, goal), [cx, cy] = f.cursor >= 0 ? xy(f, f.cursor) : [gx - 1, gy];
    const dx = gx - cx, dy = gy - cy;
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const was = f.cursor;
    f = yield* press(order[0]);
    if (f.cursor === was && order[1]) f = yield* press(order[1]);
  }
  if (f.cursor !== goal) return null;
  return confirm ? yield* press('south', 24) : f;
}

/* tap a target with the pointer (canvas px scaled to the cart's pixels, A.k): down 3 frames, up, `frames` */
function* tap(f, t, frames = 14) {
  const [x, y] = xy(f, t);
  const px = Math.round(x * A.k), py = Math.round(y * A.k);
  return yield* act([{ pointer: { x: px, y: py, left: true }, frames: 3 }, { pointer: { x: px, y: py, left: false }, frames }]);
}
/* the pointer's play: tap to look (the cursor goes there), tap again to play */
function* pointTo(f, t) {
  if (f.cursor !== t) f = yield* tap(f, t);
  if (f.cursor !== t) return null;
  return yield* tap(f, t, 24);
}

/* wait (in spans of 40 frames) until a person is to move in play, the season card shows, or the match ends */
function* waitPerson(maxSpans = 80) {
  for (let i = 0; i < maxSpans; i++) {
    const f = fl();
    if (f.finished > 0 && f.flow === FLOW.RESULTS) return f;
    if (f.flow === FLOW.HOWTO || f.flow === FLOW.SEASON) return f;
    if (f.flow === FLOW.PLAY && !f.cpu_seat && (f.phase === PHASE.ACT || f.phase === PHASE.BID)) return f;
    yield* act([{ frames: 40 }]);
  }
  throw new Error('nobody handed the turn to a person');
}

/* the helpers' source for a bot (A, the gate's arguments, holds k: canvas px to the cart's pixels) */
export const NF_SRC = [
  PAD_SRC,
  `const TG = ${JSON.stringify(TG)}, KIND = ${JSON.stringify(KIND)}, FLOW = ${JSON.stringify(FLOW)}, PHASE = ${JSON.stringify(PHASE)};`,
  `const kindOfTarget = ${kindOfTarget}; const lit = ${lit}; ${fieldsOf}`,
  `let F = null; const fl = ${fl}; const xy = ${xy};`,
  act, press, padTo, tap, pointTo, waitPerson,
].join('\n');
