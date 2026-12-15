// Extra frames for the review gallery. Run through with-gpu-suite.mjs.
// Camera poses are in table coordinates, in the order BK_COVER accepts.
import { mkdirSync, writeFileSync } from 'node:fs';
import { openCart } from '../tests/lib/romdev.mjs';
import { looker, planSteps } from '../tests/lib/seqlook.mjs';

const studies = {
  atlasmarch: [-9.758, 1.06, -1.348, -10.758, 0.41, -3.248, 30, 1, 3],
  bolthaulers: [1.2, 2.4, 4.6, 0, 0.2, 2.0, 30, 1.5, 10],
  crokinole: [0.12, 0.058, 0.2, 0, -0.007, 0, 30, 0.08, 3],
  cupola: [0.9, 2.6, 4.2, 0, 1.3, 1, 32, 1.5, 10],
  facet: [-6.12, 0.85, -1.5, -6.82, 0.23, -2.9, 30, 0.6, 3],
  firsthearth: [-1.685, 1.35, 8.8, -3.685, 0.3, 5.6, 30, 2, 3],
  kitamae: [2.5042, 1.06, -0.1352, 1.5042, 0.46, -2.0352, 30, 1, 3],
  lampline: [-1.6765, 0.71, -1.8833, -2.4765, 0.31, -3.1833, 30, 0.7, 3],
  mandible: [-2, 1.591, 0.5, -3, 0.541, -1.7, 30, 1, 3],
  northlightfair: [-6.1, 1.47, -1.45, -7.85, 0.62, -3.85, 33, 1.25, 3],
  ochrerow: [-8.8, 1.9, 4, -6.6, 0.35, 1.5, 30, 1.2, 10],
  smalti: [-1, 3.2, -0.2, 0, 0.3, -4.35, 28, 1.5, 10],
  smokestack: [1.5936, 0.89, 0.665, 0.7936, 0.24, -0.835, 30, 0.6, 3],
  tramontane: [1.6, 1.8, 5.6, 0, 0.9, 2, 30, 1.2, 3],
  wealdmark: [1.2, 1.3, 3.4, 0, 0.15, 1, 30, 1, 3],
  worsted: [-0.34, 1.06, -3, -1.34, 0.56, -5, 30, 1, 3],
};
const detail = {
  smalti: [-1, 3.2, -0.2, 0, 0.3, -4.35, 28, 1.5, 10],
  crokinole: [0.12, 0.07, 0.2, 0, 0.005, 0, 30, 0.08, 10],
  facet: [-4.75, 1.9, 3.6, -6.55, 0.1, -0.5, 34, 1.6, 10],
};
const [dir, ...keys] = process.argv.slice(2);
const shots = { studies, detail, maps: Array.from({ length: 7 }, (_, i) => i) }[dir];
if (!shots) throw Error('Expected studies, detail or maps');
if (!keys.length) {
  console.log(Object.keys(shots).join('\n'));
  process.exit(0);
}
mkdirSync('out/finish/' + dir, { recursive: true });
for (const key of keys) {
  if (!Object.hasOwn(shots, key)) throw Error('Unknown gallery shot ' + key);
  const h = await openCart(dir === 'maps' ? 'lampline' : key + '_auto', { gpu: 'gl' });
  try {
    if (dir === 'maps') {
      await h.command('env LAMPLINE_SEATS=p:c1:c1 LAMPLINE_SEED=7 LAMPLINE_MAP=' + key);
      const L = looker(h, ['lampline.map', 'lampline.mode'], 'lampline.');
      await h.step(150);
      const s = await L.run(planSteps([[5, 'south']], 60));
      if (s.map !== Number(key) || s.mode !== 4) throw Error('Missing ticket choice on map ' + key);
    } else {
      const plan = (await import('../games/' + key + '/tools/art-plan.mjs')).default.entries.find(
        (e) => e.name === 'stage',
      );
      const env = dir === 'studies' ? plan?.env || {} : {};
      if (key === 'lampline') env.LAMPLINE_FAST = 1;
      await h.command(
        'env BK_COVER=0 ' +
          Object.entries(env)
            .map((x) => x.join('='))
            .join(' '),
      );
      if (dir === 'studies') {
        await h.step((key === 'lampline' ? 1600 : 155) - h.frame);
        await h.command('tree_pause 1');
      } else await h.step(179);
      await h.command('env BK_COVER=' + shots[key].join(','));
      await h.step(dir === 'studies' ? 4 : 6);
    }
    const state = await h.state();
    if (state['cw.three.missing'] !== 0 || state['render.skipped']) throw Error('Incomplete render for ' + key);
    await h.shot('out/finish/' + dir + '/' + key + '.png');
    if (dir === 'maps') {
      const reply = await h.command('city_labels');
      const labels = typeof reply === 'string' ? JSON.parse(reply) : reply;
      if (!Array.isArray(labels) || !labels.length) throw Error('Missing city labels for ' + key);
      writeFileSync('out/finish/maps/' + key + '.json', JSON.stringify(labels) + '\n');
    }
  } finally {
    await h.close();
  }
}
