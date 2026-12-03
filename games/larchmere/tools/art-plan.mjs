// Larchmere's launcher art frames (scripts/art-shots.mjs): the staged estates for the cover, title, background and
// icon, and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'larchmere',
  entries: [
    { name: 'stage', cart: 'larchmere_auto.wasc', size: K, env: { LARCHMERE_SEED: '1' }, frames: 2400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Board', [3, 6, 9], [0, 0.4, 0], 30, 3, 10) },
      { name: 'cover-b', cover: near('Table/Centre', [2, 5, 8], [0, 0.3, -1], 30, 3, 10) },
      { name: 'wide', cover: near('Table/Board', [6, 9, 14], [2, 0.3, 0], 34, 4, 10) },
      { name: 'icon', cover: near('Table/Board', [1, 4, 4.5], [0, 0.4, 0], 30, 2, 6) }] },
    // a person's turn: a die chosen, then a space for it
    { name: 'person', cart: 'larchmere.wasc', size: K, env: { LARCHMERE_SEATS: 'p,c1', LARCHMERE_SEED: '5', LARCHMERE_FAST: '1' }, steps: idle(300), shots: [
      { name: 'start', frames: 1 },
      { name: 'die', steps: press('south', 20), frames: 1 },
      { name: 'space', steps: press('south', 18), frames: 1 }] },
    { name: 'play-3', cart: 'larchmere_auto.wasc', size: K, env: { LARCHMERE_SEED: '1' }, frames: 2400 },
    { name: 'play-4', cart: 'larchmere_auto.wasc', size: K, env: { LARCHMERE_SEED: '1' }, frames: 5200 },
  ],
};
