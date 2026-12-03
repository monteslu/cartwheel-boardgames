// Tideholm's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const wild = { TIDEHOLM_SEATS: 'c1:c2:c0:c1', TIDEHOLM_MAP: 'wild', TIDEHOLM_SEED: '5' };
export default {
  game: 'tideholm',
  entries: [
    { name: 'stage', cart: 'tideholm_auto.wasc', size: K, env: wild, frames: 1300, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Corsair', [1.0, 0.9, 1.9], [0, 0.25, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Building', [1.0, 1.0, 1.9], [0, 0.25, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Corsair', [3.0, 3.0, 6.0], [2.0, 0, -0.5], 34, 2.5, 10) },
      { name: 'icon', cover: near('Corsair', [0.4, 0.8, 1.0], [0, 0.2, 0], 30, 0.6, 6) }] },
    // a person's turn
    { name: 'person', cart: 'tideholm.wasc', size: K, env: { TIDEHOLM_SEATS: 'p,c1,c1', TIDEHOLM_SEED: '7' }, steps: [...idle(300), ...press('right', 30)] },
    { name: 'play-2', cart: 'tideholm_auto.wasc', size: K, env: wild, frames: 1300 },
    { name: 'play-3', cart: 'tideholm_auto.wasc', size: K, env: wild, frames: 3100 },
  ],
};
