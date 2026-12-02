// The --gpu option of the romdev gates (tests/lib/romdev.mjs gpusArg), headless: a gate leg asked for one backend
// renders that backend alone, wherever --gpu stands among the arguments. Some gates hand gpusArg their arguments
// already sliced (process.argv.slice(2)), so --gpu can be the very first one.
//
//   node tests/gpus-arg.mjs
//
// CONTROL that must fail: the old reading, which took --gpu only past the first argument (i > 0), so a sliced
// "--gpu webgpu" fell back to both backends (each leg rendered GL and WebGPU, twice the GPU work).
import { gpusArg } from './lib/romdev.mjs';

const CASES = [
  { argv: ['node', 'gate.mjs', '--gpu', 'webgpu'], want: ['webgpu'] },
  { argv: ['node', 'gate.mjs', 'x', '--gpu', 'gl'], want: ['gl'] },
  { argv: ['--gpu', 'webgpu'], want: ['webgpu'] },                 // sliced arguments: --gpu first
  { argv: ['--gpu', 'gl', '--shots'], want: ['gl'] },
  { argv: ['--gpu', 'gl,webgpu'], want: ['gl', 'webgpu'] },
  { argv: ['node', 'gate.mjs'], want: ['gl', 'webgpu'] },          // no --gpu: both
  { argv: [], want: ['gl', 'webgpu'] },
];

const oldGpusArg = (argv) => { const i = argv.indexOf('--gpu'); return i > 0 ? argv[i + 1].split(',') : ['gl', 'webgpu']; };
const fails = (fn) => CASES.filter((c) => JSON.stringify(fn(c.argv)) !== JSON.stringify(c.want));

const now = fails(gpusArg), old = fails(oldGpusArg);
for (const c of now) console.error(`FAIL gpusArg(${JSON.stringify(c.argv)}) = ${JSON.stringify(gpusArg(c.argv))}, want ${JSON.stringify(c.want)}`);
if (!now.length) console.log(`ok   gpusArg reads --gpu in all ${CASES.length} argument lists`);
if (old.length) console.log(`CONTROL the old reading (i > 0) gets ${old.length} of ${CASES.length} wrong (${old.map((c) => JSON.stringify(c.argv)).join(', ')}): caught`);
else console.error('FAIL CONTROL the old reading (i > 0) passed: the check cannot tell it apart');
process.exit(now.length || !old.length ? 1 : 0);
