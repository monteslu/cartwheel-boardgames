// Ranges for the scripted play gates (<game>-play.mjs, <game>-moves.mjs): every action a gate takes is ONE romdev
// request that moves the cart and reads its state in the same call (input({op:'sequence'}) with `fields`), and every
// wait is one request too (a sequence with stopWhen, or input({op:'policy'}) with a stop condition). Never a step and
// a read, never now() before a press (the old press helpers cost three calls a press, a click five).
//
//   const P = await player(h, { prefixes: ['game.', 'cw.three'], alias: { screen: 'shell.screen' } });
//   let s = await P.look();                       // the state now (a sequence of no frames)
//   s = await P.st();                             // the state after the last request (no request)
//   s = await P.taps([[5, 'down'], [20, 'south']], 50); // taps at frames from now, 50 frames in all
//   s = await P.press('south', 20);               // 3 frames released, 3 held, the rest released (the old timeline press)
//   s = await P.click(x, y, 16);                  // canvas px (1280 wide): down 2 frames, up, then `frames`
//   s = await P.hover(x, y, 4);                   // the pointer resting, no button
//   s = await P.idle(120);                        // frames with the pads released
//   s = await P.until('game.replay_done', 1, 18000); // frames until a field equals a value
//   s = await P.wait('(s) => s.turn === A.seat && !s.busy', { seat: 0 }, { every: 20, maxFrames: 9000 });
//   s = await P.bot(src, args, maxFrames);        // a generator bot (tests/lib/bot.mjs) on pads, one request
//
// The state is the cart's debug fields under `prefixes` with the prefix's first part cut ('game.turn' -> 'turn',
// 'cw.three.missing' -> 'three.missing'), plus each alias, plus `frame` (cw.frame). P.raw is the last raw look.
import { call } from './romdev.mjs';
import { runBot, PAD_SRC, fieldNames } from './bot.mjs';

export { PAD_SRC };

/** the state mapper's source (it runs here and in romdev's sandbox) */
function mapSrc(prefixes, alias) {
  return `(f) => { const o = {}; const P = ${JSON.stringify(prefixes)}, AL = ${JSON.stringify(alias)};
  for (const k in f) if (P.some((p) => k.startsWith(p))) o[k.slice(k.indexOf('.') + 1)] = f[k];
  for (const a in AL) o[a] = f[AL[a]];
  o.frame = f['cw.frame'];
  return o; }`;
}

export async function player(h, { prefixes, alias = {}, extra = [] } = {}) {
  const all = await fieldNames(h);
  const fields = [...new Set([...all.filter((k) => prefixes.some((p) => k.startsWith(p))), ...Object.values(alias), ...extra, 'cw.frame'])]
    .filter((k) => all.includes(k));
  const MAP = mapSrc(prefixes, alias);
  const map = (0, eval)(`(${MAP})`);
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const look = (f) => { P.raw = f; P.s = map(f); return P.s; };
  const P = {
    fields, map, k, raw: null, s: null,
    /** the state after the last request (no request; a look when there was none yet) */
    st() { return P.s ? Promise.resolve(P.s) : P.look(); },
    /** steps: [{ports?, pointer?, frames}] (a step without ports holds the pads released) */
    async seq(steps, { stopWhen = null, timeoutMs = 600000 } = {}) {
      const total = steps.reduce((n, s) => n + s.frames, 0);
      const r = await call('input', {
        op: 'sequence', fields, ...(stopWhen ? { stopWhen } : {}),
        steps: steps.map((s) => ({ input: { ports: s.ports || [{}], ...(s.pointer ? { pointer: s.pointer } : {}) }, frames: s.frames })),
      }, h.session, { timeoutMs: timeoutMs + total * 3000 });
      P.stopped = r.stopped;
      return look(r.fields);
    },
    look() { return P.seq([{ frames: 0 }]); },
    /** presses on frames relative to now, [[at, button], ...] (each held `held` frames), `to` frames in all (the old
     * timeline of taps at now + at) */
    taps(list, to, held = 3) {
      const steps = [];
      let t = 0;
      for (const [at, b] of list) { if (at > t) steps.push({ frames: at - t }); steps.push({ ports: [{ [b]: true }], frames: held }); t = at + held; }
      if (to > t) steps.push({ frames: to - t });
      return P.seq(steps);
    },
    idle(frames) { return P.seq([{ frames }]); },
    /** a press: `lead` frames released, `held` held, the rest of `frames` released */
    press(button, frames = 20, { lead = 3, held = 3, port = 0 } = {}) {
      const on = [{}, {}, {}, {}].slice(0, port + 1);
      on[port] = Object.fromEntries((Array.isArray(button) ? button : [button]).map((b) => [b, true]));
      return P.seq([{ frames: lead }, { ports: on, frames: held }, { frames: Math.max(0, frames - lead - held) }]);
    },
    /** a click at canvas point (x, y): the button down `down` frames, up, then `frames` */
    click(x, y, frames = 16, { right = false, down = 2 } = {}) {
      const px = Math.round(x * k), py = Math.round(y * k);
      return P.seq([{ pointer: { x: px, y: py, left: !right, right }, frames: down }, { pointer: { x: px, y: py, left: false, right: false }, frames }]);
    },
    hover(x, y, frames = 4) {
      return P.seq([{ pointer: { x: Math.round(x * k), y: Math.round(y * k), left: false, right: false }, frames }]);
    },
    /** frames until debug field `name` (its full name) equals a value, or meets cond ({atLeast} / {atMost}) */
    until(name, equals, maxFrames, cond = null) {
      return P.seq([{ frames: maxFrames }], { stopWhen: { field: name, ...(cond || { equals }) } });
    },
    /** pads released until `cond` (JS source of (s, A) => bool over the mapped state) holds; a look every `every` frames */
    async wait(cond, args = {}, { every = 6, maxFrames = 20000 } = {}) {
      const script = `(() => { const A = ${JSON.stringify(args)}; const map = ${MAP}; const cond = ${cond};
        return (f) => (cond(map(f), A) ? { stop: true } : { ports: [{}], hold: ${every} }); })()`;
      const r = await call('input', { op: 'policy', script, fields, maxFrames, timeoutMs: 2000 }, h.session, { timeoutMs: 600000 + maxFrames * 50 });
      P.waited = r.stopped;
      return look(r.fields);
    },
    /** a generator bot (tests/lib/bot.mjs: function* main(A, f, R); MAP(f) is the state) on pads, ONE request; its
     * `yield { shot: name }` writes <shotDir>/<name>.png. Returns {s, R, framesRun, stopped} */
    async bot(src, args = {}, maxFrames = 20000, { shotDir = null } = {}) {
      const r = await runBot(h, { src: `const MAP = ${MAP};\n${src}`, args, fields, maxFrames, shotDir });
      return { s: look(r.fields), R: r.result, framesRun: r.framesRun, stopped: r.stopped };
    },
  };
  return P;
}
