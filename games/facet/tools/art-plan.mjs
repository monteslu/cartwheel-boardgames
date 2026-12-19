// Facet's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots: whole 4K frames as a player sees them.
import { press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
export default {
  game: 'facet',
  entries: [
    { name: 'glint', cart: 'facet_auto.wasc', size: K, steps: idle(600), stop: { field: 'bk.accents', atLeast: 1, every: 1 }, shots: [{ name: 'a', frames: 6 }, { name: 'b', frames: 4 }, { name: 'c', frames: 4 }] },
    { name: 'stage', cart: 'facet_auto.wasc', size: K, env: { FACET_NO_HUD: '1' }, frames: 2400, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Stone0', [0.7, 0.8, 1.4], [0, 0.18, 0], 30, 0.6, 10) },
      { name: 'cover-b', cover: near('Stone1', [0.7, 0.8, 1.4], [0, 0.18, 0], 30, 0.6, 10) },
      { name: 'wide', cover: near('Tray', [1.8, 1.9, 3.6], [0, 0.1, -0.5], 34, 1.6, 10) },
      { name: 'icon', cover: near('Stone0', [0.25, 0.55, 0.6], [0, 0.18, 0], 30, 0.4, 6) }] },
    // a person's turn: a commission chosen and lifted, the Set aside plaque lit
    { name: 'person', cart: 'facet.wasc', size: K, env: { FACET_SEATS: 'p:c0' },
      steps: [...idle(120), ...press('south', 23), ...press('right', 8), ...press('right', 8), ...press('south', 42)] },
    { name: 'play-2', cart: 'facet_auto.wasc', size: K, frames: 3000 },
    { name: 'play-3', cart: 'facet_auto.wasc', size: K, frames: 330 },
  ],
};
