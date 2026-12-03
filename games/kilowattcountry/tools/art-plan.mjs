// Kilowatt Country's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const usa = { KILOWATTCOUNTRY_SEED: '5', KILOWATTCOUNTRY_MAP: 'usa' };
export default {
  game: 'kilowattcountry',
  entries: [
    { name: 'stage', cart: 'kilowattcountry_auto.wasc', size: K, env: usa, frames: 3800, pause: true, tree: true, shots: [
      { name: 'cover', cover: near('Table/Glow', [0.9, 0.8, 1.7], [0, 0.2, 0], 30, 0.9, 10) },
      { name: 'cover-b', cover: near('Table/Plant0', [0.9, 1.0, 1.8], [0, 0.1, 0], 30, 0.9, 10) },
      { name: 'cover-c', cover: near('Table/Fuel', [0.8, 0.7, 1.5], [0, 0.1, 0], 30, 0.8, 10) },
      { name: 'cover-d', cover: near('Table/Glow', [1.3, 0.55, 1.7], [0, 0.3, 0], 30, 1, 10) },
      { name: 'cover-e', cover: near('Table/Plant0', [-0.3, 0.55, 1.3], [0.3, 0.1, -0.6], 30, 0.8, 12) },
      { name: 'cover-f', cover: near('Table/House3_0', [1.0, 0.75, 1.7], [-0.2, 0.2, -0.4], 34, 1.4, 10) },
      { name: 'cover-g', cover: near('Table/House9_0', [-1.3, 0.8, 1.9], [-0.3, 0.2, -0.6], 34, 1.4, 10) },
      { name: 'cover-h', cover: near('Table/House3_0', [0.5, 1.7, 2.4], [0, 0, -1.0], 32, 1.6, 8) },
      { name: 'cover-i', cover: near('Table/Glow', [0.7, 0.35, 1.2], [0, 0.3, -0.4], 30, 0.8, 10) },
      { name: 'wide', cover: near('Table/Glow', [2.8, 3.0, 6.0], [-1.0, 0, -0.5], 34, 2.5, 10) },
      { name: 'icon', cover: near('Table/Glow', [0.35, 0.7, 0.9], [0, 0.2, 0], 30, 0.5, 6) }] },
    // a person's turn: Begin on the setup card, the how-to card closed, the cursor on a plant in the market
    { name: 'person', cart: 'kilowattcountry.wasc', size: K, env: { KILOWATTCOUNTRY_SEATS: 'p,c1', KILOWATTCOUNTRY_SEED: '3' },
      steps: [...idle(60), ...press('south', 40), ...idle(30), ...press('south', 30), ...idle(400), ...press('left', 20)] },
    { name: 'play-2', cart: 'kilowattcountry_auto.wasc', size: K, env: usa, frames: 1800 },
    { name: 'play-3', cart: 'kilowattcountry_auto.wasc', size: K, env: { KILOWATTCOUNTRY_SEED: '5', KILOWATTCOUNTRY_MAP: 'france' }, frames: 4200 },
  ],
};
