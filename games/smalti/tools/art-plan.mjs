// Smalti's launcher art frames (scripts/art-shots.mjs): the staged table for the cover, title, background and icon,
// and the screenshots at 4K (make-art.sh crops each around what it shows, so the words read on a phone).
import { press, idle, cover } from '../../../scripts/art-plan-lib.mjs';
const person = { cart: 'smalti.wasc', size: '3840x2160', env: { SMALTI_SEATS: 'p,c1', SMALTI_SEED: '5' } };
export default {
  game: 'smalti',
  entries: [
    // one workshop's four tiles, close, the others behind
    { name: 'stage', cart: 'smalti_auto.wasc', size: '3840x2160', env: { SMALTI_SEED: '3' }, frames: 2700, pause: true, shots: [
      { name: 'cover', env: { BK_COVER: cover([-1.0, 3.2, -0.2], [0, 0.3, -4.35], 28, 1.5, 10) } },
      { name: 'wide', env: { BK_COVER: cover([1.5, 4.5, 1.5], [0, 0.3, -4.35], 30, 2, 10) } },
      { name: 'icon', env: { BK_COVER: cover([0.6, 3.0, -2.0], [0, 0.25, -4.35], 30, 1, 6) } }] },
    // a person's turn: the cursor on a workshop, its tiles named
    { name: 'play-1', ...person, steps: [...idle(400), ...press('right', 25)] },
    // a person's turn: a group taken, its ghost on the staging row it will land on
    { name: 'play-2', ...person, steps: [...idle(400), ...press('right', 25), ...press('south', 25)] },
    // four computer players mid-game, and later
    { name: 'play-3', cart: 'smalti_auto.wasc', size: '3840x2160', env: { SMALTI_SEED: '3' }, frames: 2700 },
    { name: 'play-4', cart: 'smalti_auto.wasc', size: '3840x2160', env: { SMALTI_SEED: '3' }, frames: 5600 },
  ],
};
