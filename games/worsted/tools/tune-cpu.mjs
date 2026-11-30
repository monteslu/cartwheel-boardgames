#!/usr/bin/env node
// Tune the CPU's evaluation weights by self-play (rules.c WO_EVAL_DEFAULT). Coordinate search: each weight in turn is
// scaled up and down; a change stays when the seat using it beats the seats on the current weights clearly, over the
// same seeded games at two, three and four players (worsted_cpu_bench, WO_W_A). Prints the best weights found.
//
//   node games/worsted/tools/tune-cpu.mjs [--level 1] [--games 160] [--rounds 3] [--jobs 12]
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '..', '..', '..');
const BENCH = join(ROOT, 'build/native/games/worsted/worsted_cpu_bench');
const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
const LEVEL = +arg('--level', 1), GAMES = +arg('--games', 160), ROUNDS = +arg('--rounds', 3), JOBS = +arg('--jobs', 12);

const src = readFileSync(join(HERE, '..', 'src', 'rules.c'), 'utf8');
const block = src.match(/WO_EVAL_DEFAULT\[WO_EVAL_N\] = \{([\s\S]*?)\};/)[1];
const base = [...block.matchAll(/\*\/\s*(-?[\d.]+)f/g)].map((m) => +m[1]);
console.log(`weights: ${base.join(', ')}`);

function run(players, games, seed, w, wb) {
  return new Promise((res, rej) => {
    const env = { ...process.env, WO_QUIET: '1', WO_W_A: w.map((v, i) => `${i}=${v}`).join(','), WO_W_B: wb.map((v, i) => `${i}=${v}`).join(',') };
    const p = spawn(BENCH, [String(LEVEL), String(LEVEL), String(games), String(players), String(seed)], { env });
    let out = '';
    p.stdout.on('data', (d) => (out += d));
    p.on('close', (code) => {
      const m = out.match(/A won (\d+), B won (\d+) \(A mean ([\d.]+), B mean ([\d.]+)/);
      if (code !== 0 || !m) return rej(new Error(`bench failed: ${out}`));
      res({ wins: +m[1], games, margin: +m[3] - +m[4] });
    });
  });
}
// a weight set's strength against the base: win share relative to par, averaged over the player counts
async function strength(w, wb) {
  const tasks = [];
  const per = Math.ceil(GAMES / 4);
  for (const players of [2, 3, 4])
    for (let c = 0; c < 4; c++) tasks.push([players, per, 9000 + players * 1000 + c * per]);
  const out = [];
  let next = 0;
  await Promise.all(Array.from({ length: JOBS }, async () => {
    while (next < tasks.length) { const t = tasks[next++]; out.push({ players: t[0], ...(await run(t[0], t[1], t[2], w, wb)) }); }
  }));
  let score = 0, margin = 0;
  for (const players of [2, 3, 4]) {
    const rs = out.filter((r) => r.players === players);
    const wins = rs.reduce((a, r) => a + r.wins, 0), games = rs.reduce((a, r) => a + r.games, 0);
    score += (wins / games) * players / 3;
    margin += rs.reduce((a, r) => a + r.margin, 0) / rs.length / 3;
  }
  return { score, margin };
}

let cur = base.slice();
let curS = await strength(cur, cur);
console.log(`base: ${curS.score.toFixed(3)} (margin ${curS.margin.toFixed(1)})`);
for (let round = 0; round < ROUNDS; round++) {
  for (let i = 0; i < cur.length; i++) {
    for (const f of [1.5, 0.6]) {
      const t = cur.slice();
      t[i] = Math.round(cur[i] * f * 1000) / 1000;
      if (t[i] === cur[i]) continue;
      // the candidate plays one seat against the current weights
      const s = await strength(t, cur);
      const better = s.score > 1.06 && s.margin > 0;
      console.log(`round ${round} w${i} ${cur[i]} -> ${t[i]}: ${s.score.toFixed(3)} (margin ${s.margin.toFixed(1)})${better ? '  KEEP' : ''}`);
      if (better) { cur = t; break; }
    }
  }
  console.log(`after round ${round}: ${cur.join(', ')}`);
}
console.log(`best: ${cur.join(', ')}`);
