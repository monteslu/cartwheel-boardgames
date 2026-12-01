// Check a tutorial script without a GPU: its shape (lib/common.mjs loadScript), its words, its scenario's numbers, and
// its length, estimated from the word count and, once tts.mjs has spoken it, measured from timing.json.
//
//   node tools/tutorial/lint.mjs <game> [<game> ...]
//
// Fails on: a British voice or am_liam; an em or en dash; a button named by letter or colour (the game shows its
// prompts); a ring, arrow or zoom on a target the script does not define; a fixed box outside the 1920x1080 frame; a
// capture with no frames, presses out of order or past its end, expect entries or shots past its end; a clip starting
// past its capture's end; a capture whose `pad` is not on one line (pad.mjs pastes it there); narration over 4:00.
// CONTROL (--control): the same checks on a copy of the first script with a dash, a button name, a missing target and an
// over-long scene planted in it, which must fail on each.
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { loadScript, parseArgs, spoken, workDir } from './lib/common.mjs';
import { padLine } from './pad.mjs';

const args = parseArgs();
const games = args._;
if (!games.length) { console.error('usage: lint.mjs <game> [<game> ...] [--control]'); process.exit(2); }

// spoken words a second for af_heart at speed 1 (measured on Fever Line, Kilowatt Country and Northlight Fair's timing.json), and the fixed
// spacing tts.mjs adds: 0.6 s before a scene's first line, 0.45 s between lines, 0.8 s after a scene's last
export const WPS = 3.4;
const LEAD = 0.6, GAP = 0.45, TAIL = 0.8, LIMIT = 240;
const BUTTON = /\b(press|hold|tap)\s+(the\s+)?(a|b|x|y|l|r|zl|zr|start|select)\b|\b(a|b|x|y)\s+button\b|\b(red|green|blue|yellow)\s+button\b|\b(cross|circle|square|triangle)\s+button\b/i;
const DASH = /[–—]/;

export const words = (t) => t.replace(/[^A-Za-z0-9' ]+/g, ' ').trim().split(/\s+/).filter(Boolean).length;

/** the problems in one script (a list of strings) and its length estimate */
export async function lint(game, file) {
  const bad = [];
  const { meta, scenes, captures, targets, file: path } = await loadScript(game, file);
  const src = readFileSync(path, 'utf8');
  const voice = meta.voice || 'af_heart';
  if (/^(bf_|bm_)|^am_liam$/.test(voice)) bad.push(`voice ${voice}: never a British voice, never am_liam`);
  if (voice !== 'af_heart') bad.push(`voice ${voice}: the tutorials speak with af_heart`);
  for (const k of ['title', 'tagline']) if (meta[k] && DASH.test(meta[k])) bad.push(`meta.${k}: an em or en dash`);
  for (const k of ['cover', 'logo', 'background']) if (meta[k] && !existsSync(join(path, '../..', meta[k]))) bad.push(`meta.${k} ${meta[k]}: no such file`);
  // targets
  const names = new Set(Object.keys(targets));
  for (const [n, d] of Object.entries(targets)) {
    if (d.box) {
      const [x, y, w, h] = d.box;
      if (!(w > 0 && h > 0) || x < 0 || y < 0 || x + w > 1920 || y + h > 1080) bad.push(`target ${n}: box ${JSON.stringify(d.box)} is not inside the 1920x1080 frame`);
    }
    for (const m of [].concat(d.union || [], d.first || [])) if (!names.has(m) && !Object.values(captures).some((c) => (c.watch || []).some((w) => w.nodes[m]))) bad.push(`target ${n}: member ${m} is not a target or a watched name`);
    for (const c of [].concat(d.capture || [])) if (!captures[c]) bad.push(`target ${n}: capture ${c} is not in captures`);
    if (!d.box && !d.source && !d.union && !d.first && !d.track) bad.push(`target ${n}: needs a box, a source, a union or a first`);
  }
  const watchNames = new Set(Object.values(captures).flatMap((c) => (c.watch || []).flatMap((w) => Object.keys(w.nodes))));
  // captures
  // a capture built by build(play) gets its pad pasted by pad.mjs: on one line
  const srcLines = src.split('\n');
  for (const [n, c] of Object.entries(captures)) if (typeof c.build === 'function' && padLine(srcLines, n) < 0) bad.push(`capture ${n}: its pad is not on one line (pad: [...],) after its "${n}: {" line, where pad.mjs pastes it`);
  for (const [n, c] of Object.entries(captures)) {
    if (!c.app) bad.push(`capture ${n}: no app`);
    if (!(c.frames > 0)) bad.push(`capture ${n}: frames is not set`);
    if (!Array.isArray(c.pad)) bad.push(`capture ${n}: pad is not a list`);
    else {
      let last = -1;
      for (const [f, b] of c.pad) {
        if (!(f > last)) bad.push(`capture ${n}: pad press at ${f} is not after ${last}`);
        if (f >= c.frames) bad.push(`capture ${n}: pad press at ${f} is past frames ${c.frames}`);
        if (typeof b !== 'string') bad.push(`capture ${n}: pad press at ${f} has no button`);
        last = f;
      }
    }
    for (const e of c.expect || []) if (!(e.frame <= c.frames)) bad.push(`capture ${n}: expect at ${e.frame} is past frames ${c.frames}`);
    if (!(c.expect || []).length) bad.push(`capture ${n}: no expect entries (the check needs something that can fail)`);
    for (const f of c.shots || []) if (!(f <= c.frames)) bad.push(`capture ${n}: shot at ${f} is past frames ${c.frames}`);
    if (c.env) for (const [k, v] of Object.entries(c.env)) if (/\s/.test(String(v))) bad.push(`capture ${n}: env ${k} has a space`);
  }
  // scenes and lines
  let est = 0;
  for (const sc of scenes) {
    if (sc.clip) {
      const c = captures[sc.clip.capture];
      if (!(sc.clip.from >= 0 && sc.clip.from < c.frames)) bad.push(`scene ${sc.id}: clip from ${sc.clip.from} is outside capture ${sc.clip.capture} (0..${c.frames})`);
      if (sc.clip.to !== undefined && !(sc.clip.to > sc.clip.from && sc.clip.to <= c.frames)) bad.push(`scene ${sc.id}: clip to ${sc.clip.to} is outside ${sc.clip.from}..${c.frames}`);
    }
    est += LEAD + TAIL;
    sc.lines.forEach((l, i) => {
      const say = spoken(l);
      est += words(say) / WPS + (i ? GAP : 0) + (l.hold || 0);
      for (const k of ['text', 'say']) {
        if (l[k] && BUTTON.test(l[k])) bad.push(`scene ${sc.id}: names a button ("${l[k]}"): the game shows its prompts`);
        if (l[k] && DASH.test(l[k])) bad.push(`scene ${sc.id}: an em or en dash ("${l[k]}")`);
      }
      for (const k of ['ring', 'arrow', 'zoom'])
        for (const t of [].concat(l[k] || [])) {
          const name = typeof t === 'string' ? t : t && t.target;
          if (!name || !(names.has(name) || watchNames.has(name))) bad.push(`scene ${sc.id}: ${k} on "${name}", which is not a target`);
        }
    });
  }
  if (est > LIMIT - 5) bad.push(`the narration is about ${est.toFixed(0)} s by its word count: over 4:00 with the cards`);
  // measured, once spoken
  let measured = null;
  const tf = join(workDir(game), 'timing.json');
  if (!file && existsSync(tf)) {
    const t = JSON.parse(readFileSync(tf, 'utf8'));
    measured = t.total;
    if (t.total > LIMIT) bad.push(`timing.json: ${t.total.toFixed(1)} s, over 4:00`);
  }
  return { bad, est, measured, lines: scenes.reduce((n, s) => n + s.lines.length, 0), scenes: scenes.length };
}

const fmt = (s) => `${Math.floor(s / 60)}:${(s % 60).toFixed(0).padStart(2, '0')}`;
let failed = 0;
for (const g of games) {
  const r = await lint(g);
  console.log(`${r.bad.length ? 'FAIL' : 'ok  '} ${g}: ${r.scenes} scenes, ${r.lines} lines, about ${fmt(r.est)} by word count${r.measured ? `, ${fmt(r.measured)} spoken (timing.json)` : ''}`);
  for (const m of r.bad) console.log(`     ${m}`);
  if (r.bad.length) failed++;
}
if (args.control) {
  // a copy of the first script with four faults planted: each must be caught
  const g = games[0], dir = join(workDir(g), 'lint-control');
  mkdirSync(dir, { recursive: true });
  const { file } = await loadScript(g);
  const src = readFileSync(file, 'utf8');
  const long = Array.from({ length: 700 }, () => 'word').join(' ');
  // a caption's quoted text, escaped quotes included (the first line is often "Let\'s ...")
  const TEXT = /text: '((?:[^'\\]|\\.)*)'/;
  const plant = [
    ['a dash', (s) => s.replace(TEXT, (m, t) => `text: '${t} — more'`), /dash/],
    ['a button name', (s) => s.replace(TEXT, (m, t) => `text: 'Press A. ${t}'`), /names a button/],
    ['a missing target', (s) => s.replace(TEXT, (m, t) => `text: '${t}', ring: 'noSuchTarget'`), /not a target|not in targets/],
    ['an over-long scene', (s) => s.replace(TEXT, (m, t) => `text: '${t} ${long}'`), /over 4:00/],
  ];
  for (const [k, [what, edit, want]] of plant.entries()) {
    const f = join(dir, `script${k}.mjs`);
    writeFileSync(f, edit(src));
    let r;
    try { r = await lint(g, f); } catch (e) { r = { bad: [e.message] }; }
    const caught = r.bad.some((m) => want.test(m));
    console.log(`${caught ? 'ok  ' : 'FAIL'} CONTROL ${g} with ${what}: ${caught ? 'caught' : 'NOT caught'}`);
    if (!caught) failed++;
  }
  rmSync(dir, { recursive: true, force: true });
}
process.exit(failed ? 1 : 0);
