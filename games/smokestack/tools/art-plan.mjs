// Smokestack's launcher art frames (scripts/art-shots.mjs): the staged valley for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { SMOKESTACK_SEATS: 'c1:c2:c0:c1', SMOKESTACK_SEED: '5' };
export default {
  game: 'smokestack',
  entries: [
    { name: 'stage', cart: 'smokestack.wasc', size: K, env: four, frames: 950, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('BoardLarge/Good29', [0.8, 0.75, 1.5], [0, 0.1, 0], 30, 0.6, 10) },
      { name: 'cover-b', cover: near('BoardLarge/Good21', [-0.8, 0.75, 1.5], [0, 0.1, 0], 30, 0.6, 10) },
      { name: 'wide', cover: near('Train', [2.2, 1.8, 3.6], [0.3, 0.1, -0.6], 34, 1.5, 10) },
      { name: 'icon', cover: near('BoardLarge/Good29', [0.3, 0.5, 0.6], [0, 0.1, 0], 30, 0.35, 6) }] },
    // a person's turn: the auction, the plaque to bid on lit
    { name: 'person', cart: 'smokestack.wasc', size: K, env: { SMOKESTACK_SEATS: 'p,c1', SMOKESTACK_SEED: '7' }, steps: [...idle(60), ...press('south', 30)] },
    { name: 'play-2', cart: 'smokestack.wasc', size: K, env: four, frames: 650 },
    { name: 'play-3', cart: 'smokestack.wasc', size: K, env: four, frames: 1150 },
    { name: 'play-4', cart: 'smokestack.wasc', size: K, env: { SMOKESTACK_SEATS: 'c2:c1', SMOKESTACK_SEED: '9' }, frames: 700 },
  ],
};
