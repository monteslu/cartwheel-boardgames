// Worsted's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { WORSTED_SEED: '9', WORSTED_SEATS: 'c1,c2,c0,c1' };
export default {
  game: 'worsted',
  entries: [
    { name: 'stage', cart: 'worsted_auto.wasc', size: K, env: four, frames: 780, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Building2', [1.0, 0.9, 2.0], [0, 0.4, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Boat', [-1.0, 0.8, 1.8], [0, 0.2, 0], 30, 1, 10) },
      { name: 'cover-c', cover: near('Building2', [-0.9, 1.0, -1.8], [0, 0.35, 0], 30, 1, 10) },
      { name: 'cover-d', cover: near('Building2', [0.3, 1.5, 1.7], [0, 0.3, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Building2', [3.0, 3.0, 6.0], [1.5, 0, -0.5], 34, 2.5, 10) },
      { name: 'icon', cover: near('Building2', [0.4, 0.8, 1.0], [0, 0.35, 0], 30, 0.6, 6) }] },
    // a person's turn
    { name: 'person', cart: 'worsted.wasc', size: K, env: { WORSTED_SEED: '9', WORSTED_SEATS: 'p,c1,c2', WORSTED_HELP: '0', BK_TIP_POINTER: '0.93,0.8' }, frames: 150 },
    { name: 'play-2', cart: 'worsted_auto.wasc', size: K, env: { WORSTED_SEED: '5' }, frames: 330 },
    { name: 'play-3', cart: 'worsted_auto.wasc', size: K, env: four, frames: 760 },
    { name: 'play-4', cart: 'worsted_auto.wasc', size: K, env: { WORSTED_SEED: '5', WORSTED_SEATS: 'c2,c0' }, frames: 700 },
  ],
};
