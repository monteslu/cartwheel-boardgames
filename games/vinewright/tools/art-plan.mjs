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
      { name: 'cover-c', cover: near('Table/Estate/Cellar', [1.8, 1.6, 3.2], [0, 0.4, 0], 30, 1.5, 10) },
      { name: 'cover-d', cover: near('Table/Estate/CrushPad', [1.8, 1.6, 3.2], [0, 0.4, 0], 30, 1.5, 10) },
      { name: 'cover-e', cover: near('Table/Estate/Soil2', [3.2, 1.8, 3.6], [0, 1.0, -1.6], 30, 2, 10) },
      { name: 'cover-f', cover: near('Table/Estate/Cellar', [1.4, 1.3, 2.6], [-0.2, 0.75, -0.3], 30, 1.4, 10) },
      { name: 'cover-g', cover: near('Table/Estate/Soil', [1.6, 1.4, 2.6], [0, 0.9, -0.6], 30, 1.2, 10) },
      { name: 'cover-h', cover: near('Table/Estate/Soil2', [1.4, 1.2, 2.2], [0, 0.9, -0.8], 30, 1.0, 10) },
      { name: 'bunch-0', cover: near('Estate/VineSlot/Vine/Bunch', [1.1, 1.3, 2.9], [-0.5, 0.95, 0.3], 30, 2.2, 5) },
      { name: 'bunch-1', cover: near('Estate/VineSlot17/Vine/Bunch', [1.1, 1.3, 2.9], [-0.5, 0.95, 0.3], 30, 2.2, 5) },
      { name: 'bunch-2', cover: near('Estate5/VineSlot9/Vine/Bunch', [1.1, 1.3, 2.9], [-0.5, 0.95, 0.3], 30, 2.2, 5) },
      { name: 'bunch-3', cover: near('Estate5/VineSlot17/Vine/Bunch', [1.1, 1.3, 2.9], [-0.5, 0.95, 0.3], 30, 2.2, 5) },
      { name: 'purple', cover: near('Estate5/VineSlot18/Vine/Bunch', [1.1, 1.3, 2.9], [-0.5, 0.95, 0.3], 30, 2.2, 5) },
      { name: 'purple-b', cover: near('Estate5/VineSlot18/Vine/Bunch', [0.3, 1.15, 2.3], [-0.5, 0.95, 0.3], 30, 2.0, 5) },
      { name: 'wide', cover: near('Table/Estate/Soil', [7.0, 6.0, 14.0], [6.0, 0, 2.0], 34, 6, 10) },
      { name: 'icon', cover: near('Table/Estate/Soil', [1.0, 1.6, 3.2], [0, 0.8, -1.2], 30, 1.5, 6) }] },
    // a person's turn
    { name: 'person', cart: 'vinewright.wasc', size: K, env: { VINEWRIGHT_SEED: '3', VINEWRIGHT_SEATS: 'p,c1' }, frames: 520 },
    { name: 'play-2', cart: 'vinewright_auto.wasc', size: K, env: { VINEWRIGHT_SEED: '1' }, frames: 1150 },
    { name: 'play-3', cart: 'vinewright_auto.wasc', size: K, env: { VINEWRIGHT_SEED: '1' }, frames: 3300 },
  ],
};
