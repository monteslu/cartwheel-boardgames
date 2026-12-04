#!/usr/bin/env node
// art-shots.mjs: every frame a game's launcher art needs, through romdev, in one run (one GPU job): each entry of the
// plan loads a cart once and may take several frames from it (a staged cover and an icon from the same table).
//
//   node scripts/art-shots.mjs <plan.mjs | plan.json> [name ...]     (names: only those entries)
//
// A plan is a list of entries (a .mjs plan's default export, or JSON):
//   { name, cart, size: '3840x2160', gl, seeded: <seed>, env: {K: V}, steps: [...], stop: {field, equals, every},
//     frames: N, pause: true, shots: [{ name, env: {K: V}, frames: 20 }] }
// The cart loads at `size` (a player's host size: the cart's render scale follows it; seeded: a deterministic seed,
// as the gates load), `env` goes to the engine's env request (the game reads it from frame 2), then `steps` run as
// ONE romdev input sequence (each step {frames, ports: [{south: true}], pointer}; scripts/art-plan-lib.mjs builds presses), then
// `frames` more in one step. `pause` pauses the game's tree (the scene still draws, so a staged camera still moves).
// Each shot runs its own `steps` (a person's turn shown move by move from one load), sends its env (BK_COVER for a staged cover, bk_shell.h; or `cover: {node, eye: [dx, dy, dz],
// at: [dx, dy, dz], fov, range, blur}`, the camera placed relative to that node, found by the end of its path in the
// tree wherever the game put it this time), steps its frames and writes
// out/art/<game>/<entry name>[-<shot name>].png. ROMDEV_URL (the pool sets it per lane) or ROMDEV_PORT names the server.
// ART_TEXTS=1 also turns the kit's text audit on (BK_CONTRAST_AUDIT, bk_audit.h: it draws nothing different) and writes
// each frame's texts, their boxes as shares of the frame, beside it as <frame>.png.texts.json, and the same moment with
// the HUD hidden (BK_NO_HUD, the tree paused so nothing else moves) as <frame>.png.nohud.png, for scripts/shot-crops.mjs
// (no screenshot cut may cross a text or a piece of the HUD).
import { request as httpRequest } from 'node:http';
import { mkdirSync, writeFileSync, readFileSync } from 'node:fs';
import { resolve, dirname, basename, join } from 'node:path';
import { pathToFileURL, fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
/* a node's world position by the end of its path (the tree reply's positions are local: the parents' are added) */
function findNode(tree, suffix) {
  let hit = null;
  const walk = (n, path, at) => {
    const p = n.position ? at.map((v, k) => v + n.position[k]) : at;
    const full = `${path}/${n.name}`;
    if (!hit && (full === suffix || full.endsWith(`/${suffix}`))) hit = p;
    for (const c of n.children || []) walk(c, full, p);
  };
  walk(tree, '', [0, 0, 0]);
  return hit;
}
  const [planPath, ...only] = process.argv.slice(2);
  if (!planPath) { console.error('usage: art-shots.mjs <plan.mjs | plan.json> [name ...]'); process.exit(2); }
  const plan = planPath.endsWith('.json') ? JSON.parse(readFileSync(planPath, 'utf8')) : (await import(pathToFileURL(resolve(planPath)).href)).default;
  const game = plan.game || basename(dirname(dirname(resolve(planPath))));
  const outDir = join(ROOT, 'out', 'art', game);
  mkdirSync(outDir, { recursive: true });
  const ROMDEV = new URL(process.env.ROMDEV_URL || `http://127.0.0.1:${process.env.ROMDEV_PORT || 7331}`);
  const post = (session, tool, a) => new Promise((ok, fail) => {
    const body = JSON.stringify(a);
    const req = httpRequest({ host: ROMDEV.hostname, port: +ROMDEV.port || 80, path: `/tool/${tool}`, method: 'POST', agent: false,
      headers: { 'Content-Type': 'application/json', 'Content-Length': Buffer.byteLength(body), 'x-romdev-session': session, 'x-romdev-agent': 'cartwheel-art-shots' } }, (res) => {
      let text = ''; res.setEncoding('utf8'); res.on('data', (c) => { text += c; }); res.on('end', () => ok({ ok: res.statusCode < 300, text }));
    });
    req.setTimeout(900000, () => req.destroy(new Error(`romdev ${tool}: no reply in 900 s`)));
    req.on('error', fail); req.end(body);
  });
  const call = async (session, tool, a) => {
    const res = await post(session, tool, a);
    let b; try { b = JSON.parse(res.text); } catch { b = res.text; }
    if (!res.ok || (b && b.isError)) throw new Error(`romdev ${tool}: ${typeof b === 'string' ? b : JSON.stringify(b).slice(0, 1500)}`);
    if (b && Array.isArray(b.content)) { const t = b.content.find((c) => c.type === 'text'); try { return JSON.parse(t.text); } catch { return t ? t.text : b; } }
    return b;
  };
  const quote = (v) => (/^[^\s"\\()]+$/.test(v) ? v : `"${v.replace(/[\\"]/g, (c) => '\\' + c)}"`);
  const envReq = (env) => 'env ' + Object.entries(env).map(([k, v]) => `${k}=${quote(String(v))}`).join(' ');
  const command = async (session, text) => {
    const r = await call(session, 'wasm', { op: 'command', text });
    const reply = r && typeof r === 'object' && 'reply' in r ? r.reply : r;
    if (reply && typeof reply === 'object' && reply.error) throw new Error(`request "${text.slice(0, 80)}": ${reply.error}`);
    return reply;
  };
  const sequence = (session, steps, stop) => call(session, 'input', { op: 'sequence',
    steps: steps.map((s) => ({ input: { ports: s.ports || [{}], ...(s.pointer ? { pointer: s.pointer } : {}) }, frames: s.frames })), ...(stop ? { stopWhen: stop } : {}) });
  let fails = 0;
  for (const [i, e] of plan.entries.entries()) {
    if (only.length && !only.includes(e.name)) continue;
    const session = `art-${game}-${e.name}-${process.pid}-${i}`;
    const [w, h] = (e.size || '1920x1080').split('x').map(Number);
    let loaded = false;
    try {
      const r = await call(session, 'loadMedia', { platform: 'wasmcart', path: join(ROOT, 'build', 'cart-wgpu', 'carts', e.cart), preferredSize: { width: w, height: h },
        ...(e.seeded ? { deterministicSeed: e.seeded } : {}), ...(process.env.CW_GPU_POWER ? { gpuPower: process.env.CW_GPU_POWER } : {}), ...(e.gl ? { wgpu: false } : {}) });
      loaded = true;
      // always an env request at the start: a switch the game reads before the first request (BK_COVER, every frame) could
      // not be set later in the run (the engine's late-env check, src/core/env.c)
      await command(session, envReq({ ART_SHOTS: '1', ...(process.env.ART_TEXTS === '1' ? { BK_CONTRAST_AUDIT: '1' } : {}), ...(e.env || {}) }));
      if (e.steps && e.steps.length) await sequence(session, e.steps, e.stop);
      if (e.frames) await call(session, 'frame', { op: 'step', frames: e.frames });
      if (e.tree) writeFileSync(join(outDir, `${e.name}.tree.json`), JSON.stringify(await command(session, 'tree')));
      if (e.pause) await command(session, 'tree_pause 1');
      let tree = null;
      for (const s of e.shots || [{}]) {
        if (s.env) await command(session, envReq(s.env));
        if (s.steps && s.steps.length) await sequence(session, s.steps);
        if (s.cover) {
          if (!tree) tree = await command(session, 'tree');
          const p = findNode(tree, s.cover.node);
          if (!p) throw new Error(`shot ${s.name}: no node ${s.cover.node} in the tree`);
          const c = s.cover, add = (d) => p.map((v, k) => +(v + (d ? d[k] : 0)).toFixed(3));
          await command(session, envReq({ BK_COVER: [...add(c.eye), ...add(c.at), c.fov || 30, c.range || 1, c.blur ?? 10].join(',') }));
        }
        if (s.frames !== 0) await call(session, 'frame', { op: 'step', frames: s.frames || 20 }); // 0: the frame the steps ended on (a button still held)
        const p = join(outDir, `${e.name}${s.name ? '-' + s.name : ''}.png`);
        mkdirSync(dirname(p), { recursive: true });
        await call(session, 'frame', { op: 'screenshot', path: p });
        if (process.env.ART_TEXTS === '1') { /* the audit of the frame just drawn (rewritten every window pass; no step since the shot) */
          const r = await call(session, 'wasm', { op: 'read', name: 'bk.contrast' });
          let v = r && (r.value ?? r.values ?? r.decoded ?? r);
          if (Array.isArray(v)) v = Buffer.from(v).toString('utf8');
          else if (v && typeof v === 'object' && typeof v.hex === 'string') v = Buffer.from(v.hex, 'hex').toString('utf8');
          else if (v && typeof v === 'object') v = v.text ?? v.string ?? JSON.stringify(v);
          v = String(v);
          if (/^[0-9a-f]+$/i.test(v) && v.length % 2 === 0) v = Buffer.from(v, 'hex').toString('utf8');
          const z = v.indexOf('\0');
          const texts = JSON.parse(z >= 0 ? v.slice(0, z) : v);
          if (!Array.isArray(texts.texts)) throw new Error(`${p}: no text audit (BK_CONTRAST_AUDIT)`);
          writeFileSync(p + '.texts.json', JSON.stringify(texts));
          if (!e.pause) await command(session, 'tree_pause 1');
          await command(session, envReq({ BK_NO_HUD: '1' }));
          await call(session, 'frame', { op: 'step', frames: 2 });
          await call(session, 'frame', { op: 'screenshot', path: p + '.nohud.png' });
          await command(session, envReq({ BK_NO_HUD: '0' }));
          await call(session, 'frame', { op: 'step', frames: 2 });
          if (!e.pause) await command(session, 'tree_pause 0');
        }
        console.log(`${p}: ${e.cart} on ${(r && r.gpu) || 'romdev'}, ${e.size || '1920x1080'}`);
      }
    } catch (err) { fails++; console.log(`FAIL ${game} ${e.name}: ${err.message}`); }
    finally { if (loaded) await call(session, 'host', { op: 'shutdown' }).catch(() => {}); }
  }
  process.exit(fails ? 1 : 0);
