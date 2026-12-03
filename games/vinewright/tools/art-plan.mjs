// Vinewright's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'vinewright',
  entries: [
    { name: 'stage', cart: 'vinewright_auto.wasc', size: K, env: { VINEWRIGHT_SEED: '1' }, frames: 3300, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Estate/Soil', [2.5, 2.2, 5.0], [0, 0.8, -1.2], 30, 2, 10) },
      { name: 'cover-b', cover: near('Table/Estate/Building', [2.5, 2.4, 5.0], [0, 0.5, 0], 30, 2, 10) },
      { name: 'wide', cover: near('Table/Estate/Soil', [7.0, 6.0, 14.0], [6.0, 0, 2.0], 34, 6, 10) },
      { name: 'icon', cover: near('Table/Estate/Soil', [1.0, 1.6, 3.2], [0, 0.8, -1.2], 30, 1.5, 6) }] },
    // a person's turn
    { name: 'person', cart: 'vinewright.wasc', size: K, env: { VINEWRIGHT_SEED: '3', VINEWRIGHT_SEATS: 'p,c1' }, frames: 520 },
    { name: 'play-2', cart: 'vinewright_auto.wasc', size: K, env: { VINEWRIGHT_SEED: '1' }, frames: 1150 },
    { name: 'play-3', cart: 'vinewright_auto.wasc', size: K, env: { VINEWRIGHT_SEED: '1' }, frames: 3300 },
  ],
};
