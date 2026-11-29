// How a tutorial video is judged by the engine's flash check (cartwheel-engine tools/lib/flash.mjs).
//
// A tutorial is mostly a still board under captions: its mean change a frame is far below the engine's floor
// (FLASH_DEFAULTS.minMotion, 0.0005), which is set for a game run that should be moving. Under that floor the engine
// reports "this run proves nothing", even with no flash found. For a tutorial the proof that the check can see this
// video is its CONTROL: the same frames with an 8 Hz full-screen strobe laid over them, which must fail. So a
// tutorial passes when the check finds no flash AND that control fails, with a lower floor of its own
// (TUTORIAL_MIN_MOTION) that only a frozen or blank video stays under.

/** the tutorial floor: mean |delta Y| per pixel per frame. A frozen video (no frame changes) stays under it. */
export const TUTORIAL_MIN_MOTION = 0.000005;

const NOTHING = /proves nothing/;

/**
 * Judge a tutorial run and its strobe control.
 * @param {(m: object) => string[]} judgeFlash  the engine's judge
 * @param {object} run      the video's analyser result
 * @param {object} control  the same video with the strobe laid over it
 * @param {{minMotion?: number}} [o]
 * @returns {{ok: boolean, problems: string[], control: string[], waived: string[], controlFails: boolean}}
 *   problems: why the video fails; control: why the control fails (it must); waived: the engine's motion note,
 *   set aside because the control proved the check sees this video
 */
export function judgeTutorialFlash(judgeFlash, run, control, { minMotion = TUTORIAL_MIN_MOTION } = {}) {
  const ctl = judgeFlash(control).filter((x) => !NOTHING.test(x));
  const controlFails = ctl.length > 0;
  const all = judgeFlash(run), waived = [], problems = [];
  for (const x of all) {
    if (NOTHING.test(x) && controlFails && run.motion >= minMotion) waived.push(x);
    else problems.push(x);
  }
  if (run.motion < minMotion && !all.some((x) => NOTHING.test(x)))
    problems.push(`the frames hardly change (mean change ${run.motion.toFixed(6)} a frame, at least ${minMotion} for a tutorial): this video proves nothing`);
  if (!controlFails) problems.push('the strobe control passed, so nothing shows the check can see this video');
  return { ok: !problems.length && controlFails, problems, control: ctl, waived, controlFails };
}
