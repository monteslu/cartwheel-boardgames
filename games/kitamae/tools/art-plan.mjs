// Kitamae's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { KITAMAE_SEED: '5', KITAMAE_SEATS: 'c1,c2,c0,c1' };
export default {
  game: 'kitamae',
  entries: [
    { name: 'stage', cart: 'kitamae_auto.wasc', size: K, env: four, frames: 1400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('House10', [1.0, 0.9, 1.9], [0, 0.3, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Traveller', [-1.0, 0.9, 1.9], [0, 0.3, 0], 30, 1, 10) },
      { name: 'cover-c', cover: near('Traveller', [1.3, 1.4, 2.8], [0, 0.35, 0], 30, 1.4, 10) },
      { name: 'wide', cover: near('House10', [3.0, 3.0, 6.0], [2.0, 0, -0.5], 34, 2.5, 10) },
      { name: 'icon', cover: near('House10', [0.4, 0.8, 1.0], [0, 0.3, 0], 30, 0.6, 6) }] },
    // a person's turn
    { name: 'person', cart: 'kitamae.wasc', size: K, env: { KITAMAE_SEED: '3', KITAMAE_SEATS: 'p,c1', KITAMAE_HELP: '0' }, frames: 420 },
    { name: 'play-2', cart: 'kitamae_auto.wasc', size: K, env: { KITAMAE_SEED: '5' }, frames: 800 },
    { name: 'play-3', cart: 'kitamae_auto.wasc', size: K, env: four, frames: 1400 },
  ],
};
