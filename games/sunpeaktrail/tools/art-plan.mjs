// Sunpeak Trail's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'sunpeaktrail',
  entries: [
    { name: 'stage', cart: 'sunpeaktrail_auto.wasc', size: K, env: { SUNPEAKTRAIL_SEED: '4' }, frames: 1800, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Explorer0', [1.0, 0.8, 1.9], [0, 0.3, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Table/Explorer1', [1.0, 0.8, 1.9], [0, 0.3, 0], 30, 1, 10) },
      { name: 'wide', cover: near('Table/Explorer0', [3.0, 3.0, 6.0], [1.0, 0, -2.0], 34, 2.5, 10) },
      { name: 'icon', cover: near('Table/Explorer0', [0.4, 0.7, 1.0], [0, 0.3, 0], 30, 0.6, 6) }] },
    // a person's turn: the trail ahead, a step lit
    { name: 'person', cart: 'sunpeaktrail.wasc', size: K, env: { SUNPEAKTRAIL_SEATS: 'p', SUNPEAKTRAIL_RIVALS: '1', SUNPEAKTRAIL_LEVEL: '0', SUNPEAKTRAIL_SEED: '11' }, steps: [...idle(300), ...press('right', 30)] },
    // its first move: Begin on the setup card, then the trail with the reachable steps lit
    { name: 'person-b', cart: 'sunpeaktrail.wasc', size: K, env: { SUNPEAKTRAIL_SEATS: 'p', SUNPEAKTRAIL_RIVALS: '1', SUNPEAKTRAIL_LEVEL: '0', SUNPEAKTRAIL_SEED: '11' },
      steps: [...idle(300), ...press('down', 20), ...press('down', 20), ...press('down', 20), ...press('south', 60), ...idle(120), ...press('south', 60), ...idle(200), ...press('right', 30)] },
    { name: 'play-2', cart: 'sunpeaktrail_auto.wasc', size: K, env: { SUNPEAKTRAIL_SEED: '4' }, frames: 2500 },
    { name: 'play-3', cart: 'sunpeaktrail_auto.wasc', size: K, env: { SUNPEAKTRAIL_SEED: '8', SUNPEAKTRAIL_ROUTE: '1' }, frames: 1200 },
  ],
};
