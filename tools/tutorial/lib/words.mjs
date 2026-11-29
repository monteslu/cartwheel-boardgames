// The narration check's word comparison (asr.mjs): a line's words as speech recognition writes them, and the caption's
// words missing from what was heard. Its test: test/words.mjs.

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

/**
 * The caption's words missing from what was heard, and the heard words not in the caption (multisets). A caption word
 * also matches two heard words next to each other that spell it ("farmhands" heard as "farm hands"), and the words a
 * script lists for it in `heardAs` (meta.heardAs: a word said right that the recognizer spells as another word with the
 * same sound, as "quay" heard as "key"); a listed spelling matches only that caption word.
 * @param {string[]} want @param {string[]} heard @param {Record<string, string[]>} [heardAs]
 */
export function diff(want, heard, heardAs = {}) {
  const used = heard.map(() => false), missing = [];
  const find = (w) => heard.findIndex((x, i) => !used[i] && x === w);
  for (const w of want) {
    let i = find(w);
    for (const alt of i < 0 ? heardAs[w] || [] : []) if ((i = find(alt)) >= 0) break;
    if (i >= 0) { used[i] = true; continue; }
    const j = heard.findIndex((x, k) => k + 1 < heard.length && !used[k] && !used[k + 1] && x + heard[k + 1] === w);
    if (j >= 0) { used[j] = used[j + 1] = true; continue; }
    missing.push(w);
  }
  return { missing, extra: heard.filter((_, i) => !used[i]) };
}
