// Tramontane's launcher art frames (scripts/art-shots.mjs): the staged chart for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'tramontane',
  entries: [
    { name: 'stage', cart: 'tramontane_auto.wasc', size: K, frames: 2400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Ship0', [0.9, 0.9, 1.9], [0, 0.3, 0], 30, 0.8, 10) },
      { name: 'cover-b', cover: near('Ship2', [-0.9, 0.8, 1.7], [0, 0.3, 0], 30, 0.8, 10) },
      { name: 'wide', cover: near('Chart', [2.2, 2.4, 4.6], [0, 0, -0.6], 34, 2, 10) },
      { name: 'icon', cover: near('Ship0', [0.4, 0.7, 1.0], [0, 0.3, 0], 30, 0.5, 6) }] },
    // a person's turn: a wind card taken and a ship chosen, its ghost where it would sail; then the computer's reply
    { name: 'person', cart: 'tramontane.wasc', size: K, env: { TRAMONTANE_SEATS: 'p:c1', TRAMONTANE_SEED: '2026' }, steps: idle(60), shots: [
      { name: 'ghost', steps: plan([[5, 'south'], [25, 'south'], [45, 'east'], [65, 'south'], [85, 'south'], [105, 'right']], 120), frames: 1 },
      { name: 'reply', steps: [...plan([[5, 'south']], 40), ...idle(420)], frames: 1 }] },
    { name: 'play-3', cart: 'tramontane_auto.wasc', size: K, frames: 2400 },
    { name: 'play-4', cart: 'tramontane_auto.wasc', size: K, frames: 4800 },
  ],
};
