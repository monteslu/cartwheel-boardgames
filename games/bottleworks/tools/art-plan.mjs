// Bottleworks' launcher art frames (scripts/art-shots.mjs): the staged works for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const four = { BOTTLEWORKS_SEATS: 'c1,c2,c0,c1', BOTTLEWORKS_SEED: '4', BOTTLEWORKS_FAST: '1' };
export default {
  game: 'bottleworks',
  entries: [
    // four works in round three: bottlers turning, robot arms swinging; cover-b, the cover's hero, is the bottles on a
    // carousel up close
    { name: 'stage', cart: 'bottleworks_auto.wasc', size: K, env: four, steps: idle(40000), stop: { field: 'bw.round', atLeast: 3, every: 10 }, frames: 150, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Tile4/Model/Carousel', [0.9, 1.0, 1.8], [0, 0.2, 0], 30, 0.9, 10) },
      { name: 'cover-b', cover: near('Tile9/Model/Carousel', [-0.15, 0.45, 1.45], [-0.03, 0.15, 0.2], 15, 0.5, 6) },
      { name: 'wide', cover: near('Tile4/Model/Carousel', [2.6, 2.8, 5.0], [0.6, 0, -0.8], 34, 2.2, 10) },
      { name: 'icon', cover: near('Tile4/Model/Carousel', [0.35, 0.75, 0.9], [0, 0.2, 0], 30, 0.5, 6) }] },
    { name: 'play-1', cart: 'bottleworks_auto.wasc', size: K, env: four, steps: idle(40000), stop: { field: 'bw.round', atLeast: 3, every: 10 }, frames: 150 },
    // a person's choice: the order auction's plates lit, the tile under the cursor ringed
    { name: 'person', cart: 'bottleworks.wasc', size: K, env: { BOTTLEWORKS_SEATS: 'p:c1:c0', BOTTLEWORKS_SEED: '3', BOTTLEWORKS_HELP: '0' }, frames: 400 },
    // three works building in round two
    { name: 'play-3', cart: 'bottleworks_auto.wasc', size: K, env: { BOTTLEWORKS_SEED: '9', BOTTLEWORKS_FAST: '1' }, steps: idle(40000), stop: { field: 'bw.round', atLeast: 2, every: 10 }, frames: 120 },
  ],
};
