// Hear every narration line back with Whisper base.en (transformers.js, fp32, on the CPU) and compare the words heard
// with the line's caption text: a mispronounced or swallowed word shows up as a missing word.
//
//   node tools/tutorial/asr.mjs <game> [--script FILE] [--transcript FILE]
//
// Numbers are compared as words ("11" and "eleven" match), punctuation and case are ignored; a compound word may be
// heard as two ("farm hands"), and the script's meta.heardAs lists a word's same-sounding spellings (lib/words.mjs).
// Every line must be heard with no word of its caption missing and no extra word. CONTROL: each line's audio against the NEXT line's caption
// must differ (a check that cannot fail would pass that too). --transcript writes what Whisper heard, line by line
// with the time each line starts in the narration (timing.json). Exit 0 when every line matches and the control fails.
import { writeFileSync } from 'node:fs';
import { MODEL_CACHE, SR, lineFile, loadScript, parseArgs, readF32, readTiming, spoken } from './lib/common.mjs';
import { diff, words } from './lib/words.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: asr.mjs <game> [--transcript FILE]'); process.exit(2); }
const { meta, scenes } = await loadScript(game, args.script);
const voice = meta.voice || 'af_heart';
const heardAs = meta.heardAs || {};
const timing = readTiming(game, scenes, voice);

const { env, pipeline } = await import('@huggingface/transformers');
env.cacheDir = MODEL_CACHE;
env.allowRemoteModels = false;
const asr = await pipeline('automatic-speech-recognition', 'onnx-community/whisper-base.en', { device: 'cpu', dtype: 'fp32' });

const to16k = (pcm) => {
  const out = new Float32Array(Math.floor((pcm.length * 16000) / SR)), r = SR / 16000;
  for (let i = 0; i < out.length; i++) { const x = i * r, j = Math.floor(x), f = x - j; out[i] = pcm[j] * (1 - f) + (pcm[j + 1] ?? 0) * f; }
  return out;
};

const rows = [];
for (const [si, sc] of scenes.entries())
  for (const [li, l] of sc.lines.entries()) {
    const pcm = readF32(lineFile(game, spoken(l), voice, l.speed ?? 1));
    const r = await asr(to16k(pcm));
    rows.push({ scene: sc.id, text: l.text, say: l.say, heard: r.text.trim(), at: timing.scenes[si].start + timing.scenes[si].lines[li].at });
  }

let bad = 0;
for (const r of rows) {
  const d = diff(words(r.text), words(r.heard), heardAs);
  r.ok = !d.missing.length && !d.extra.length;
  if (!r.ok) {
    bad++;
    console.log(`DIFF [${r.scene}] ${r.text}${r.say ? `\n     say:   ${r.say}` : ''}\n     heard: ${r.heard}\n     missing: ${d.missing.join(' ') || '-'}   extra: ${d.extra.join(' ') || '-'}`);
  }
}
console.log(`${bad ? 'FAIL' : 'ok  '} ${rows.length} lines heard back, ${bad} differ from their captions`);
// the control: line i's audio against line i+1's caption
let caught = 0;
for (let i = 0; i < rows.length; i++) {
  const d = diff(words(rows[(i + 1) % rows.length].text), words(rows[i].heard), heardAs);
  if (d.missing.length || d.extra.length) caught++;
}
const ctlOk = caught === rows.length;
console.log(ctlOk ? `ok   CONTROL: every line heard against the next line's caption differs (${caught} of ${rows.length})`
  : `FAIL CONTROL: ${rows.length - caught} lines matched another line's caption: the comparison is too loose`);
if (args.transcript) {
  const mmss = (t) => `${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, '0')}`;
  const txt = [`${meta.title}: what speech recognition (Whisper base.en) heard in the narration, line by line.`,
    'Each line: its start in the video, then the words heard. A line marked DIFF did not match its caption.', '',
    ...rows.map((r) => `${mmss(r.at)}  ${r.ok ? '' : 'DIFF '}${r.heard}`)].join('\n') + '\n';
  writeFileSync(args.transcript, txt);
  console.log(`transcript: ${args.transcript}`);
}
process.exit(bad || !ctlOk ? 1 : 0);
