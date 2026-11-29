#!/usr/bin/env node
// Northlight Fair: frames of a cart through romdev, for looking at the table, the launcher art and the README's
// screenshot. One load, then each shot in turn: an input schedule (romdev input sequence steps) and a screenshot.
//
//   node games/northlightfair/tools/shot.mjs <cart.wasc> <outdir> [--size WxH] [--gl] [KEY=VALUE ...] <name>=<steps> ...
//
// <steps>: a frame count (idle frames), or a JSON list of romdev sequence steps ([{"input":{"ports":[{...}]},"frames":N}]),
// or until:<field>=<value>[,<max frames>] (idle until a debug field reaches the value or more, then 30 frames more).
// KEY=VALUE pairs go to the cart as the engine's env request before the first frame. ROMDEV_URL (the pool sets it per
// lane) or ROMDEV_PORT names the server (default 127.0.0.1:7331).
import { mkdirSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';

const args = process.argv.slice(2);
const pos = [], env = [], shots = [];
let size = '1920x1080', gl = false;
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--size') size = args[++i];
  else if (a === '--gl') gl = true;
  else if (/^[A-Z_][A-Z0-9_]*=/.test(a)) env.push(a);
  else if (/^[a-z0-9-]+=/.test(a)) { const k = a.indexOf('='); shots.push([a.slice(0, k), a.slice(k + 1)]); }
  else pos.push(a);
}
const [cart, outdir] = pos.map((p) => resolve(p));
if (!cart || !outdir || !shots.length) { console.error('usage: shot.mjs <cart.wasc> <outdir> [--size WxH] [--gl] [KEY=VALUE ...] <name>=<steps> ...'); process.exit(2); }
mkdirSync(outdir, { recursive: true });
const [w, h] = size.split('x').map(Number);
const BASE = process.env.ROMDEV_URL || `http://127.0.0.1:${process.env.ROMDEV_PORT || 7331}`;
const session = `nf-shot-${basename(cart, '.wasc')}-${process.pid}`;
async function call(tool, a) {
  const r = await fetch(`${BASE}/tool/${tool}`, { method: 'POST', headers: { 'Content-Type': 'application/json', 'x-romdev-session': session }, body: JSON.stringify(a) });
  const t = await r.text();
  let body;
  try { body = JSON.parse(t); } catch { body = t; }
  if (!r.ok || (body && body.isError)) throw new Error(`romdev ${tool}: ${t.slice(0, 400)}`);
  if (body && Array.isArray(body.content)) { const c = body.content.find((x) => x.type === 'text'); try { return JSON.parse(c.text); } catch { return c ? c.text : body; } }
  return body;
}
let code = 0;
try {
  const seeded = size === '1920x1080' ? { deterministicSeed: 1, deterministicStepMs: 1000 / 60 } : {};
  const load = { platform: 'wasmcart', path: cart, ...seeded, gpuPower: 'low-power', wgpu: !gl, preferredSize: { width: w, height: h } };
  if (env.length) load.firstCommand = `env ${env.join(' ')}`;
  const loaded = await call('loadMedia', load);
  console.log(`loaded on ${loaded.gpu}`);
  for (const [name, spec] of shots) {
    if (/^\d+$/.test(spec)) {
      let n = +spec;
      while (n > 0) { const k = Math.min(n, 600); await call('frame', { op: 'step', frames: k }); n -= k; }
    } else if (spec.startsWith('until:')) {
      const [cond, max] = spec.slice(6).split(',');
      const [field, v] = cond.split('=');
      let left = +(max || 60000), done = false;
      while (left > 0 && !done) {
        await call('frame', { op: 'step', frames: 20 });
        left -= 20;
        const r = await call('wasm', { op: 'read', name: field });
        const val = r && typeof r === 'object' ? (r.value ?? (Array.isArray(r.values) ? r.values[0] : r.decoded)) : r;
        done = +val >= +v;
      }
      if (!done) { console.error(`${name}: ${field} never reached ${v}`); code = 1; }
      if (!/,0$/.test(spec)) await call('frame', { op: 'step', frames: 30 });
    } else await call('input', { op: 'sequence', steps: JSON.parse(spec) });
    const out = join(outdir, `${name}.png`);
    const s = await call('frame', { op: 'screenshot', path: out });
    console.log(`${out}: ${s.width}x${s.height}`);
  }
} finally {
  await call('host', { op: 'shutdown' }).catch(() => {});
}
process.exit(code);
