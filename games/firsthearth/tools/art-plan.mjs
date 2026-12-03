// First Hearth's launcher art frames (scripts/art-shots.mjs): the staged board for the cover, title, background and
// icon, and the screenshots at 4K (make-cart-art.sh cuts each around what it shows).
import { plan, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'firsthearth',
  entries: [
    { name: 'stage', cart: 'firsthearth_auto.wasc', size: K, env: { FIRSTHEARTH_NO_HUD: '1' }, frames: 2700, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Kin1_3', [1.4, 1.0, 2.2], [0, 0.25, 0], 30, 1.5, 10) },
      { name: 'cover-b', cover: near('Table/Kin2_2', [0.6, 1.2, 2.6], [0, 0.3, -1.0], 30, 3, 8) },
      { name: 'cover-d', env: { BK_COVER: '-1.6,1.1,7.6,-2.3,0.35,3.6,30,2.2,8' } },
      { name: 'cover-c', cover: near('Table/Hut19', [1.0, 1.0, 2.0], [0, 0.25, 0], 30, 1.2, 10) },
      { name: 'wide', cover: near('Table/Ember', [3.0, 3.4, 6.0], [0.5, 0.2, -1.0], 34, 2.5, 10) },
      { name: 'icon', cover: near('Table/Kin1_3', [0.35, 0.6, 0.9], [0, 0.25, 0], 30, 0.6, 6) }] },
    // a person's turn: the cursor on a place, its ghost kin and the line that says what it gives
    { name: 'person', cart: 'firsthearth.wasc', size: K, env: { FIRSTHEARTH_SEATS: 'p,c1,c2', FIRSTHEARTH_SEED: '5' },
      steps: plan([[30, 'south'], [200, 'right']], 215) },
    { name: 'play-2', cart: 'firsthearth_auto.wasc', size: K, frames: 1500 },
    { name: 'play-3', cart: 'firsthearth_auto.wasc', size: K, frames: 2700 },
    { name: 'play-4', cart: 'firsthearth_auto.wasc', size: K, frames: 4300 },
  ],
};
