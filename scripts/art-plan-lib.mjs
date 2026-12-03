// Helpers for a game's art plan (games/<game>/tools/art-plan.mjs, run by scripts/art-shots.mjs).
/* a press as input sequence steps: 2 frames released, 3 held, the rest of `frames` released */
export const press = (b, frames = 14) => [{ frames: 2 }, { ports: [Object.fromEntries((Array.isArray(b) ? b : [b]).map((x) => [x, true]))], frames: 3 }, { frames: frames - 5 }];
export const idle = (frames) => [{ frames }];
/* BK_COVER's value (bk_shell.h): the camera's eye and target, its fov, the depth kept sharp and the blur */
export const cover = (eye, at, fov = 30, range = 1, blur = 10) => [...eye, ...at, fov, range, blur].join(',');
/* presses at frame offsets over `frames` ([[at, button], ...], the gates' planSteps: each held 3 frames) */
export const plan = (presses, frames) => {
  const out = [];
  let t = 0;
  for (const [at, b, len = 3] of presses) {
    if (at > t) out.push({ frames: at - t });
    out.push({ ports: [Object.fromEntries((Array.isArray(b) ? b : [b]).map((x) => [x, true]))], frames: len });
    t = at + len;
  }
  if (frames > t) out.push({ frames: frames - t });
  return out;
};
