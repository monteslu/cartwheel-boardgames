// Saltmark's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { SALTMARK_SEED: '9', SALTMARK_SEATS: 'c1,c2,c0,c1' };
export default {
  game: 'saltmark',
  entries: [
    { name: 'stage', cart: 'saltmark_auto.wasc', size: K, env: four, frames: 1250, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Office', [1.0, 1.0, 2.0], [0, 0.3, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Trader', [-1.0, 1.0, 2.0], [0, 0.3, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Office', [3.0, 3.2, 6.0], [1.5, 0, -1.0], 34, 2.5, 10) },
      { name: 'icon', cover: near('Office', [0.4, 0.8, 1.0], [0, 0.3, 0], 30, 0.6, 6) }] },
    // a person's turn
    { name: 'person', cart: 'saltmark.wasc', size: K, env: { SALTMARK_SEED: '3', SALTMARK_SEATS: 'c1,p', SALTMARK_HELP: '0' }, frames: 420 },
    { name: 'play-2', cart: 'saltmark_auto.wasc', size: K, env: { SALTMARK_SEED: '5' }, frames: 950 },
    { name: 'play-3', cart: 'saltmark_auto.wasc', size: K, env: four, frames: 1350 },
    { name: 'play-4', cart: 'saltmark_auto.wasc', size: K, env: { SALTMARK_SEED: '5', SALTMARK_SEATS: 'c2,c0' }, frames: 1320 },
  ],
};
