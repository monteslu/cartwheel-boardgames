// Mandible's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'mandible',
  entries: [
    { name: 'stage', cart: 'mandible_auto.wasc', size: K, frames: 2400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Piece2', [1.0, 1.3, 2.2], [0, 0.25, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Piece1', [-1.2, 1.2, 2.0], [0, 0.25, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Piece0', [2.2, 2.6, 4.4], [0, 0.2, 0], 32, 2, 10) },
      { name: 'icon', cover: near('Piece2', [0.45, 1.1, 1.1], [0, 0.25, 0], 30, 0.6, 6) }] },
    // a person's turn: a piece taken from the tray, its ghost where it would go; then the computer's reply
    { name: 'person', cart: 'mandible.wasc', size: K, env: { MANDIBLE_SEATS: 'p:c1', MANDIBLE_SEED: '7' }, steps: idle(60), shots: [
      { name: 'ghost', steps: plan([[5, 'south'], [25, 'south'], [45, 'east'], [65, 'south'], [85, 'right']], 100), frames: 1 },
      { name: 'reply', steps: [...plan([[5, 'south']], 40), ...idle(420)], frames: 1 }] },
    { name: 'play-3', cart: 'mandible_auto.wasc', size: K, frames: 2400 },
    { name: 'play-4', cart: 'mandible_auto.wasc', size: K, frames: 5200 },
  ],
};
