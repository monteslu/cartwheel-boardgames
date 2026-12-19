// Cinder Run's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots: whole 4K frames as a player sees them.
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { CINDERRUN_SEATS: 'c1,c2,c0,c1', CINDERRUN_SEED: '3' };
export default {
  game: 'cinderrun',
  entries: [
    { name: 'blast', cart: 'cinderrun_auto.wasc', size: K, steps: idle(1800), stop: { field: 'cr.explosions', atLeast: 1, every: 1 }, shots: [{ name: 'a', frames: 4 }, { name: 'b', frames: 3 }, { name: 'c', frames: 3 }] },
    // a crew's car on the burning road, mid-race
    { name: 'stage', cart: 'cinderrun_auto.wasc', size: K, env: four, frames: 2950, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Road/Car1', [1.0, 0.7, 1.8], [0, 0.2, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Road/Car2', [-1.0, 0.7, 1.8], [0, 0.2, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Road/Car1', [3.0, 2.6, 6.0], [-1.0, 0, -1.0], 34, 2.5, 10) },
      { name: 'icon', cover: near('Road/Car1', [0.4, 0.55, 0.9], [0, 0.2, 0], 30, 0.5, 6) }] },
    { name: 'play-1', cart: 'cinderrun_auto.wasc', size: K, env: four, frames: 2950 },
    // a person (the third crew) choosing the way: the die, the car, then a way off the suggestion
    { name: 'person', cart: 'cinderrun.wasc', size: K, env: { CINDERRUN_SEATS: 'c1,c2,p', CINDERRUN_SEED: '9', CINDERRUN_FAST: '1', CINDERRUN_IDLE: '0' },
      steps: [...idle(90), ...plan([[2, 'south']], 12), ...idle(6000)], stop: { field: 'cr.turn', equals: 2, every: 20 }, frames: 120,
      shots: [{ name: 'way', steps: plan([[2, 'south'], [14, 'south'], [26, 'right']], 56), frames: 1 }] },
    { name: 'play-4', cart: 'cinderrun_auto.wasc', size: K, env: { CINDERRUN_SEATS: 'c2,c1,c0', CINDERRUN_SEED: '6' }, frames: 2400 },
  ],
};
