// A game's sound heard through romdev: its self-playing cart recorded with frame({op:'video'}) (the game's audio from
// the same run), the track decoded and measured, with the CONTROL that must fail: the same run with the game's mute
// switch (<GAME>_TEST_MUTE=1), which must be silent and count no plays.
//
//   const r = await soundCheck({ app: 'facet_auto', game: 'facet', frames: 1800, mute: 'FACET_TEST_MUTE', need: [...] })
// (game: the debug fields' prefix, <game>.snd_kinds and <game>.snd_plays; out: out/<out>, the game's name by default)
//
// Checks (each line printed, the count of failures returned):
//   - the run plays sounds (<game>.snd_plays > 0) and the track is not silent;
//   - every kind in `need` played (<game>.snd_kinds, a bit per kind);
//   - nothing harsh or loud: the track's peak at most -4 dBFS (0.63), its loudest 50 ms at most -12 dBFS RMS (0.25),
//     and not shrill: the track's brightness (RMS of its sample-to-sample change over its RMS, 2 sin(pi f / 48000) for
//     a tone of f Hz) at most 0.65, a tone of 5 kHz;
//   - CONTROL: the muted run is silent and counts no plays.
// The track is left in out/<game>/sound.wav to listen to.
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, call, ROOT } from './romdev.mjs';

/** the AAC track of an mp4 as mono float samples at 48 kHz (and a wav copy) */
function track(mp4, wav) {
  const r = spawnSync('ffmpeg', ['-v', 'error', '-i', mp4, '-vn', '-ac', '1', '-ar', '48000', '-f', 'f32le', '-'], { maxBuffer: 1 << 30 });
  if (r.status !== 0) throw new Error(`ffmpeg ${mp4}: ${r.stderr}`);
  const w = spawnSync('ffmpeg', ['-y', '-v', 'error', '-i', mp4, '-vn', '-ar', '48000', wav]);
  if (w.status !== 0) throw new Error(`ffmpeg ${wav}: ${w.stderr}`);
  return new Float32Array(r.stdout.buffer, r.stdout.byteOffset, r.stdout.length / 4);
}

function measure(x) {
  let peak = 0, loud = 0, e = 0, de = 0;
  for (let i = 0; i < x.length; i++) { peak = Math.max(peak, Math.abs(x[i])); e += x[i] * x[i]; if (i) de += (x[i] - x[i - 1]) ** 2; }
  const bright = e > 0 ? Math.sqrt(de / e) : 0;
  const win = 2400; // 50 ms
  for (let i = 0; i + win <= x.length; i += win / 2) {
    let s = 0;
    for (let k = i; k < i + win; k++) s += x[k] * x[k];
    loud = Math.max(loud, Math.sqrt(s / win));
  }
  return { peak, bright, loud, seconds: x.length / 48000 };
}

const db = (v) => (v > 0 ? `${(20 * Math.log10(v)).toFixed(1)} dBFS` : 'silence');

export async function soundCheck({ app, game, out = game, frames = 1800, seed = 1, mute, need = [], names = [], env = {}, gpu = 'gl' }) {
  const OUT = join(ROOT, 'out', out);
  mkdirSync(OUT, { recursive: true });
  let failed = 0;
  const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; return ok; };
  const envCmd = (extra) => {
    const all = { ...env, ...extra };
    return Object.keys(all).length ? ['env ' + Object.entries(all).map(([k, v]) => `${k}=${v}`).join(' ')] : [];
  };
  const record = async (tag, extra) => {
    const h = await openCart(app, { gpu, seed, tag: `${game}-sound-${tag}` });
    try {
      const mp4 = join(OUT, `sound-${tag}.mp4`);
      const r = await call('frame', { op: 'video', frames, seed, commands: envCmd(extra), path: mp4, video: { scale: 1, crf: 35, preset: 'veryfast' } },
        h.session, { timeoutMs: 600000 + frames * 200 });
      const st = await h.state();
      const x = track(mp4, join(OUT, `sound${tag === 'run' ? '' : `-${tag}`}.wav`));
      rmSync(mp4, { force: true }); rmSync(mp4.replace(/\.mp4$/, '.json'), { force: true });
      return { r, st, m: measure(x) };
    } finally { await h.close(); }
  };
  const a = await record('run', {});
  const kinds = a.st[`${game}.snd_kinds`] | 0, plays = a.st[`${game}.snd_plays`] | 0;
  check(plays > 0 && !a.r.audio.silent && a.m.peak > 0.01, `${app}: ${plays} sounds in ${frames} frames (${a.m.seconds.toFixed(1)} s of track), peak ${db(a.m.peak)}`);
  const missing = need.filter((k) => !(kinds & (1 << k)));
  check(!missing.length, `every sound a self-playing match makes in that time played${missing.length ? `: missing ${missing.map((k) => names[k] || k).join(', ')}` : ''} (kinds 0x${kinds.toString(16)})`);
  check(a.m.peak <= 0.63, `not loud: peak ${db(a.m.peak)} (at most -4 dBFS)`);
  check(a.m.loud <= 0.25, `not loud: the loudest 50 ms at ${db(a.m.loud)} RMS (at most -12 dBFS)`);
  check(a.m.bright <= 0.65, `not shrill: brightness ${a.m.bright.toFixed(3)} (a ${Math.round((Math.asin(Math.min(1, a.m.bright / 2)) * 48000) / Math.PI)} Hz tone; at most 0.65, 5 kHz)`);
  const c = await record('muted', { [mute]: 1 });
  const cplays = c.st[`${game}.snd_plays`] | 0;
  check((c.r.audio.silent || c.m.peak < 0.001) && cplays === 0, `CONTROL ${mute}=1: ${cplays} plays, peak ${db(c.m.peak)}: caught (the check hears the game's own sound)`);
  rmSync(join(OUT, 'sound-muted.wav'), { force: true });
  console.log(`     the track: ${join(OUT, 'sound.wav')}`);
  return failed;
}
