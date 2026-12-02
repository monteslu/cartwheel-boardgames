// Hoardwake played through romdev on GL and WebGPU: the title's pages, a newcomer's whole game on a pad alone, every
// kind of move through the pad AND the pointer, and a replay of the match from its own recording.
//
//   node tests/hoardwake-play.mjs [--gpu gl|webgpu|gl,webgpu] [--part title,newcomer,moves] [--out out/hoardwake]
//
// title:    "How to play" and "Credits" open their pages from the title and back returns (no test switch: the title
//           stays); CONTROL: with no seats switch no match starts.
// newcomer: one person on a pad against one Easy CPU (every deck also holds a Smoke Pouch, a Cleanser and a Rope Ladder
//           and every burglar starts with 7 gold: HOARDWAKE_TEST_KIT, so rune steps, removals and shops come up early).
//           The bot reads only what the table offers (hoardwake.target_*: the lit cards, rooms and plates, and where they
//           sit) and the cursor the game placed; it walks the cursor with the d-pad the way it hops and confirms. It
//           plays each kind of move it has not played yet when the table offers it, walks toward a shop while it has not
//           shopped (the rooms on the board), and otherwise takes what the cursor starts on (the table's suggestion).
//           Pass: the match ends with a legal winner, the person played every kind of move (buy, fight, device, reserve,
//           the rat, walk, rune step, take a treasure, shop, remove, done removing, end the turn: hoardwake.kinds, the
//           game's record of what the person played), and each play changed the rules state as it should. CONTROL:
//           HOARDWAKE_TEST_HIDE_SHOP (the rules allow shopping, the table never offers it to a person): shopping is
//           never played.
// moves:    two hot seats with the test kit; each kind of move is played at least once through the pad and once
//           through the pointer (tap a target: the cursor goes there; tap it again: it plays), with the same state
//           checks; then `replay` must reach the same state and input hash. CONTROL: the replay with the pointer left out
//           of the recording (CW_TEST_POINTER_UNRECORDED=1) must differ.
// GL and WebGPU must agree: the newcomer game ends in the same state hash on both.
// d-pad bounce: over every press of the pad parts no way sends the cursor back and forth between two targets, and the
// walk never hops straight back (with a made-up bounce as the control that must be counted).
// Pictures: <out>/<gpu>-<name>.png. Each run takes the GPU lock (tools/with-gpu-suite.mjs) unless already inside one.
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';
import { tipHover } from './lib/tiphover.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'hoardwake-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/hoardwake'));
const PARTS = opt('--part', 'title,newcomer,moves').split(',');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
const tap = (frame, button, len = 3) => ({ frame, buttons: [button], until: frame + len });

/* move kinds (rules.h M_*) and the table's targets (game.h TG_*, PL_*, UI_*) */
const M = { BUY: 1, FIGHT: 2, DEVICE: 3, RESERVE: 4, RAT: 5, GO: 6, RUNE: 7, TAKE: 8, SHOP: 9, TRASH: 10, TRASH_DONE: 11, END: 12 };
const NAME = Object.fromEntries(Object.entries(M).map(([k, v]) => [v, k.toLowerCase()]));
const TG = { ROW: 0, RES: 1, ROOM: 2, PLATE: 3, TRASH: 4 };
const UI = { ACT: 1, TRASH: 2 };
const C_SELLSWORD = 4, C_CLATTER = 1, OUTSIDE = 29;
/* the rarest first: a kind that comes up seldom is taken whenever it is offered */
const PREFER = [M.SHOP, M.DEVICE, M.RAT, M.RUNE, M.TAKE, M.FIGHT, M.TRASH, M.TRASH_DONE, M.RESERVE, M.BUY];
const ALL = Object.values(M);

/* the warren as the board shows it (the game's own data), for walking toward a shop */
const W = readFileSync(join(ROOT, 'games/hoardwake/src/warren.c'), 'utf8');
const SHOPS = [...W.matchAll(/\[(\d+)\] = \{ "[^"]+", [\d.]+f, [\d.]+f, RM_SHOP/g)].map((m) => +m[1]);
const EDGES = [...W.matchAll(/\{ (\d+|HW_OUTSIDE), (\d+|HW_OUTSIDE), (\d), (\d), (\d), (\d) \}/g)]
  .map((m) => ({ a: m[1] === 'HW_OUTSIDE' ? 29 : +m[1], b: m[2] === 'HW_OUTSIDE' ? 29 : +m[2], cost: +m[3] + +m[4], locked: +m[5], oneway: +m[6] }));
function distTo(goals) {
  const d = new Array(30).fill(999);
  for (const g of goals) d[g] = 0;
  for (let k = 0; k < 40; k++)
    for (const e of EDGES) {
      if (e.locked) continue;
      if (d[e.b] + e.cost < d[e.a]) d[e.a] = d[e.b] + e.cost; /* a to b walked */
      if (!e.oneway && d[e.a] + e.cost < d[e.b]) d[e.b] = d[e.a] + e.cost;
    }
  return d;
}
const TO_SHOP = distTo(SHOPS);
if (SHOPS.length !== 2 || EDGES.length < 40) throw new Error(`hoardwake-play: read ${SHOPS.length} shops, ${EDGES.length} tunnels`);

async function titlePages(gpu) {
  const h = await openCart('hoardwake', { gpu, seed: 1, tag: `${gpu}-title` });
  const sh = async () => { const s = await h.state(); return { screen: s['shell.screen'], page: s['shell.page'], matches: s['hoardwake.matches'] }; };
  try {
    await h.step(40);
    let t = await sh();
    check(t.screen === 1, `${gpu}: the title shows with no test switch (screen ${t.screen})`);
    const a0 = await h.now();
    await h.timeline([tap(a0 + 5, 'down'), tap(a0 + 20, 'south')], a0 + 50);
    t = await sh();
    check(t.screen === 6 && t.page === 0, `${gpu}: How to play opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-how-to-play.png`));
    const a1 = await h.now();
    await h.timeline([tap(a1 + 5, 'east'), tap(a1 + 25, 'down'), tap(a1 + 40, 'south')], a1 + 70);
    t = await sh();
    check(t.screen === 6 && t.page === 1, `${gpu}: Credits opens its page (screen ${t.screen}, page ${t.page})`);
    await h.shot(join(OUT, `${gpu}-0-credits.png`));
    const a2 = await h.now();
    await h.timeline([tap(a2 + 5, 'east')], a2 + 30);
    await h.step(200);
    t = await sh();
    check(t.screen === 1 && !t.matches, `CONTROL ${gpu}: with no seats switch the title stays and no match starts (screen ${t.screen}, matches ${t.matches}): caught`);
  } finally {
    await h.close();
  }
}

/* one table driven by a bot; inputs: the inputs it may use ('pad', 'pointer') */
async function drive(gpu, { tag, env, inputs, maxDecisions = 1500, shots = true, control = '', keep = false, checks = true }) {
  const h = await openCart('hoardwake', { gpu, seed: 1, tag: `${gpu}-${tag}${control ? '-control' : ''}` });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('hoardwake.')) o[k.slice(10)] = v; return o; };
  const shot = async (name) => { if (shots && !control) await h.shot(join(OUT, `${gpu}-${tag}-${name}.png`)); };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const settle = async (limit = 9000) => {
    let s = await st();
    for (let n = 0; n < limit && !s.ready && !s.over; n += 30) { await h.step(30); s = await st(); }
    return s;
  };
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons: Array.isArray(button) ? button : [button], until: at + 5 }], at + frames); };
  const tapAt = async (i, frames = 8) => {
    const px = (await st()).target_px;
    const x = Math.round(px[2 * i] * k), y = Math.round(px[2 * i + 1] * k);
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(frames);
  };
  /* every d-pad press the walks made: [from, way, to] (the cursor before and after), for the bounce checks */
  const hops = [];
  const walk = async (i) => {
    for (let n = 0; n < 30; n++) {
      const s = await st();
      if (s.cursor === i) return true;
      const px = s.target_px, c = s.cursor;
      if (c < 0) { await press('right'); continue; }
      const dx = px[2 * i] - px[2 * c], dy = px[2 * i + 1] - px[2 * c + 1];
      const h1 = dx > 0 ? 'right' : 'left', v1 = dy > 0 ? 'down' : 'up';
      const ax = Math.abs(dx), ay = Math.abs(dy), diag = Math.min(ax, ay) > 0.4 * Math.max(ax, ay);
      const order = diag ? [[h1, v1], ax >= ay ? h1 : v1, ax >= ay ? v1 : h1] : ax >= ay ? [h1, [h1, v1], v1] : [v1, [v1, h1], h1];
      const dist = (q) => Math.hypot(q.target_px[2 * i] - q.target_px[2 * q.cursor], q.target_px[2 * i + 1] - q.target_px[2 * q.cursor + 1]);
      const d0 = dist(s);
      let from = c;
      for (const way of order) {
        await press(way);
        const q = await st();
        hops.push([from, [].concat(way).join('+'), q.cursor]);
        from = q.cursor;
        if (q.cursor === i || (q.cursor >= 0 && dist(q) < d0)) break;
      }
    }
    return (await st()).cursor === i;
  };
  let stuck = 0;
  const pick = async (i, input) => {
    if (input === 'pointer') { await tapAt(i); if ((await st()).cursor === i) await tapAt(i); return true; }
    if (!(await walk(i))) {
      stuck++;
      if (process.env.CW_HW_PLAY_DEBUG) { const d = await st(); console.log(`  walk to ${i} failed: cursor ${d.cursor}, mode ${d.mode}, targets ${JSON.stringify(Array.from({ length: d.targets }, (_, j) => [d.target_kind[j], d.target_value[j], d.target_move[j], d.target_on[j], d.target_px[2 * j], d.target_px[2 * j + 1]]))}`); await h.shot(join(OUT, `stuck-${stuck}.png`)); }
      return false;
    }
    await press('south');
    return true;
  };
  const used = Object.fromEntries(inputs.map((x) => [x, new Set()]));
  const wanted = (kind) => inputs.filter((x) => !used[x].has(kind));
  const targets = (s) => Array.from({ length: s.targets }, (_, i) => ({ i, kind: s.target_kind[i], value: s.target_value[i], move: s.target_move[i], on: !!s.target_on[i] }));
  let wrong = 0, hash = 0;
  const verify = (kind, before, after) => {
    const p = before.turn;
    let ok = after.decisions === before.decisions + 1 && (after.kinds & (1 << kind)) !== 0;
    if (kind === M.BUY || kind === M.RESERVE) ok &&= after.owned[p] === before.owned[p] + 1;
    if (kind === M.FIGHT || kind === M.RAT) ok &&= after.gold[p] > before.gold[p];
    if (kind === M.DEVICE) ok &&= after.skill < before.skill || after.turn !== before.turn;
    if (kind === M.GO || kind === M.RUNE) ok &&= after.room[p] !== before.room[p];
    if (kind === M.TAKE) ok &&= after.carried[p] > before.carried[p];
    if (kind === M.SHOP) ok &&= after.goods[p] === before.goods[p] + 1 && after.gold[p] === before.gold[p] - 7;
    if (kind === M.TRASH) ok &&= after.owned[p] === before.owned[p] - 1;
    if (kind === M.END) ok &&= after.turns > before.turns || after.over || !after.ready;
    if (!ok) { wrong++; console.log(`  ${NAME[kind]} did not change the state as it should (decisions ${before.decisions} to ${after.decisions}, room ${before.room[p]} to ${after.room[p]}, owned ${before.owned[p]} to ${after.owned[p]}, gold ${before.gold[p]} to ${after.gold[p]}, goods ${before.goods[p]} to ${after.goods[p]})`); }
  };
  let turnIx = 0;
  try {
    await h.command(`env ${env}${control ? ` ${control}` : ''}`);
    await h.step(120);
    let s = await settle();
    if (s.help) { await press('south', 20); s = await settle(); }
    check(s.help === 0 && (s.mode === UI.ACT || s.mode === UI.TRASH), `${gpu} ${tag}: the match is open, the card closed (mode ${s.mode})`);
    await shot('1-start');
    if (inputs.includes('pointer') && checks && !control) await tipHover(h, check, `${gpu} ${tag}: the dragon's panel`, 0.13, 0.715);
    let shotRoom = false, shotMid = false;
    for (let d = 0; d < maxDecisions && !s.over; d++) {
      s = await settle();
      if (s.over) break;
      const input = inputs[turnIx++ % inputs.length];
      const ts = targets(s), on = ts.filter((t) => t.on);
      const p = s.turn;
      let choice = null, kind = 0;
      for (const want of PREFER) {
        if (!wanted(want).includes(input)) continue;
        let cands = on.filter((x) => x.move === want);
        if (want === M.RESERVE) cands.sort((a, b) => (b.value === C_SELLSWORD) - (a.value === C_SELLSWORD));
        if (want === M.TRASH) cands.sort((a, b) => (b.value === C_CLATTER) - (a.value === C_CLATTER));
        if (want === M.TRASH_DONE && wanted(M.TRASH).includes(input) && on.some((x) => x.move === M.TRASH)) continue;
        if (cands.length) { choice = cands[0]; kind = want; break; }
      }
      /* still to shop: walk toward the nearest shop */
      if (!choice && s.mode === UI.ACT && wanted(M.SHOP).length && s.gold[p] >= 7) {
        const here = TO_SHOP[s.room[p]];
        const step = on.filter((x) => x.kind === TG.ROOM && TO_SHOP[x.value] < here).sort((a, b) => TO_SHOP[a.value] - TO_SHOP[b.value])[0];
        if (step) choice = step, kind = step.move;
      }
      /* still to fight: swords from the reserve */
      if (!choice && wanted(M.FIGHT).includes(input)) { const r = on.find((x) => x.move === M.RESERVE && x.value === C_SELLSWORD); if (r) choice = r, kind = M.RESERVE; }
      if (!choice && wanted(M.GO).includes(input)) { const g = on.find((x) => x.move === M.GO && x.value !== OUTSIDE); if (g) choice = g, kind = M.GO; }
      if (!choice) { /* the table's suggestion: where the cursor stands */
        choice = ts[s.cursor] && ts[s.cursor].on ? ts[s.cursor] : on[0];
        kind = choice ? choice.move : 0;
        /* not out of the warren (nor loaded with a treasure) while kinds of move are still to be played */
        const left = ALL.filter((kk) => kk !== M.END && kk !== M.TAKE && wanted(kk).includes(input));
        const leaving = (t) => t.move === M.TAKE || (t.kind === TG.ROOM && t.value === OUTSIDE);
        if (choice && left.length && leaving(choice)) {
          choice = on.find((t) => !leaving(t) && t.move === M.END) || on.find((t) => !leaving(t)) || choice;
          kind = choice.move;
        }
      }
      if (!choice) { check(false, `${gpu} ${tag}: nothing to choose (mode ${s.mode})`); break; }
      const before = s;
      if (!shotRoom && choice.kind === TG.ROOM && input === 'pad' && !control) {
        await walk(choice.i);
        await shot('2-room');
        shotRoom = true;
      }
      await pick(choice.i, input);
      s = await st();
      if (kind && s.decisions === before.decisions + 1) {
        verify(kind, before, s);
        used[input].add(kind);
        stuck = 0;
      } else if (kind) {
        stuck++;
        if (process.env.CW_HW_PLAY_DEBUG) { console.log(`  ${NAME[kind]} not played: target ${choice.i} kind ${choice.kind} value ${choice.value}, cursor ${s.cursor}, mode ${s.mode}, ready ${s.ready}`); await h.shot(join(OUT, `noplay-${stuck}.png`)); }
        if (stuck > 25) { check(false, `${gpu} ${tag}: presses keep failing to play (${NAME[kind]})`); break; }
      }
      if (!shotMid && s.turns >= 14 && !control) { await shot('3-mid'); shotMid = true; }
    }
    s = checks ? await settle(40000) : await st();
    hash = s.hash;
    await shot('4-end');
    const missing = (x) => ALL.filter((kk) => !used[x].has(kk)).map((kk) => NAME[kk]);
    if (checks && !control && inputs.includes('pad')) hopChecks(gpu, tag, hops);
    if (!checks) { /* a short run for a replay control */ } else if (control) {
      check(!used[inputs[0]].has(M.SHOP), `CONTROL ${gpu} ${tag}: with the shops hidden, shopping is never played (played: ${[...used[inputs[0]]].map((x) => NAME[x]).join(' ')}): caught`);
    } else {
      check(s.over === 1 && s.winner >= 0, `${gpu} ${tag}: the match ends with a legal winner (over ${s.over}, winner ${s.winner}, turns ${s.turns}, scores ${s.score.slice(0, 2).join(' ')})`);
      for (const x of inputs) check(missing(x).length === 0, `${gpu} ${tag}: every kind of move played through the ${x} (missing: ${missing(x).join(' ') || 'none'})`);
      check(wrong === 0, `${gpu} ${tag}: every play changed the rules state as it should (${wrong} wrong)`);
    }
    return { hash, h };
  } finally {
    if (!keep) await h.close();
  }
}

/* the d-pad presses of a game: engine, presses of one way that send the cursor back where it came by the same way (A
 * to B, then the same way from B to A; the engine's hop rule takes only targets ahead along the way, so never); walker,
 * presses that hop straight back to the target the cursor was on before the last press (A to B, then B to A) */
function bounces(hops) {
  const way = new Map();
  let engine = 0, walker = 0;
  for (const [a, w, b] of hops) {
    if (a < 0 || b < 0 || a === b) continue;
    if (way.get(`${b}:${w}`) === a) engine++;
    way.set(`${a}:${w}`, b);
  }
  for (let k = 1; k < hops.length; k++) if (hops[k][0] === hops[k - 1][2] && hops[k][2] === hops[k - 1][0] && hops[k][0] !== hops[k][2]) walker++;
  return { engine, walker };
}
/* the d-pad never bounces: no way sends the cursor back and forth between two targets, and the walk never hops straight
 * back to where it came from; CONTROL: a made-up bounce (3 right to 4, 4 right back to 3) is counted by both */
function hopChecks(gpu, tag, hops) {
  const b = bounces(hops);
  check(b.engine === 0, `${gpu} ${tag}: no way sends the cursor back and forth between two targets (${b.engine} of ${hops.length} presses)`);
  check(b.walker === 0, `${gpu} ${tag}: the walk never hops straight back to where it came from (${b.walker} of ${hops.length} presses)`);
  const fake = bounces([[3, 'right', 4], [4, 'right', 3], [4, 'left', 3]]);
  check(fake.engine === 1 && fake.walker === 1, `CONTROL ${gpu} ${tag}: a made-up bounce (3 right to 4, 4 right back to 3) is counted (back and forth ${fake.engine}, straight back ${fake.walker}): caught`);
}

async function replay(gpu, h, { pointerOff = false } = {}) {
  const st = async () => { const s = await h.state(); return { done: s['hoardwake.replay_done'], state: s['hoardwake.replay_match'], input: s['hoardwake.replay_hash_match'] }; };
  await h.command('replay');
  let r = await st();
  for (let i = 0; i < 90 && !r.done; i++) { await h.step(600); r = await st(); }
  if (pointerOff) check(r.done === 1 && !(r.state && r.input), `CONTROL ${gpu}: with the pointer left out of the recording the replay differs (state ${r.state}, input ${r.input}): caught`);
  else check(r.done === 1 && r.state === 1 && r.input === 1, `${gpu}: the match replayed from its recording reaches the same state and input hash (done ${r.done}, state ${r.state}, input ${r.input})`);
}

const gpus = gpusArg(process.argv);
const KIT = 'HOARDWAKE_TEST_KIT=1 HOARDWAKE_FAST=1';
const NEWCOMER = `HOARDWAKE_SEATS=p HOARDWAKE_RIVALS=1 HOARDWAKE_LEVEL=0 HOARDWAKE_SEED=${process.env.CW_HW_PLAY_SEED || 11} ${KIT}`;
const ends = {};
for (const gpu of gpus) {
  if (PARTS.includes('title')) await titlePages(gpu);
  if (PARTS.includes('newcomer')) {
    const r = await drive(gpu, { tag: 'newcomer', env: NEWCOMER, inputs: ['pad'] });
    ends[gpu] = r.hash;
  }
  if (PARTS.includes('moves')) {
    const r = await drive(gpu, { tag: 'moves', env: `HOARDWAKE_SEATS=h:h HOARDWAKE_SEED=${process.env.CW_HW_MOVES_SEED || 5} ${KIT}`, inputs: ['pad', 'pointer'], keep: true });
    try { await replay(gpu, r.h); } finally { await r.h.close(); }
  }
}
if (PARTS.includes('newcomer')) {
  await drive(gpus[0], { tag: 'newcomer', env: NEWCOMER, inputs: ['pad'], control: 'HOARDWAKE_TEST_HIDE_SHOP=1', maxDecisions: 160 });
  if (ends.gl !== undefined && ends.webgpu !== undefined) check(ends.gl === ends.webgpu, `GL and WebGPU end the newcomer game in the same state (${ends.gl}, ${ends.webgpu})`);
}
if (PARTS.includes('moves')) {
  const r = await drive(gpus[0], { tag: 'moves-pointer-off', env: `HOARDWAKE_SEATS=h:h HOARDWAKE_SEED=5 ${KIT} CW_TEST_POINTER_UNRECORDED=1`, inputs: ['pointer'], maxDecisions: 12, shots: false, keep: true, checks: false });
  try { await replay(gpus[0], r.h, { pointerOff: true }); } finally { await r.h.close(); }
}
console.log(failed ? `${failed} failed` : 'hoardwake play: all passed');
process.exit(failed ? 1 : 0);
