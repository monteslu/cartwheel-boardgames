// Hear every narration line back with Whisper base.en (transformers.js, fp32, on the CPU) and compare the words heard
// with the line's caption text: a mispronounced or swallowed word shows up as a missing word.
//
//   node tools/tutorial/asr.mjs <game> [--script FILE] [--transcript FILE]
//
// Numbers are compared as words ("11" and "eleven" match), punctuation and case are ignored. Every line must be heard
// with no word of its caption missing and no extra word. CONTROL: each line's audio against the NEXT line's caption
// must differ (a check that cannot fail would pass that too). --transcript writes what Whisper heard, line by line
// with the time each line starts in the narration (timing.json). Exit 0 when every line matches and the control fails.
import { writeFileSync } from 'node:fs';
import { MODEL_CACHE, SR, lineFile, loadScript, parseArgs, readF32, readTiming, spoken } from './lib/common.mjs';

const args = parseArgs();
const game = args._[0];
if (!game) { console.error('usage: asr.mjs <game> [--transcript FILE]'); process.exit(2); }
const { meta, scenes } = await loadScript(game, args.script);
const voice = meta.voice || 'af_heart';
const timing = readTiming(game, scenes, voice);

const { env, pipeline } = await import('@huggingface/transformers');
env.cacheDir = MODEL_CACHE;
env.allowRemoteModels = false;
const asr = await pipeline('automatic-speech-recognition', 'onnx-community/whisper-base.en', { device: 'cpu', dtype: 'fp32' });

const ONES = ['zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten', 'eleven', 'twelve', 'thirteen',
  'fourteen', 'fifteen', 'sixteen', 'seventeen', 'eighteen', 'nineteen'];
const TENS = ['', '', 'twenty', 'thirty', 'forty', 'fifty', 'sixty', 'seventy', 'eighty', 'ninety'];
function numWords(n) {
  if (n < 20) return ONES[n];
  if (n < 100) return TENS[Math.floor(n / 10)] + (n % 10 ? ' ' + ONES[n % 10] : '');
  if (n < 1000) return ONES[Math.floor(n / 100)] + ' hundred' + (n % 100 ? ' ' + numWords(n % 100) : '');
  return String(n);
}
const ORD = { first: '1st', second: '2nd', third: '3rd', fourth: '4th' };
/** a line's words, lower case, numbers spelled out, "$5" as "five dollars" */
export function words(s) {
  return s.toLowerCase()
    .replace(/[‘’']/g, '')
    .replace(/\$(\d+)/g, (_, d) => `${d} dollars`)
    .replace(/\b(\d+)(st|nd|rd|th)\b/g, (m) => Object.keys(ORD).find((k) => ORD[k] === m) || m)
    .replace(/\d+/g, (d) => ` ${numWords(+d)} `)
    .replace(/-/g, ' ')
    .replace(/[^a-z ]+/g, ' ')
    .split(/\s+/).filter(Boolean);
}
/** the caption's words missing from what was heard, and the heard words not in the caption (multisets) */
export function diff(want, heard) {
  const left = [...heard], missing = [];
  for (const w of want) { const i = left.indexOf(w); if (i < 0) missing.push(w); else left.splice(i, 1); }
  return { missing, extra: left };
}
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
  const d = diff(words(r.text), words(r.heard));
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
  const d = diff(words(rows[(i + 1) % rows.length].text), words(rows[i].heard));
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
