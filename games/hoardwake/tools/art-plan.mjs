// Hoardwake's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'hoardwake',
  entries: [
    // the dragon over its hoard, close
    { name: 'stage', cart: 'hoardwake_auto.wasc', size: K, env: { HOARDWAKE_SEED: '4' }, frames: 3000, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Board/Dragon/Head', [2.4, 2.8, 8.0], [0, -0.4, 0], 30, 3, 10) },
      { name: 'cover-b', cover: near('Board/Dragon/Head', [-2.6, 3.2, 8.5], [0, -0.6, 1.0], 30, 3, 10) },
      { name: 'wide', cover: near('Board/Dragon/Head', [3.0, 3.5, 9.0], [0, -1.0, 4.0], 34, 3, 10) },
      { name: 'icon', cover: near('Board/Dragon/Head', [1.6, 2.0, 5.2], [0, -0.2, 0], 30, 2, 6) }] },
    // a person's turn: the card closed, the cursor on a room next to the gate: its ring, the ghost, the tunnel's cost
    { name: 'person', cart: 'hoardwake.wasc', size: K, env: { HOARDWAKE_SEATS: 'p:c1:c1', HOARDWAKE_SEED: '21' },
      steps: plan([[260, 'south'], [330, 'left'], [350, 'down']], 420) },
    { name: 'play-2', cart: 'hoardwake_auto.wasc', size: K, env: { HOARDWAKE_SEED: '4' }, frames: 1300 },
    { name: 'play-3', cart: 'hoardwake_auto.wasc', size: K, env: { HOARDWAKE_SEED: '4' }, frames: 3700 },
  ],
};
