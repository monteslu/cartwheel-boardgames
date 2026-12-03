// Lampline's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'lampline',
  entries: [
    // a lit train car on its route, the station behind
    { name: 'stage', cart: 'lampline_auto.wasc', size: K, frames: 7200, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Car', [0.8, 0.55, 1.3], [0, 0.15, 0], 30, 0.7, 10) },
      { name: 'cover-b', cover: near('Table/Car2', [-0.9, 0.6, 1.3], [0, 0.15, 0], 30, 0.7, 10) },
      { name: 'wide', cover: near('Table/Car', [3.0, 3.2, 6.0], [1.5, 0, -1.0], 34, 2.5, 10) },
      { name: 'icon', cover: near('Table/Car', [0.35, 0.45, 0.7], [0, 0.15, 0], 30, 0.4, 6) }] },
    // a person's turn
    { name: 'person', cart: 'lampline.wasc', size: K, env: { LAMPLINE_SEATS: 'p:c1:c1', LAMPLINE_MAP: '1', LAMPLINE_SEED: '21' },
      steps: plan([200, 260, 320, 380, 440, 500, 560, 620].map((f) => [f, 'south']), 2400) },
    { name: 'play-2', cart: 'lampline.wasc', size: K, env: { LAMPLINE_SEATS: 'c1:c2:c1', LAMPLINE_MAP: '2', LAMPLINE_SEED: '4', LAMPLINE_FAST: '1' }, frames: 3600 },
    { name: 'play-3', cart: 'lampline_auto.wasc', size: K, frames: 6200 },
  ],
};
