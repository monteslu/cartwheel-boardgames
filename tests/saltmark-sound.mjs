// Saltmark's sound through romdev: a person against a computer, recorded with romdev's video op (the game's audio from
// the same run). The person closes the card, steps the cursor and places traders; the computer takes its turns.
//
//   node tests/saltmark-sound.mjs [--gpu gl|webgpu]     (a GPU: through the GPU pool)
//
// The recording must carry sound (an audio peak well above silence, never near clipping: peak in 16-bit samples), and the game must have
// played the sounds of what happened: a knock as traders land, a tick as the cursor steps, the turn's bell, the seal of
// a claim, a point's coin (sm.sound_kinds, a bit per sound; sm.sounds, how many).
// CONTROL that must fail: SALTMARK_TEST_MUTE=1 (the game plays nothing): the recording is silent and no sound is counted.
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from './lib/romdev.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'saltmark-sound', process.execPath, ...process.argv.slice(1)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const argv = process.argv.slice(2);
const gpu = argv.includes('--gpu') ? argv[argv.indexOf('--gpu') + 1] : 'gl';
const OUT = join(ROOT, 'out', 'saltmark-sound');
mkdirSync(OUT, { recursive: true });
let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
// sound.h: SM_SND_KNOCK 0, PICK 1, ..., PUSH 4, SEAL 5, OFFICE 6, COIN 7, ..., TURN 10
const BITS = { knock: 0, pick: 1, seal: 5, coin: 7, turn: 10 };

async function run(mute) {
  const h = await openCart('saltmark', { gpu, seed: 1, tag: `sound${mute ? '-mute' : ''}` });
  const mp4 = join(OUT, `sound${mute ? '-mute' : ''}.mp4`);
  try {
    // a confirm closes the card, right steps the cursor, confirms place traders; the rest of the frames the computer plays
    // and the person confirms whatever the table suggests (claims and their rewards come up by then)
    const input = [[20, 'south'], [60, 'right'], [90, 'south'], [130, 'south']];
    for (let f = 400; f < 2600; f += 40) input.push([f, 'south']);
    const r = await call('frame', { op: 'video', frames: 2700, seed: 1,
      commands: [`env SALTMARK_SEATS=p,c1 SALTMARK_SEED=3 SALTMARK_FAST=1${mute ? ' SALTMARK_TEST_MUTE=1' : ''}`],
      input: input.map(([frame, b]) => ({ frame, buttons: b, hold: 3 })), path: mp4, video: { crf: 40, preset: 'veryfast' } },
    h.session, { timeoutMs: 1800000 });
    const sounds = await h.read('sm.sounds'), kinds = await h.read('sm.sound_kinds'), decisions = await h.read('sm.decisions');
    return { peak: r.audio ? r.audio.peak : null, sounds, kinds, decisions };
  } finally {
    await h.close();
    rmSync(mp4, { force: true }); rmSync(mp4.replace(/\.mp4$/, '.json'), { force: true });
  }
}

const on = await run(false);
const missing = Object.entries(BITS).filter(([, b]) => !(on.kinds & (1 << b))).map(([n]) => n);
check(on.peak > 600 && on.peak < 30000, `${gpu}: the recording carries the game's sound (peak ${on.peak}) over ${on.decisions} decisions`);
check(on.sounds > 20 && missing.length === 0, `${gpu}: ${on.sounds} sounds played, kinds 0x${(on.kinds >>> 0).toString(16)}${missing.length ? `; MISSING ${missing.join(', ')}` : ' (knock, tick, bell, seal, coin all heard)'}`);
const off = await run(true);
check(!(off.peak > 30) && off.sounds === 0, `CONTROL ${gpu}: muted, the recording is silent (peak ${off.peak}) and nothing is counted (${off.sounds}): caught`);
console.log(failed ? `${failed} failed` : 'saltmark sound: all passed');
process.exit(failed ? 1 : 0);
