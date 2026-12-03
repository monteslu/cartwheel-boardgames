// Fever Line's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'feverline',
  entries: [
    // a clinic in a city, its halo, the fever cubes nearby
    { name: 'stage', cart: 'feverline_auto.wasc', size: K, frames: 2400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Clinic', [0.9, 0.8, 1.6], [0, 0.2, 0], 30, 0.9, 10) },
      { name: 'cover-b', cover: near('Table/Clinic2', [-0.9, 0.8, 1.6], [0, 0.2, 0], 30, 0.9, 10) },
      { name: 'cover-c', cover: near('Table/Cube46', [0.9, 0.9, 1.7], [0, 0.1, 0], 30, 0.9, 10) },
      { name: 'wide', cover: near('Table/Clinic', [3.0, 3.0, 6.0], [-1.0, 0, -1.0], 34, 2.5, 10) },
      { name: 'icon', cover: near('Table/Clinic', [0.4, 0.6, 0.9], [0, 0.2, 0], 30, 0.5, 6) }] },
    // a person's turn
    { name: 'person', cart: 'feverline.wasc', size: K, env: { FEVERLINE_SEATS: 'p:c1', FEVERLINE_SETUP: '0', FEVERLINE_SEED: '7' }, steps: [...idle(150), ...press('south', 40), ...idle(60), ...press('right', 30)] },
    { name: 'play-2', cart: 'feverline_auto.wasc', size: K, frames: 2250 },
    { name: 'play-3', cart: 'feverline_auto.wasc', size: K, frames: 3300 },
  ],
};
