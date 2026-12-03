// Crokinole's launcher art frames (scripts/art-shots.mjs): the staged board for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const held = (b, frames) => [{ ports: [{ [b]: true }], frames }];
export default {
  game: 'crokinole',
  entries: [
    { name: 'stage', cart: 'crokinole_auto.wasc', size: K, frames: 1500, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Board/Hole', [0.12, 0.07, 0.2], [0, 0.005, 0], 30, 0.08, 10) },
      { name: 'cover-b', cover: near('Board/PegTop', [0.1, 0.06, 0.16], [0, 0.005, 0], 30, 0.06, 10) },
      { name: 'wide', cover: near('Board/Hole', [0.25, 0.2, 0.45], [0, 0, -0.03], 34, 0.15, 10) },
      { name: 'icon', cover: near('Board/Hole', [0.04, 0.09, 0.08], [0, 0.005, 0], 30, 0.04, 6) }] },
    // a person's shot: the disc slid along the line, the charge held, the meter filling
    { name: 'person', cart: 'crokinole.wasc', size: K, env: { CRK_SEATS: 'p,c1', CRK_SEED: '3', CRK_TARGET: '1', CRK_IDLE: '0' },
      shots: [{ name: 'charge', steps: [...idle(60), { ports: [{ south: true }], frames: 3 }, ...idle(150), ...held('right', 14), ...idle(4), ...held('south', 64)], frames: 0 }] },
    { name: 'play-2', cart: 'crokinole_auto.wasc', size: K, frames: 900 },
    { name: 'play-3', cart: 'crokinole_auto.wasc', size: K, frames: 2600 },
  ],
};
