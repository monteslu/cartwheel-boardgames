// Cupola's launcher art frames (scripts/art-shots.mjs): the staged village for the cover, title, background and icon,
// and the screenshots.
import { press, idle, cover } from '../../../scripts/art-plan-lib.mjs';
// (4K screenshots, cut close in make-art.sh: a seeded load would ignore the size, the game's own seed keeps it the same)
const person = { cart: 'cupola.wasc', size: '3840x2160', env: { CUPOLA_SEATS: 'p:c1', CUPOLA_SEED: '7' } };
const setOut = [...idle(60), ...press('south', 30), ...press('south', 20), ...press('south', 20), ...press('right', 12), ...press('south', 30), ...idle(500)];
const four = { CUPOLA_SEATS: 'c2,c1,c2,c1', CUPOLA_GIFTS: '1', CUPOLA_SEED: '31' };
export default {
  game: 'cupola',
  entries: [
    // a domed tower and its builders, close, the island behind
    { name: 'stage', cart: 'cupola.wasc', size: '3840x2160', env: four, frames: 2600, pause: true, shots: [
      { name: 'cover', env: { BK_COVER: cover([0.9, 2.6, 4.2], [0, 1.3, 1.0], 32, 1.5, 10) } },
      { name: 'wide', env: { BK_COVER: cover([-1.6, 2.0, 3.6], [0, 1.2, 1.0], 30, 1.2, 10) } },
      { name: 'icon', env: { BK_COVER: cover([0.5, 2.2, 2.6], [0, 1.35, 1.0], 30, 0.8, 6) } }] },
    // a person's turn: a builder chosen, the spaces it may step to lit, its ghost on one
    { name: 'play-1', ...person, steps: [...setOut, ...press('south'), ...press('up')] },
    // a person's turn: stepped, the spaces it may build on lit, the ghost level on one
    { name: 'play-2', ...person, steps: [...setOut, ...press('south'), ...press('up'), ...press('south', 50)] },
    // two computer players, plain rules; four in two teams with gifts
    { name: 'play-3', cart: 'cupola_auto.wasc', size: '3840x2160', env: { CUPOLA_SEED: '2026' }, frames: 1150 },
    { name: 'play-4', cart: 'cupola.wasc', size: '3840x2160', env: four, frames: 2600 },
  ],
};
