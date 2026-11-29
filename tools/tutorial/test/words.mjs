// The narration check's word comparison (lib/words.mjs), with controls that must fail:
//   node tools/tutorial/test/words.mjs
import { diff, words } from '../lib/words.mjs';

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const same = (want, heard, heardAs) => { const d = diff(words(want), words(heard), heardAs); return !d.missing.length && !d.extra.length; };

check(same('Hire 2 farmhands.', 'hire two farmhands'), 'numbers as words, case and punctuation ignored');
check(same('We hire two farmhands.', 'We hire two farm hands.'), 'a compound heard as two words matches');
check(!same('We hire two farmhands.', 'We hire two farm big hands.'), 'CONTROL: the two words must be next to each other');
check(!same('We hire two farmhands.', 'We hire two farm.'), 'CONTROL: half a compound does not match');
const quay = { quay: ['key'] };
check(same('A crate lands on a quay.', 'A crate lands on a key.', quay), 'a listed same-sounding spelling matches its word');
check(!same('A crate lands on a quay.', 'A crate lands on a key.'), 'CONTROL: without the list it does not');
check(!same('Keep the key.', 'Keep the quay.', quay), 'CONTROL: the list works one way: its spelling stands only for that word');
check(!same('A crate lands on a quay.', 'A crate lands on a key key.', quay), 'CONTROL: an extra word still fails');
console.log(failed ? `${failed} failed` : 'words: all passed');
process.exit(failed ? 1 : 0);
