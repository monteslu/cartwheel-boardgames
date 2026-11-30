// Bolt Haulers through romdev: a newcomer plays a whole game against an Easy crew with the pad alone, and again with
// the pointer alone, using only what the table offers (the targets it lights, the cursor's suggested start, the option
// plaques and their labels). Every kind of move goes through each input at least once: take a tile, bolt it on, scrap
// it, lock the hull, charge twin modules, yes, no, land on a moon; and the pad turns a tile and puts one back.
// After each move the rules state must show it (bh.kinds_pad / bh.kinds_pointer, the move count). The game must end
// with a legal winner.
//
//   node tests/bolthaulers-play.mjs [--gpu gl|webgpu|gl,webgpu] [--input pad|pointer|pad,pointer] [--out out/bolthaulers-play]
//
// CONTROL that must fail: BOLTHAULERS_TEST_HIDE=scrap (the rules allow scrapping but the table never offers it to a
// person): the newcomer never scraps, so the every-kind check fails. The control runs on the pad until the end of the
// first round.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, gpusArg, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'bolthaulers-play', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const OUT = resolve(ROOT, opt('--out', 'out/bolthaulers-play'));
const INPUTS = opt('--input', 'pad,pointer').split(',');
const SEED = opt('--seed', '3');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };

// targets (game.h)
const YARD = 8, CELLS = 35, TG_YARD = 0, TG_CELL = 8, TG_LOCK = TG_CELL + 4 * CELLS, TG_SCRAP = TG_LOCK + 1, TG_TURN = TG_LOCK + 2, TG_OPT = TG_LOCK + 3;
// move kinds (rules.h)
const K = { pick: 1, pass: 2, place: 3, scrap: 4, charge: 5, yes: 6, no: 7, moon: 8 };
const ALL = Object.values(K).reduce((m, k) => m | (1 << k), 0);
// tile kinds
const KIND = { engine2: 3, cannon2: 5, battery: 7 };
const P_PICK = 0, P_PLACE = 1, P_DECIDE = 4;

async function play(gpu, input, { control = false } = {}) {
  const tag = `${gpu}-${input}${control ? '-control' : ''}`;
  const h = await openCart('bolthaulers', { gpu, seed: 1, tag: `bh-${tag}` });
  const st = async () => { const s = await h.state(); const o = {}; for (const [k, v] of Object.entries(s)) if (k.startsWith('bh.')) o[k.slice(3)] = v; return o; };
  const k = (h.loaded.fbWidth || 1280) / 1280;
  const on = (s, t) => ((s.enabled[t >> 5] >>> (t & 31)) & 1) === 1;
  const press = async (button, frames = 8) => { const at = await h.now(); await h.timeline([{ frame: at + 2, buttons: [button], until: at + 5 }], at + frames); };
  let hovered = false;
  const tap = async (t) => {
    const s = await st();
    const x = Math.round(s.target_px[2 * t] * k), y = Math.round(s.target_px[2 * t + 1] * k);
    if (!hovered) { /* the first tap: a hover first, the pointer resting on the thing shows its tooltip (bk_tip.h); on an empty corner, none (the control) */
      hovered = true;
      const hover = async (hx, hy) => {
        await call('input', { op: 'pointer', x: hx, y: hy, left: false }, h.session);
        await h.step(6);
        const r = await h.state();
        return { focus: r['bk.tip_focus'], ptr: r['bk.tip_pointer'] };
      };
      let hv = await hover(Math.round(1278 * k), Math.round(718 * k));
      check(hv.focus === -1 && hv.ptr === 0, `${tag} CONTROL: the pointer on an empty corner shows no tooltip (focus ${hv.focus}): caught`);
      hv = await hover(x, y);
      check(hv.focus >= 0 && hv.ptr === 1, `${tag}: the pointer resting on target ${t} shows its tooltip (focus ${hv.focus}, pointer ${hv.ptr})`);
    }
    await call('input', { op: 'pointer', x, y, left: true }, h.session);
    await h.step(2);
    await call('input', { op: 'pointer', x, y, left: false }, h.session);
    await h.step(6);
  };
  const walk = async (t) => {
    for (let n = 0; n < 24; n++) {
      const s = await st();
      if (s.cursor === t) return true;
      const px = s.target_px, c = s.cursor;
      const dx = px[2 * t] - px[2 * c], dy = px[2 * t + 1] - px[2 * c + 1];
      const order = Math.abs(dx) >= Math.abs(dy) ? [dx > 0 ? 'right' : 'left', dy > 0 ? 'down' : 'up'] : [dy > 0 ? 'down' : 'up', dx > 0 ? 'right' : 'left'];
      await press(order[0]);
      if ((await st()).cursor === c) await press(order[1]);
    }
    return (await st()).cursor === t;
  };
  /* choose target t: the pad walks there and confirms, the pointer taps it twice (look, then choose) */
  const choose = async (t) => {
    if (input === 'pad') { if (!(await walk(t))) throw new Error(`${tag}: the cursor cannot reach target ${t}`); await press('south'); }
    else {
      if ((await st()).cursor !== t) { await tap(t); if ((await st()).cursor !== t) throw new Error(`${tag}: a tap on target ${t} did not move the cursor`); }
      await tap(t);
    }
  };
  let moves = 0, undid = false, turned = false, shots = 0, stuck = 0;
  const shot = async (name) => { if (!control && shots < 6) { shots++; await h.shot(join(OUT, `${tag}-${name}.png`)); } };
  try {
    await h.command(`env BOLTHAULERS_SEATS=p:c0 BOLTHAULERS_FAST=1 BOLTHAULERS_SEED=${SEED}${control ? ' BOLTHAULERS_TEST_HIDE=scrap' : ''}`);
    await h.step(60);
    for (let guard = 0; guard < 3000; guard++) {
      let s = await st();
      for (let n = 0; n < 400 && !s.finished && (s.busy || s.turn !== 0); n++) { await h.step(20); s = await st(); }
      if (s.finished) break;
      if (control && s.round >= 1) break;
      const used = input === 'pad' ? s.kinds_pad : s.kinds_pointer;
      const need = (kind) => !(used & (1 << kind));
      const before = s.moves;
      if (s.phase === P_PICK) {
        let t = -1;
        const tiles = s.tiles[0];
        const chargeReady = (s.hull_kinds & (1 << KIND.battery)) && (s.hull_kinds & ((1 << KIND.engine2) | (1 << KIND.cannon2)));
        if (on(s, TG_LOCK) && need(K.pass) && tiles >= 6 && (!need(K.charge) || chargeReady || s.round >= 2)) t = TG_LOCK;
        const fits = (i) => (s.yard_fits >> i) & 1;
        if (t < 0 && need(K.charge)) { /* a newcomer who has not charged anything yet looks for a battery and a twin module */
          const want = !(s.hull_kinds & (1 << KIND.battery)) ? [KIND.battery] : [KIND.engine2, KIND.cannon2];
          for (let i = 0; i < YARD && t < 0; i++) if (on(s, TG_YARD + i) && fits(i) && want.includes(s.yard_kind[i])) t = TG_YARD + i;
        }
        if (t < 0 && on(s, s.cursor) && (s.cursor >= TG_YARD + YARD || fits(s.cursor - TG_YARD))) t = s.cursor; /* the suggestion the cursor starts on */
        for (let i = 0; i < YARD && t < 0; i++) if (on(s, TG_YARD + i) && fits(i)) t = TG_YARD + i;
        if (t < 0 && on(s, TG_LOCK)) t = TG_LOCK;
        for (let i = 0; i < YARD && t < 0; i++) if (on(s, TG_YARD + i)) t = TG_YARD + i;
        if (t === TG_LOCK && moves > 30 && shots < 6) await shot('lock');
        await choose(t);
      } else if (s.phase === P_PLACE) {
        if (!undid && input === 'pad') { /* put the first tile back, then take it again */
          await press('east');
          const a = await st();
          undid = check(a.phase === P_PICK && a.undos >= 1, `${tag}: back puts the tile back in the yard (undos ${a.undos})`);
          continue;
        }
        if (need(K.scrap) && on(s, TG_SCRAP) && moves > 6 && ![KIND.battery, KIND.engine2, KIND.cannon2].includes(s.held_kind)) { await choose(TG_SCRAP); }
        else {
          const cell = s.cursor;
          if (!turned && on(s, TG_TURN)) {
            const t0 = s.turns_pressed;
            if (input === 'pad') await press('west'); else { await tap(TG_TURN); if ((await st()).turns_pressed === t0) await tap(TG_TURN); }
            const a = await st();
            turned = check(a.turns_pressed > t0, `${tag}: the tile turns (${t0} -> ${a.turns_pressed})`);
            if (shots < 6) await shot('ghost');
          }
          const a2 = await st();
          let c2 = a2.cursor;
          if (!(on(a2, c2) && c2 >= TG_CELL && c2 < TG_LOCK)) { c2 = -1; for (let t = TG_CELL; t < TG_LOCK && c2 < 0; t++) if (on(a2, t)) c2 = t; }
          if (c2 < 0) c2 = on(a2, TG_SCRAP) ? TG_SCRAP : -1;
          if (c2 < 0) { if (control && ++stuck > 3) break; await press('east'); continue; } /* it fits nowhere and cannot be scrapped here: put it back */
          await choose(c2);
        }
      } else if (s.phase === P_DECIDE) {
        let t = -1;
        for (let i = 0; i < s.nopts && t < 0; i++) if (need(s.opt_kind[i])) t = TG_OPT + i;
        if (t < 0) t = on(s, s.cursor) ? s.cursor : TG_OPT;
        if (shots < 6) await shot(`decide-${s.ask}`);
        await choose(t);
      } else { await h.step(10); continue; }
      const a = await st();
      if (a.moves > before) moves++;
      else if (!(s.phase === P_PLACE && !undid)) throw new Error(`${tag}: the choice in phase ${s.phase} played nothing (moves ${before})`);
    }
    const s = await st();
    if (!control) await h.shot(join(OUT, `${tag}-end.png`));
    const used = input === 'pad' ? s.kinds_pad : s.kinds_pointer;
    const missing = Object.entries(K).filter(([, v]) => !(used & (1 << v))).map(([n]) => n);
    return { finished: s.finished, winners: s.winners, used, missing, moves, undid, turned, other: input === 'pad' ? s.pointer_moves : s.pad_moves };
  } finally { await h.close(); }
}

for (const gpu of gpusArg(process.argv)) {
  for (const input of INPUTS) {
    const r = await play(gpu, input);
    check(r.finished === 1 && r.winners > 0 && r.winners < 4, `${gpu} ${input}: a whole game against an Easy crew ends with a legal winner (winners ${r.winners}, ${r.moves} moves)`);
    check((r.used & ALL) === ALL, `${gpu} ${input}: every kind of move went through this input${r.missing.length ? ` (missing ${r.missing.join(', ')})` : ''}`);
    check(r.other === 0, `${gpu} ${input}: nothing went through the other input (${r.other})`);
    if (input === 'pad') check(r.undid && r.turned, `${gpu} pad: a tile was turned and one was put back`);
    if (input === 'pointer') check(r.turned, `${gpu} pointer: the Turn plaque turned a tile`);
  }
  const c = await play(gpu, 'pad', { control: true });
  check(c.missing.includes('scrap'), `${gpu} CONTROL: with Scrap never offered the newcomer cannot scrap (missing ${c.missing.join(', ') || 'nothing'}): ${c.missing.includes('scrap') ? 'caught' : 'NOT caught'}`);
}
console.log(failed ? `${failed} failed` : 'bolthaulers play: all passed');
process.exit(failed ? 1 : 0);
