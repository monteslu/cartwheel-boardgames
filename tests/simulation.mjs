// Run the deterministic match for every game with a CPU gate.
// Pass engine and the native build configured with CW_PROJECT_DIR pointing here.
import { readFileSync, readdirSync, mkdirSync, writeFileSync } from 'node:fs';
import { execFileSync, spawnSync } from 'node:child_process';
import { resolve, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const [engine, build, count] = process.argv.slice(2);
if (!build) throw Error('Expected ENGINE BUILD [SEEDS]');
const project = fileURLToPath(new URL('../', import.meta.url));
const gates = readdirSync(join(project, 'tests')).filter(f => f.endsWith('-gates.json')).sort().map(file => {
  const games = JSON.parse(readFileSync(join(project, 'tests', file)));
  if (file === 'kitdemo-gates.json') return null; // render-only component demo
  const gate = games.find(g => g.name.endsWith('-cpu-game')) ?? games.find(g => g.name.includes('-cpu-') && g.frames);
  if (!gate) throw Error('No CPU gate in ' + file);
  return gate;
}).filter(Boolean);
const dir = resolve(build), output = resolve('out/simulation');
mkdirSync(output, { recursive: true });
const tools = resolve(engine, 'tools');
execFileSync('cmake', ['--build', dir, '--target', ...gates.map(g=>g.app)], { stdio: 'inherit' });
let failures = 0;
function check(name, tool, args) {
  const log = join(output, name+'.log');
  const result = spawnSync(process.execPath, [join(tools, tool+'.mjs'), ...args], {
    encoding:'utf8', env: { ...process.env, CW_WORKERS:'0' }
  });
  if (result.error) throw result.error;
  writeFileSync(log, result.stdout + result.stderr);
  if (result.status !== 0) { ++failures; console.error('FAIL', name, log); }
  else console.log('ok  ', name);
}
for (const { name } of gates) {
  const controls = name === 'lampline-cpu-game' ? ['--control'] : [];
  check(name, 'bench-gates', ['--project',project,'--build',dir,'--simulate',...controls,'--repeat','2','--out',join(output,name),name]);
}
if (count) {
  const pilots = [
    ['lampline',12000,'lampline.done_once','lampline.hash',{}],
    ['atlasmarch',30000,'am.games_done','am.hash',{ ATLASMARCH_ONCE:'1', ATLASMARCH_SEATS:'c1,c2' }],
    ['hoardwake',16000,'hoardwake.done_once','hoardwake.hash',{}],
    ['crokinole',60000,'match.finished','game.hash,game.shots',{ CRK_SEATS:'p,c1', CRK_TARGET:'1', CRK_IDLE:'2' }]
  ];
  execFileSync('cmake', ['--build',dir,'--target','crokinole'], { stdio:'inherit' });
  for (const [game, frames, done, fields, env] of pilots) {
    const cr = game === 'crokinole';
    const exe = join(dir,'project/games',game,cr ? game : game+'_auto');
    check(game, 'simulate', [exe,'--frames',String(frames),'--count',count,'--seed-key',cr ? 'CRK_SEED' : game.toUpperCase()+'_SEED',
      '--env',JSON.stringify(env),'--expect',JSON.stringify({[done]:1}),'--fields',fields,'--repeat','--out',join(output,game+'.json')]);
  }
}
if (failures) process.exitCode = 1;
