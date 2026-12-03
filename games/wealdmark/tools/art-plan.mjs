// Wealdmark's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'wealdmark',
  entries: [
    { name: 'stage', cart: 'wealdmark_auto.wasc', size: K, env: { WEALDMARK_SEED: '3' }, frames: 3000, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Land/Tile38', [1.2, 1.3, 2.4], [0, 0.15, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Land/GhostWarden2', [1.0, 1.0, 2.0], [0, 0.2, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Land/Tile38', [2.6, 3.0, 5.0], [0, 0, -0.8], 34, 2, 10) },
      { name: 'icon', cover: near('Land/Tile38', [0.4, 1.1, 1.1], [0, 0.15, 0], 30, 0.6, 6) }] },
    // a person's turn: the tile to lay, the squares it may go lit
    { name: 'person', cart: 'wealdmark.wasc', size: K, env: { WEALDMARK_SEATS: 'p,c1', WEALDMARK_SEED: '5' }, steps: idle(240), shots: [
      { name: 'lay', steps: press('right', 20), frames: 1 },
      { name: 'later', steps: [...press('south', 30), ...idle(600)], frames: 1 }] },
    { name: 'play-3', cart: 'wealdmark_auto.wasc', size: K, env: { WEALDMARK_SEED: '3' }, frames: 1900 },
    { name: 'play-4', cart: 'wealdmark_auto.wasc', size: K, env: { WEALDMARK_SEED: '3' }, frames: 3300 },
  ],
};
