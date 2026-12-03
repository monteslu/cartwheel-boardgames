// Northlight Fair's launcher art frames (scripts/art-shots.mjs): the staged fair for the cover, title, background
// and icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const tap = (b, after) => [{ ports: [{ [b]: true }], frames: 3 }, { frames: after }];
export default {
  game: 'northlightfair',
  entries: [
    { name: 'stage', cart: 'northlightfair_auto.wasc', size: K, env: { NF_SEED: '11' }, frames: 3000, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('LanternBase0', [2.0, 1.2, 3.8], [0, 0.65, 0], 30, 1.5, 10) },
      { name: 'cover-b', cover: near('Bell', [-2.4, 0.5, 4.2], [0, 0, 0], 30, 1.5, 10) },
      { name: 'wide', cover: near('LanternBase0', [3.5, 2.2, 6.5], [2.5, 0.3, 1.5], 34, 3, 10) },
      { name: 'icon', cover: near('LanternBase0', [1.1, 0.9, 2.2], [0, 0.6, 0], 30, 1, 6) }] },
    // a person's sale: one good drawn, the computer's turn, the bell rung, and the person bidding its stone over the row
    { name: 'person', cart: 'northlightfair.wasc', size: K, env: { NF_SEATS: 'p:c1', NF_SEED: '3', NF_SKIP_HOWTO: '1', NF_FAST: '1' },
      steps: [...idle(60), ...tap('south', 150), ...tap('south', 150), ...tap('right', 30), ...tap('south', 160), ...tap('left', 20), ...tap('left', 40)] },
    // three computer traders mid-fair: the row filled (four goods on the track), then later in the fair
    { name: 'play-2', cart: 'northlightfair_auto.wasc', size: K, env: { NF_SEED: '11' }, steps: idle(20000), stop: { field: 'nf.track_n', equals: 4, every: 10 }, frames: 40 },
    { name: 'play-3', cart: 'northlightfair_auto.wasc', size: K, env: { NF_SEED: '11' }, frames: 9000 },
  ],
};
