// Atlas March's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'atlasmarch',
  entries: [
    { name: 'stage', cart: 'atlasmarch_auto.wasc', size: K, env: { ATLASMARCH_SEED: '5' }, frames: 3000, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Piece', [1.0, 0.9, 1.9], [0, 0.25, 0], 30, 1, 10) },
      { name: 'cover-b', cover: near('Die', [0.8, 0.8, 1.6], [0, 0, 0], 30, 0.8, 10) },
      { name: 'cover-c', cover: near('Die', [0.9, 1.3, 2.4], [0, 0.6, -0.9], 30, 1.2, 10) },
      { name: 'wide', cover: near('Piece', [3.5, 3.5, 7.0], [3.0, 0, -1.0], 34, 3, 10) },
      { name: 'icon', cover: near('Piece', [0.4, 0.8, 1.0], [0, 0.25, 0], 30, 0.6, 6) }] },
    // a person's turn
    { name: 'person', cart: 'atlasmarch.wasc', size: K, env: { ATLASMARCH_SEED: '3', ATLASMARCH_SEATS: 'p,c1,c2', ATLASMARCH_HELP: '0' }, frames: 300 },
    { name: 'play-2', cart: 'atlasmarch_auto.wasc', size: K, env: { ATLASMARCH_SEED: '9', ATLASMARCH_SEATS: 'c1,c2,c0,c1', ATLASMARCH_GOAL: '1' }, frames: 700 },
    { name: 'play-3', cart: 'atlasmarch_auto.wasc', size: K, env: { ATLASMARCH_SEED: '5', ATLASMARCH_SEATS: 'c2,c0' }, frames: 2200 },
  ],
};
