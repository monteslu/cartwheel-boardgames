// Speak a tutorial's narration with Kokoro-82M (kokoro-js, fp32, on the CPU) and lay the lines out on one timeline.
//
//   node tools/tutorial/tts.mjs <game> [--script FILE]
//
// Every line is spoken once and cached by its words, voice and speed (out/tutorial/<game>/audio/<hash>.f32), so an edit
// re-speaks only the lines it touched. A line speaks its `say` when it has one (a spelling the voice gets right) and
// shows its `text` as the caption. Writes out/tutorial/<game>/narration.wav (24 kHz mono) and timing.json: each scene's
// start and length, each line's start (in the scene) and length. The narration drives the video: a line's length sets
// where the next one starts, and the composer keys every overlay off these times.
//
// Spacing (seconds): LEAD before a scene's first line, GAP between lines, TAIL after the last; a line's `hold` adds to
// the gap after it, a scene's `minDur` stretches its tail.
import { existsSync, mkdirSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { MODEL_CACHE, SR, lineFile, lineHash, loadScript, parseArgs, readF32, spoken, workDir, writeWav } from './lib/common.mjs';

const LEAD = 0.6, GAP = 0.45, TAIL = 0.8;
const BANNED = /^(bf_|bm_)|^am_liam$/; // never a British voice, never am_liam

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: tts.mjs <game> [--script FILE]'); process.exit(2); }
const { meta, scenes } = await loadScript(game, args.script);
const voice = meta.voice || 'af_heart';
if (BANNED.test(voice)) throw new Error(`voice ${voice} is not allowed (no British voices, no am_liam)`);
const dir = workDir(game);
mkdirSync(join(dir, 'audio'), { recursive: true });

let tts = null;
async function speak(text, speed) {
  if (!tts) {
    const { env } = await import('@huggingface/transformers');
    env.cacheDir = MODEL_CACHE;
    env.allowRemoteModels = false;
    const { KokoroTTS } = await import('kokoro-js');
    tts = await KokoroTTS.from_pretrained('onnx-community/Kokoro-82M-v1.0-ONNX', { dtype: 'fp32', device: 'cpu' });
  }
  const a = await tts.generate(text, { voice, speed });
  if (a.sampling_rate !== SR) throw new Error(`the model spoke at ${a.sampling_rate} Hz, want ${SR}`);
  return a.audio;
}

/** trim the model's leading and trailing near-silence (keeps 40 ms either side) */
function trim(pcm) {
  const th = 0.004, pad = Math.round(SR * 0.04);
  let a = 0, b = pcm.length - 1;
  while (a < b && Math.abs(pcm[a]) < th) a++;
  while (b > a && Math.abs(pcm[b]) < th) b--;
  return pcm.subarray(Math.max(0, a - pad), Math.min(pcm.length, b + pad + 1));
}

const clips = [], timing = { voice, rate: SR, scenes: [] };
let t = 0, spokenN = 0;
for (const sc of scenes) {
  const row = { id: sc.id, start: t, lines: [] };
  let lt = LEAD;
  for (const l of sc.lines) {
    const text = spoken(l), speed = l.speed ?? 1;
    const f = lineFile(game, text, voice, speed);
    if (!existsSync(f)) {
      const pcm = trim(await speak(text, speed));
      writeFileSync(f, Buffer.from(pcm.buffer, pcm.byteOffset, pcm.byteLength));
      spokenN++;
      console.log(`spoke [${sc.id}] ${text.slice(0, 70)}`);
    }
    const pcm = readF32(f), dur = pcm.length / SR;
    row.lines.push({ at: lt, dur, hash: lineHash(text, voice, speed) });
    clips.push({ at: t + lt, pcm });
    lt += dur + GAP + (l.hold ?? 0);
  }
  row.dur = Math.max(lt - GAP + TAIL, sc.minDur ?? 0);
  timing.scenes.push(row);
  t += row.dur;
}
timing.total = t;
writeFileSync(join(dir, 'timing.json'), JSON.stringify(timing, null, 1));
const out = new Float32Array(Math.ceil(t * SR));
for (const c of clips) out.set(c.pcm, Math.round(c.at * SR));
writeWav(join(dir, 'narration.wav'), SR, [out]);
// the cache keeps only the lines the script speaks now
const keep = new Set(timing.scenes.flatMap((s) => s.lines.map((l) => `${l.hash}.f32`)));
let pruned = 0;
for (const f of readdirSync(join(dir, 'audio'))) if (!keep.has(f)) rmSync(join(dir, 'audio', f)), pruned++;
const words = scenes.reduce((n, s) => n + s.lines.reduce((m, l) => m + l.text.split(/\s+/).length, 0), 0);
console.log(`narration ${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, '0')} (${t.toFixed(1)} s), ${clips.length} lines, ${words} words, ${spokenN} spoken now, ${pruned} old lines dropped from the cache`);
for (const s of timing.scenes) console.log(`  ${s.id.padEnd(14)} ${s.start.toFixed(1).padStart(6)} s  +${s.dur.toFixed(1)} s`);
