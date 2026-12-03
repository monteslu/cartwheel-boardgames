// Seat names read as people's names: in Tideholm, Facet, Ochre Row and Lampline every seat has a name of its own (as
// Rose Window's Rosa or Ashlar's Khemra), the same for a person and a computer, and a computer's level is a word shown
// beside the name on its panel, never part of the name: no "CPU 1 (Normal)", "Guild 1 (Normal) wins", "Amber (CPU
// Normal)", "CPU Normal", "Player 1" or a bare colour ("Red", "Blue", "Green", "Gold") as a seat's name, on the HUD, the
// banners and the results card. Mandible and Tramontane (two sides, each named by its colour: Ivory and Ebony, Crimson
// and Cobalt) are checked the same way, through the results banner. Hoardwake, Sunpeak Trail, Cupola, Crokinole, Fever
// Line, Cinder Run, Bolt Haulers, Kilowatt Country and First Hearth are checked mid-game only (the seats' panels, no
// results card: their own gates end the match).
//
//   node tests/seat-names.mjs [game ...] [--gpu gl|webgpu] [--out out/seat-names] [--carts DIR --expect-fail]
//
// Each game's self-playing cart (four computer seats) runs through romdev; the check reads the kit's text audit
// (bk_audit.h: every text drawn) mid-game, then steps in spans until the results card is drawn and reads it there, and
// fails on any text that names a seat the old way, and when a seat's name never shows. Pictures: <out>/<gpu>-<game>-*.png.
// CONTROL: --carts with the carts built before the change and --expect-fail exits 0 only when every game fails.
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, ROOT } from './lib/romdev.mjs';
import { stepTo } from './lib/ranges.mjs';

const argv = process.argv.slice(2);
const VALUED = new Set(['--gpu', '--out', '--carts']);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const GPU = opt('--gpu', 'gl');
const OUT = resolve(ROOT, opt('--out', 'out/seat-names'));
const EXPECT_FAIL = argv.includes('--expect-fail');
if (argv.includes('--carts')) process.env.BG_CART_DIR = opt('--carts');

// each game: its self-playing cart's switches, the frame of the mid-game look, the results card's words, the names
const GAMES = {
  tideholm: { env: { TIDEHOLM_SEATS: 'c1,c2,c0,c1', TIDEHOLM_SEED: '3', TIDEHOLM_FAST: '1' }, mid: 1500, over: 'th.over', end: /settles Tideholm/, names: ['Maren', 'Tavish', 'Nessa', 'Calder'], max: 20000 },
  facet: { env: { FACET_SEED: '2', FACET_ONE_MATCH: '1' }, mid: 1500, over: 'facet.over', end: / wins|shared win/, names: ['Odile', 'Pieter', 'Sabine'], max: 15000 },
  ochrerow: { env: { OCHREROW_SEED: '2', OCHREROW_FAST: '1', OCHREROW_ONE_MATCH: '1' }, mid: 1500, over: 'or.over', end: / wins/, names: ['Amber', 'Indigo', 'Verdant'], max: 15000 },
  lampline: { env: { LAMPLINE_SEED: '4', LAMPLINE_FAST: '1' }, mid: 1500, over: 'lampline.over', end: /wins with/, names: ['Hedda', 'Lars', 'Signe'], max: 20000 },
  mandible: { env: { MANDIBLE_SEED: '2026' }, mid: 1500, over: 'game.result', end: /^(Ivory|Ebony) wins|^A draw/, names: ['Ivory', 'Ebony'], max: 12000 },
  tramontane: { env: { TRAMONTANE_SEED: '2026' }, mid: 600, over: 'game.result', end: /wins:|A draw/, names: ['Crimson', 'Cobalt'], max: 12000 },
  // mid-game only (over: null): the panels at two looks 600 frames apart
  hoardwake: { env: { HOARDWAKE_SEED: '2', HOARDWAKE_FAST: '1' }, mid: 1200, over: null, names: ['Wren', 'Corvin'] },
  sunpeaktrail: { env: { SUNPEAKTRAIL_SEED: '2', SUNPEAKTRAIL_FAST: '1' }, mid: 1200, over: null, names: ['Mara', 'Tobin'] },
  cupola: { env: { CUPOLA_SEED: '2' }, mid: 900, over: null, names: ['Coral', 'Ink'] },
  crokinole: { env: { CRK_SEED: '2' }, mid: 900, over: null, names: ['Elsie', 'Jonah'] },
  feverline: { env: { FEVERLINE_SEED: '2', FEVERLINE_FAST: '1' }, mid: 1200, over: null, names: [] },
  cinderrun: { env: { CINDERRUN_SEED: '2', CINDERRUN_FAST: '1' }, mid: 1200, over: null, names: ['Ember', 'Tide'] },
  bolthaulers: { env: { BOLTHAULERS_SEED: '2', BOLTHAULERS_FAST: '1' }, mid: 1200, over: null, names: ['Kite', 'Heron'] },
  kilowattcountry: { env: { KILOWATTCOUNTRY_SEED: '2', KILOWATTCOUNTRY_FAST: '1' }, mid: 1200, over: null, names: ['Amber', 'Cobalt'] },
  firsthearth: { env: { FIRSTHEARTH_SEED: '2', FIRSTHEARTH_FAST: '1' }, mid: 1200, over: null, names: ['Ochre', 'River'] },
};
// a seat named the old way: a numbered seat, a level in brackets or after "CPU", or a bare colour leading a seat's words
const OLD = [/\bCPU \d/, /\bCPU (Easy|Normal|Hard)\b/, /\bGuild \d/, /\bPlayer \d/, /\((CPU )?(Easy|Normal|Hard)\)/, /\(CPU /, /\(You\)/, /^(Red|Blue|Green|Gold)($|:|'s|\s+(wins|\())/];
const games = argv.filter((a, i) => !a.startsWith('--') && !VALUED.has(argv[i - 1]));
for (const g of games) if (!GAMES[g]) { console.error(`FAIL no entry for ${g}`); process.exit(1); }

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'seat-names', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
mkdirSync(OUT, { recursive: true });

function decodeField(v) {
  if (v == null) return null;
  let s = v;
  if (Array.isArray(v)) s = Buffer.from(v).toString('utf8');
  else if (typeof v === 'object' && typeof v.hex === 'string') s = Buffer.from(v.hex, 'hex').toString('utf8');
  else if (typeof v === 'object') s = v.text ?? v.string ?? JSON.stringify(v);
  if (typeof s === 'string' && /^[0-9a-f]+$/i.test(s) && s.length % 2 === 0 && !s.startsWith('{')) s = Buffer.from(s, 'hex').toString('utf8');
  s = String(s);
  const z = s.indexOf('\0');
  return JSON.parse(z >= 0 ? s.slice(0, z) : s);
}

let failed = 0;
for (const game of games.length ? games : Object.keys(GAMES)) {
  const G = GAMES[game];
  let h;
  const bad = [], seen = new Set();
  const look = (a, where) => {
    for (const t of a?.texts || []) {
      for (const re of OLD) if (re.test(t.t)) { bad.push(`${where}: "${t.t}" (${t.at})`); break; }
      for (const n of G.names) if (t.t.includes(n)) seen.add(n);
    }
  };
  try {
    h = await openCart(`${game}_auto`, { gpu: GPU, tag: `names-${game}` });
    await h.command(`env BK_CONTRAST_AUDIT=1 ${Object.entries(G.env).map(([k, v]) => `${k}=${v}`).join(' ')}`);
    await h.step(G.mid - h.frame);
    await h.shot(join(OUT, `${GPU}-${game}-mid.png`));
    look(decodeField(await h.read('bk.contrast')), `frame ${h.frame}`);
    if (G.over === null) { /* mid-game only: one more look 600 frames on */
      await h.step(600);
      await h.shot(join(OUT, `${GPU}-${game}-mid2.png`));
      look(decodeField(await h.read('bk.contrast')), `frame ${h.frame}`);
      const missing = G.names.filter((n) => !seen.has(n));
      if (missing.length) bad.push(`never shown: ${missing.join(', ')}`);
      if (!seen.size && !G.names.length) { /* a game named by roles: the panels' words must still be there */
        const a = decodeField(await h.read('bk.contrast'));
        if (!(a?.texts || []).length) bad.push('no text audited');
      }
      throw Object.assign(new Error(''), { done: true });
    }
    /* the banners on the way: a look every 600 frames (one step each, its audit read in the same call) until the end */
    let end = false;
    for (let f = h.frame; f < G.max && !end;) {
      const r = await stepTo(h, 600, { fields: ['bk.contrast', G.over], stopWhen: { field: G.over, atLeast: 1, every: 6 } });
      f += r.framesRun || 600;
      look(decodeField(r.fields?.['bk.contrast']), `frame ${f}`);
      if (r.stopped) end = true;
    }
    if (end) {
      await h.now();
      let card = false;
      for (let k = 0; k < 6 && !card; k++) {
        await h.step(60);
        const a = decodeField(await h.read('bk.contrast'));
        card = (a?.texts || []).some((t) => G.end.test(t.t));
        if (card) {
          await h.shot(join(OUT, `${GPU}-${game}-end.png`));
          look(a, `results, frame ${h.frame}`);
        }
      }
      if (!card) end = false;
    }
    const missing = G.names.filter((n) => !seen.has(n));
    if (!end) bad.push(`no results card by frame ${h.frame}`);
    if (missing.length) bad.push(`never shown: ${missing.join(', ')}`);
  } catch (e) {
    if (!e.done) bad.push(e.message);
  }
  if (h) await h.close();
  writeFileSync(join(OUT, `${GPU}-${game}.json`), JSON.stringify({ game, bad, seen: [...seen] }, null, 1));
  const uniq = [...new Set(bad.map((b) => b.replace(/^frame \d+: /, '')))];
  if (bad.length) { failed++; console.log(`FAIL ${game} [${GPU}]: ${uniq.slice(0, 6).join('; ')}${uniq.length > 6 ? ` (${uniq.length} in all)` : ''}`); }
  else console.log(`ok   ${game} [${GPU}]: every seat named (${[...seen].join(', ') || 'by role'}), ${G.over === null ? 'mid-game' : 'mid-game and on the results card'}, no level in a name`);
}
if (EXPECT_FAIL) {
  const n = games.length || Object.keys(GAMES).length;
  console.log(failed === n ? `CONTROL the old carts' seat names: caught (${failed} of ${n} failed)` : `FAIL CONTROL not caught: ${n - failed} of ${n} old carts passed`);
  process.exit(failed === n ? 0 : 1);
}
process.exit(failed ? 1 : 0);
