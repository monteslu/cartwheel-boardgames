// Rose Window's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'rosewindow',
  entries: [
    { name: 'stage', cart: 'rosewindow_auto.wasc', size: K, env: { ROSEWINDOW_SEED: '3' }, frames: 2400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Window3', [1.2, 0.9, 5.0], [0, 0.2, 0], 30, 2, 10) },
      { name: 'cover-b', cover: near('Table/Window5', [-1.2, 1.4, 5.0], [0, 0.2, 0], 30, 2, 10) },
      { name: 'wide', cover: near('Table/Window3', [3.5, 2.5, 8.5], [2, 0, -1], 34, 3, 10) },
      { name: 'icon', cover: near('Table/Window3', [0.3, 0.6, 3.4], [0, 0.1, 0], 30, 1.2, 6) }] },
    // a person's turn: a frame chosen; then a die taken, its ghost on the window
    { name: 'person', cart: 'rosewindow.wasc', size: K, env: { ROSEWINDOW_SEATS: 'p,c1', ROSEWINDOW_SEED: '5' }, steps: idle(300), shots: [
      { name: 'frames', steps: press('right', 20), frames: 1 },
      { name: 'ghost', steps: [...press('south', 30), ...idle(700), ...press('south', 20)], frames: 1 },
      { name: 'later', steps: [...press('south', 40), ...idle(900)], frames: 1 }] },
    { name: 'play-3', cart: 'rosewindow_auto.wasc', size: K, env: { ROSEWINDOW_SEED: '3' }, frames: 2400 },
    { name: 'play-4', cart: 'rosewindow_auto.wasc', size: K, env: { ROSEWINDOW_SEED: '3' }, frames: 5200 },
  ],
};
