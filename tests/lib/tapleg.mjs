// A bot that plays by the pointer, at two requests a pointer play: its pad play and its waiting run inside romdev
// (input({op:'policy'}), tests/lib/bot.mjs runBot), and each pointer play is one input sequence here with its look.
// (The policy op takes pads only in romdev 0.159.0; runLegs in bot.mjs runs a whole local leg a pointer play, about
// five requests; this runs the taps the bot asked for in one.)
//
// The bot's contract (its state in R, JSON): when its next play needs the pointer it sets
//   R.tap = { steps: [{pointer: {x, y, left}, frames}, ...], hovers?: [[x, y, frames?], ...], hoverFields?: [...] }
// and returns; the steps run here in one sequence, and the next policy leg starts on the look after them (its first
// look f). hovers (the pointer resting, no press) run before the steps, one sequence each, their hoverFields read into
// R.hovered (a list of {field: value}). The bot sets R.done when it has finished.
import { runBot } from './bot.mjs';
import { seq } from './ranges.mjs';

export async function runTapLegs(h, { src, args = {}, fields, R = {}, maxFrames = 400000, shotDir = null, maxLegs = 1000 }) {
  let calls = 0, legs = 0, last = null;
  for (; legs < maxLegs; legs++) {
    const r = await runBot(h, { src, args: { ...args, R }, fields, maxFrames, shotDir });
    calls += r.calls; R = r.result; last = r.fields;
    if (r.stopped && r.stopped.reason === 'maxFrames') throw new Error(`runTapLegs: a policy leg used its whole frame budget (${maxFrames})`);
    if (R.done) break;
    if (!R.tap) throw new Error(`runTapLegs: the bot stopped with neither R.done nor R.tap (${JSON.stringify(r.stopped)})`);
    if (R.tap.hovers) {
      R.hovered = [];
      for (const [x, y, frames = 6] of R.tap.hovers) {
        R.hovered.push((await seq(h, [{ pointer: { x, y, left: false }, frames }], { fields: R.tap.hoverFields })).fields);
        calls++;
      }
    }
    last = (await seq(h, R.tap.steps, { fields })).fields;
    calls++;
    R.tap = null;
  }
  if (!R.done) throw new Error(`runTapLegs: the bot did not finish in ${maxLegs} legs`);
  return { R, fields: last, calls, legs };
}
