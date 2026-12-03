// Ashlar's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { ASHLAR_SEED: '9', ASHLAR_SEATS: 'c1,c2,c0,c1', ASHLAR_ONE_MATCH: '1', ASHLAR_PAUSE_AT: '3:4' };
export default {
  game: 'ashlar',
  entries: [
    // a wonder and its city in age III (the match pauses at age III, pick 4)
    { name: 'stage', cart: 'ashlar_auto.wasc', size: K, env: four, frames: 9000, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Plinth', [1.2, 1.2, 2.4], [0, 0.6, 0], 30, 1.2, 10) },
      { name: 'cover-b', cover: near('Plinth2', [1.2, 1.2, 2.4], [0, 0.6, 0], 30, 1.2, 10) },
      { name: 'cover-c', cover: near('Plinth2', [2.2, 2.0, 4.4], [0, 0.9, 0], 30, 2, 10) },
      { name: 'icon-b', cover: near('Plinth2', [1.4, 1.5, 3.0], [0, 0.9, 0], 30, 1.5, 6) },
      { name: 'cover-d', cover: near('Plinth2', [1.9, 2.9, 3.1], [0.4, 0.4, 0.9], 30, 2.5, 8) },
      { name: 'cover-e', cover: near('Plinth2', [-1.6, 2.6, 3.2], [-0.2, 0.5, 0.8], 30, 2.5, 8) },
      { name: 'cover-f', cover: near('Plinth2', [2.6, 3.8, 4.6], [0.2, 0.7, 0.5], 30, 3, 8) },
      { name: 'cover-g', cover: near('Plinth2', [3.4, 3.2, 3.4], [0.2, 0.7, 0.3], 30, 3, 8) },
      { name: 'wide', cover: near('Plinth', [4.0, 3.5, 6.5], [3.5, 0.3, -1.0], 34, 3, 10) },
      { name: 'icon', cover: near('Plinth', [0.5, 1.0, 1.4], [0, 0.6, 0], 30, 0.8, 6) }] },
    { name: 'play-1', cart: 'ashlar_auto.wasc', size: K, env: { ASHLAR_SEED: '5', ASHLAR_ONE_MATCH: '1', ASHLAR_PAUSE_AT: '2:3' }, frames: 9000 },
    { name: 'play-2', cart: 'ashlar_auto.wasc', size: K, env: four, frames: 9000 },
    // a person's first pick: the how-to card closed, the cursor on a card, its words
    { name: 'person', cart: 'ashlar.wasc', size: K, env: { ASHLAR_SEATS: 'p,c1,c1', ASHLAR_SEED: '3' }, steps: [...idle(150), ...press('south', 60), ...idle(200), ...press('right', 60)] },
  ],
};
