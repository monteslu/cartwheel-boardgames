// Ochre Row's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh crops each around what it shows, so the words read on a phone).
import { press, idle, cover } from '../../../scripts/art-plan-lib.mjs';
const person = { cart: 'ochrerow.wasc', size: '3840x2160', env: { OCHREROW_SEATS: 'p:c1', OCHREROW_SEED: '4', BK_TIP_POINTER: '0.01,0.02' } };
export default {
  game: 'ochrerow',
  entries: [
    // the supply bowls' heaps of pigment, the ochre in front, the trade row behind
    { name: 'stage', cart: 'ochrerow_auto.wasc', size: '3840x2160', env: { OCHREROW_SEED: '4' }, frames: 2600, pause: true, shots: [
      { name: 'cover', env: { BK_COVER: cover([-8.8, 1.9, 4.0], [-6.6, 0.35, 1.5], 30, 1.2, 10) } },
      { name: 'wide', env: { BK_COVER: cover([-7.2, 2.8, 5.2], [-5.2, 0.3, 1.5], 34, 1.5, 10) } },
      { name: 'icon', env: { BK_COVER: cover([-7.6, 1.6, 2.9], [-6.85, 0.35, 1.5], 30, 0.8, 6) } }] },
    // a person's turn: the refine card chosen, an ochre raised, its ghost in the chest and the words over the rail
    { name: 'play-1', ...person, steps: [...idle(120), ...press('south', 40), ...press('right', 17), ...press('south', 17), ...press('south', 50)] },
    // a person's turn: the second trade card chosen, an ochre picked to leave on the first, Take card lit
    { name: 'play-2', ...person, steps: [...idle(120), ...press('south', 40), ...press('up', 17), ...press('right', 17), ...press('south', 17), ...press('south', 50)] },
    // three computer traders mid-game, and later
    { name: 'play-3', cart: 'ochrerow_auto.wasc', size: '3840x2160', env: { OCHREROW_SEED: '4' }, frames: 2600 },
    { name: 'play-4', cart: 'ochrerow_auto.wasc', size: '3840x2160', env: { OCHREROW_SEED: '4' }, frames: 5200 },
  ],
};
