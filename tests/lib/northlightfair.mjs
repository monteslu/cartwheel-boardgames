// Northlight Fair through romdev: what the table offers the seat to move (the debug fields nf.*), and a person's two
// ways of doing it: the pad (the cursor walked with the d-pad toward a lit target, then confirm) and the pointer (a tap
// on the target moves the cursor there, a tap on the target the cursor stands on plays it). Used by
// tests/northlightfair-play.mjs and tests/northlightfair-newcomer.mjs.
import { call } from './romdev.mjs';

export const TG = { BAG: 0, BELL: 1, PASS: 2, STONE0: 3 };
export const KIND = ['draw', 'call', 'bid', 'pass'];
export const FLOW = { HOWTO: 0, PLAY: 1, SEASON: 2, RESULTS: 3 };
export const PHASE = { ACT: 0, DRAW: 1, BID: 2, OVER: 3 };
export const stoneTarget = (seat, slot) => TG.STONE0 + seat * 4 + slot;
export const kindOfTarget = (t, phase) => (t === TG.BAG ? 0 : t === TG.BELL ? 1 : t === TG.PASS ? 3 : t >= TG.STONE0 && phase === PHASE.BID ? 2 : -1);

/* the nf.* fields as one object (prefix dropped) */
export async function fields(h) {
  const s = await h.state();
  const o = {};
  for (const [k, v] of Object.entries(s)) if (k.startsWith('nf.')) o[k.slice(3)] = v;
  o.missing = s['cw.three.missing'] ?? 0;
  return o;
}

export const lit = (f) => f.enabled.map((on, t) => (on ? t : -1)).filter((t) => t >= 0);
const xy = (f, t) => [f.target_px[2 * t], f.target_px[2 * t + 1]];

const tapB = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });
export async function press(h, button, frames = 14) {
  const at = await h.now();
  await h.timeline([tapB(at + 2, button)], at + frames);
  return fields(h);
}

/* walk the cursor to `goal` with the d-pad (the way that brings it nearest on screen), then confirm. Returns the fields
 * after the confirm, or null when the cursor never got there. */
export async function padTo(h, f, goal, { confirm = true } = {}) {
  for (let i = 0; i < 16 && f.cursor !== goal; i++) {
    const [gx, gy] = xy(f, goal), [cx, cy] = f.cursor >= 0 ? xy(f, f.cursor) : [gx - 1, gy];
    const dx = gx - cx, dy = gy - cy;
    const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
    const was = f.cursor;
    f = await press(h, order[0]);
    if (f.cursor === was && order[1]) f = await press(h, order[1]);
  }
  if (f.cursor !== goal) return null;
  return confirm ? press(h, 'south', 24) : f;
}

/* tap a target with the pointer (canvas px scaled to the cart's pixels) */
export async function tap(h, f, t, frames = 14) {
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const [x, y] = xy(f, t);
  const px = Math.round(x * k), py = Math.round(y * k);
  await call('input', { op: 'pointer', x: px, y: py, left: true, right: false }, h.session);
  await h.step(3);
  await call('input', { op: 'pointer', x: px, y: py, left: false, right: false }, h.session);
  await h.step(frames);
  return fields(h);
}
/* the pointer's play: tap to look (the cursor goes there), tap again to play */
export async function pointTo(h, f, t) {
  const moves = f.moves;
  if (f.cursor !== t) f = await tap(h, f, t);
  if (f.cursor !== t) return null;
  f = await tap(h, f, t, 24);
  void moves;
  return f;
}

/* wait (in spans, never a frame a call) until a person is to move in play, the season card shows, or the match ends */
export async function waitPerson(h, maxSpans = 80) {
  for (let i = 0; i < maxSpans; i++) {
    const f = await fields(h);
    if (f.finished > 0 && f.flow === FLOW.RESULTS) return f;
    if (f.flow === FLOW.HOWTO || f.flow === FLOW.SEASON) return f;
    if (f.flow === FLOW.PLAY && !f.cpu_seat && (f.phase === PHASE.ACT || f.phase === PHASE.BID)) return f;
    await h.step(40);
  }
  throw new Error('nobody handed the turn to a person');
}
