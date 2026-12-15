// Quarter-sawn and flat-sawn strips cut from the same log. Periodic noise
// along each board keeps grain continuous wherever the texture repeats.
import { writeFileSync } from 'node:fs';
import { writePng } from '../../../deps/cartwheel-engine/tools/lib/png.mjs';

function hash(x, y, seed) {
  let h = Math.imul(x, 0x1f123bb5) ^ Math.imul(y, 0x45d9f3b) ^ seed;
  h = Math.imul(h ^ (h >>> 16), 0x7feb352d);
  h = Math.imul(h ^ (h >>> 15), 0x846ca68b);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}
const mix = (a, b, t) => a + (b - a) * t;
const smooth = x => x*x*(3-2*x);
function noise(u, v, period, seed) {
  const x = u*period, i = Math.floor(x), j = Math.floor(v), t = smooth(x-i);
  const row = k => mix(hash(i % period, k, seed), hash((i+1) % period, k, seed), t);
  return mix(row(j), row(j+1), smooth(v-j)) - 0.5;
}

export function timber(path, color, seed) {
  const n = 1024, pixels = new Uint8ClampedArray(n*n*4);
  const stain = [color >> 16, (color >> 8) & 255, color & 255];
  for (let y = 0; y < n; y++) {
    const strip = y >> 8, k = seed + strip * 731;
    const t = (y % 256 + 0.5)/256;
    const heart = hash(strip, 3, seed)*1.85 - 0.44;
    const cut = 0.17 + 0.52*hash(strip, 9, seed);
    const seam = Math.min(t,1-t)*256;
    for (let x = 0; x < n; x++) {
      const u = (x+0.5)/n;
      const sawn = t-heart + 0.09*noise(u, t*1.4, 3, k) + 0.016*noise(u, t*5, 8, k+13);
      const height = cut + 0.085*noise(u, t*0.8, 2, k+21);
      const radius = Math.sqrt(sawn*sawn+height*height);
      const ring = radius*32 + 0.6*noise(u,radius*10,2,k) + 0.075*noise(u,t*49,8,k+5);
      const summer = Math.pow(0.5+0.5*Math.sin(2*Math.PI*ring),5);
      const pores = noise(u, sawn*185, 79, k+7);
      const streak = noise(u,sawn*78,12,k+8);
      const fleck = hash(x,y,k)-0.5;
      const figure = noise(u,sawn*11,4,k+13);
      const tone = 1.04 + 0.13*(hash(strip,4,seed)-0.5) + 0.22*figure - 0.16*summer +
        0.135*streak + 0.17*pores + 0.085*fleck;
      const joint = seam < 1 ? 0.52 : seam < 2 ? 0.76 : seam < 4 && t < 0.5 ? 1.13 : 1;
      const i = (y*n+x)*4;
      for (let c=0; c<3; c++) pixels[i+c] = stain[c] * (tone + c*0.045*figure) * joint;
      pixels[i+3] = 255;
    }
  }
  writePng(path,n,n,pixels);
  writeFileSync(path + ".cwimport", "texture.format = ktx2\ntexture.mode = uastc\ntexture.color = srgb\n");
}
