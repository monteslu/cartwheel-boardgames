// Lantern Harbor's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'lanternharbor',
  entries: [
    { name: 'stage', cart: 'lanternharbor_auto.wasc', size: K, env: { LANTERNHARBOR_SEED: '1' }, frames: 3600, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Harbour/Boat0', [3.0, 2.4, 6.5], [1.5, 1.2, 0], 30, 3, 10) },
      { name: 'cover-b', cover: near('Lamp0', [2.0, 1.0, 4.5], [0, 0, 0], 30, 2, 10) },
      { name: 'cover-c', cover: near('Harbour/Boat0', [4.5, 1.8, 7.5], [2.0, 0.8, 0], 30, 3, 10) },
      { name: 'cover-d', cover: near('Harbour/Boat0', [8.0, 1.8, 6.0], [3.0, 0.8, -0.5], 30, 3, 10) },
      { name: 'cover-e', cover: near('Harbour/Boat0', [2.5, 5.0, 3.5], [1.5, 0.4, -0.3], 30, 3, 8) },
      { name: 'cover-f', cover: near('Harbour/Boat0', [6.0, 5.5, 4.0], [3.0, 0.4, -0.5], 30, 3, 8) },
      { name: 'cover-g', cover: near('Harbour/Boat0', [4.0, 9.0, 9.0], [1.5, 0, -0.5], 30, 6, 8) },
      { name: 'cover-h', cover: near('Harbour/Boat0', [10.0, 7.0, 8.0], [2.5, 0, -0.5], 30, 6, 8) },
      { name: 'cover-i', cover: near('Harbour/Boat0', [-6.0, 2.6, 3.2], [3.0, 0.6, -0.6], 30, 5, 8) },
      { name: 'cover-j', cover: near('Harbour/Boat0', [3.0, 3.2, 5.5], [1.5, 0.8, -1.5], 30, 4, 8) },
      { name: 'cover-k', cover: near('Harbour/Boat0', [1.5, 9.0, 6.0], [1.5, 0, -1.0], 30, 6, 6) },
      { name: 'cover-l', cover: near('Harbour/Boat0', [-4.5, 5.0, 0.5], [1.8, 0, -0.4], 30, 5, 8) },
      { name: 'cover-m', cover: near('Harbour/Boat0', [-4.0, 4.0, -1.8], [2.0, 0.2, -0.2], 30, 5, 8) },
      { name: 'wide', cover: near('Harbour/Boat0', [8.0, 7.0, 16.0], [6.0, 0, 2.0], 34, 8, 10) },
      { name: 'icon', cover: near('Harbour/Boat0', [1.8, 2.0, 4.0], [1.5, 1.2, 0], 30, 2, 6) }] },
    // a person's turn
    { name: 'person', cart: 'lanternharbor.wasc', size: K, env: { LANTERNHARBOR_SEATS: 'p,c1', LANTERNHARBOR_SEED: '5', LANTERNHARBOR_FAST: '1' }, steps: [...idle(300), ...press('right', 30)] },
    { name: 'play-2', cart: 'lanternharbor_auto.wasc', size: K, env: { LANTERNHARBOR_SEED: '1' }, frames: 2100 },
    { name: 'play-3', cart: 'lanternharbor_auto.wasc', size: K, env: { LANTERNHARBOR_SEED: '1' }, frames: 2900 },
  ],
};
