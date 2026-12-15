// Compare a paused table to the same frame without the shared lighting pass.
// Run under tools/with-gpu-suite.mjs, in short batches, once on each backend.
// node tests/finish.mjs gl smalti facet
import { mkdirSync, readFileSync } from 'node:fs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';
import { openCart } from './lib/romdev.mjs';

const [gpu, ...names] = process.argv.slice(2);
if (!['gl', 'webgpu'].includes(gpu)) throw Error('usage: node tests/finish.mjs gl|webgpu [game ...]');
const out = 'out/finish/' + gpu;
mkdirSync(out, { recursive: true });
const games = readFileSync('games.txt', 'utf8').split('\n').filter(l => l && !l.startsWith('#')).map(l => l.split(' ')[0]);

// Count visibly changed RGB pixels. A few animated HUD elements may continue
// ticking during tree pause. Require a change across the playing surface.
function changed(a, b) {
  if (a.w !== b.w || a.h !== b.h) throw Error('frame dimensions changed');
  let n = 0;
  for (let i = 0; i < a.rgba.length; i += 4) {
    const delta = j => Math.abs(a.rgba[i+j] - b.rgba[i+j]);
    if (delta(0) + delta(1) + delta(2) >= 9) n++;
  }
  return n / (a.w * a.h);
}

// A renderer can compile every shader yet return a black board under a
// working HUD. Even the starfield and dark wood tables stay below 10%.
function crushed({ rgba }, limit) {
  let black = 0;
  for (let i = 0; i < rgba.length; i += 4)
    if (Math.max(rgba[i], rgba[i+1], rgba[i+2]) < limit) black++;
  return black / (rgba.length / 4);
}

function checkBoard(frame) {
  // A stale title and the HUD can survive on a dark blue clear colour.
  for (const [limit, fraction] of [[12, 0.15], [32, 0.5]]) {
    const dark = crushed(frame, limit);
    if (dark > fraction) throw Error((100 * dark).toFixed(1) + '% of pixels below RGB ' + limit);
  }
}

const menu = { rgba: Uint8Array.from([7, 8, 20, 255, 9, 10, 22, 255, 255, 255, 255, 255]) };
let caught = false;
try { checkBoard(menu); } catch (e) { caught = e.message.includes('below RGB 32'); }
if (!caught) throw Error('missed dark clear colour under visible menu text');

for (const g of names.length ? names : games) {
  let h;
  try {
    if (!games.includes(g)) throw Error('unknown game');
    h = await openCart(g + '_auto', { gpu });
    await h.command('env BK_NO_FINISH=0' + (g === 'feverline' ? ' FEVERLINE_SEED=7' : ''));
    await h.step(180 - h.frame);
    await h.command('tree_pause 1');
    const shot = async suffix => {
      const name = out + '/' + g + suffix + '.png';
      await h.step(2);
      await h.shot(name);
      return readImage(name);
    };
    const table = await shot('');
    checkBoard(table);
    const state = await h.state();
    if (g === 'feverline') console.log(g, gpu, 'turn', state['feverline.turn'], 'hash', state['feverline.hash']);
    if (state['cw.three.missing'] !== 0) throw Error('missing shaders: ' + state['cw.three.missing_states']);
    if (state['render.skipped']) throw Error('skipped draws: ' + state['render.skipped']);
    await h.command('env BK_NO_FINISH=1');
    const off = await shot('-off');
    const control = changed(off, await shot('-control'));
    const difference = changed(table, off);
    if (difference <= 0.1 || control >= difference * 0.5)
      throw Error('lighting not distinguishable from control ' + JSON.stringify({ difference, control }));
    console.log(g, gpu, 'changed', difference.toFixed(3), 'control', control.toFixed(3));
  } catch (e) {
    console.error('FAIL', g, gpu, e.message);
    process.exitCode = 1;
  } finally {
    await h?.close();
  }
}
