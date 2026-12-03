// Bolt Haulers's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh cuts each around what it shows).
import { plan, press, idle } from '../../../scripts/art-plan-lib.mjs';
const K = '3840x2160';
const near = (node, eye, at, fov, range, blur) => ({ node, eye, at, fov, range, blur });
const env = { BOLTHAULERS_FAST: '1' };
export default {
  game: 'bolthaulers',
  entries: [
    { name: 'stage', cart: 'bolthaulers_auto.wasc', size: K, env, frames: 2050, pause: true, shots: [
      { name: 'cover', env: { BK_COVER: '1.2,2.4,4.6,0,0.2,2.0,30,1.5,10' } },
      { name: 'cover-b', env: { BK_COVER: '-1.4,2.0,4.4,0,0.2,1.9,30,1.5,10' } },
      { name: 'wide', env: { BK_COVER: '0,5.5,7.5,0,0,0,36,4,8' } },
      { name: 'icon', env: { BK_COVER: '0.5,1.7,3.5,0,0.2,2.0,30,1,6' } }] },
    // (the staged camera on the middle seat's ship, the flight cards behind)
    // a person's turn
    { name: 'person', cart: 'bolthaulers.wasc', size: K, env: { ...env, BOLTHAULERS_SEATS: 'p:c1', BOLTHAULERS_SEED: '3' },
      steps: plan([[200, 'south']], 260) },
    { name: 'play-2', cart: 'bolthaulers_auto.wasc', size: K, env, frames: 2050 },
    { name: 'play-3', cart: 'bolthaulers_auto.wasc', size: K, env, frames: 3400 },
  ],
};
