// Sevenfold Vale's launcher art frames (scripts/art-shots.mjs): the staged vale for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { SEVENFOLDVALE_SEATS: 'c1:c2:c0:c1', SEVENFOLDVALE_SEED: '5' };
export default {
  game: 'sevenfoldvale',
  entries: [
    { name: 'stage', cart: 'sevenfoldvale.wasc', size: K, env: { ...four, SEVENFOLDVALE_CLEAN: '1' }, frames: 800, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Building', [1.0, 1.0, 1.9], [0, 0.2, 0], 30, 0.8, 10) },
      { name: 'cover-b', cover: near('Building2', [-1.0, 1.1, 1.9], [0, 0.2, 0], 30, 0.8, 10) },
      { name: 'wide', cover: near('Building', [2.4, 2.4, 4.4], [0.3, 0.1, -0.6], 34, 1.8, 10) },
      { name: 'icon', cover: near('Building', [0.35, 0.8, 0.8], [0, 0.2, 0], 30, 0.5, 6) }] },
    // a person's turn: the folk to choose lit
    { name: 'person', cart: 'sevenfoldvale.wasc', size: K, env: { SEVENFOLDVALE_SEATS: 'p,c1', SEVENFOLDVALE_SEED: '7' }, steps: [...idle(60), ...press('south', 30)] },
    { name: 'play-2', cart: 'sevenfoldvale.wasc', size: K, env: four, frames: 430 },
    { name: 'play-3', cart: 'sevenfoldvale.wasc', size: K, env: four, frames: 780 },
    { name: 'play-4', cart: 'sevenfoldvale.wasc', size: K, env: { SEVENFOLDVALE_SEATS: 'c2:c1', SEVENFOLDVALE_SEED: '9' }, frames: 300 },
  ],
};
