// Shared pieces of the tutorial tools: where things live, loading a game's script, the narration lines, wav files.
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { spawnSync } from 'node:child_process';

export const TOOLS = resolve(dirname(fileURLToPath(import.meta.url)), '..');
export const ROOT = resolve(TOOLS, '../..');
export const FONTS = join(TOOLS, 'fonts');
// the speech models (Kokoro-82M, Whisper base.en): under out/, which is gitignored and never synced to a GPU lane
export const MODEL_CACHE = join(ROOT, 'out/tutorial/models');
export const SR = 24000; // the text-to-speech model's rate
export const VIDEO = { w: 1920, h: 1080, fps: 30 };

/** the repository's main checkout (this tree, or the one a worktree belongs to) */
export function mainCheckout() {
  const common = spawnSync('git', ['-C', ROOT, 'rev-parse', '--path-format=absolute', '--git-common-dir'], { encoding: 'utf8' });
  if (common.status !== 0) throw new Error(`${ROOT} is not a git checkout`);
  return dirname(common.stdout.trim());
}

/** the engine checkout with the flash check: this tree's deps, else the main checkout's (a worktree without deps) */
export function engineRoot() {
  if (process.env.CW_ENGINE_ROOT) return resolve(process.env.CW_ENGINE_ROOT);
  for (const base of [ROOT, mainCheckout()]) {
    const e = join(base, 'deps/cartwheel-engine');
    if (existsSync(join(e, 'tools/lib/flash.mjs'))) return e;
  }
  throw new Error('no deps/cartwheel-engine here or in the main checkout: run scripts/fetch-deps.sh (or set CW_ENGINE_ROOT)');
}

/** command line: positional args and --key value pairs (a --flag with no value is true) */
export function parseArgs(argv = process.argv.slice(2)) {
  const o = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (!a.startsWith('--')) { o._.push(a); continue; }
    const k = a.slice(2), v = argv[i + 1];
    if (v === undefined || v.startsWith('--')) o[k] = true; else o[k] = v, i++;
  }
  return o;
}

export const gameDir = (game) => join(ROOT, 'games', game);
/** a game's work files (gitignored): the narration cache, timing, frames for checks */
export const workDir = (game) => { const d = join(ROOT, 'out/tutorial', game); mkdirSync(d, { recursive: true }); return d; };
/** where a finished video goes: outside every repository (TUTORIAL_VIDEO_DIR, else videos/boardgames beside the main checkout) */
export function finalDir(game) {
  const base = process.env.TUTORIAL_VIDEO_DIR ? resolve(process.env.TUTORIAL_VIDEO_DIR) : resolve(mainCheckout(), '../videos/boardgames');
  const d = join(base, game);
  mkdirSync(d, { recursive: true });
  return d;
}

const STRIP_DASH = /[\u2013\u2014]/; // en and em dashes
/** a game's tutorial script (games/<game>/tutorial/script.mjs), checked for the shape the tools read */
export async function loadScript(game, scriptFile) {
  const file = scriptFile ? resolve(scriptFile) : join(gameDir(game), 'tutorial/script.mjs');
  if (!existsSync(file)) throw new Error(`no ${file}`);
  const s = await import(pathToFileURL(file).href + `?t=${Date.now()}`);
  const { meta, scenes, captures = {}, targets = {} } = s;
  if (!meta || !meta.title) throw new Error(`${file}: export meta { title, ... }`);
  if (!Array.isArray(scenes) || !scenes.length) throw new Error(`${file}: export scenes [...]`);
  const ids = new Set();
  for (const sc of scenes) {
    if (!sc.id || ids.has(sc.id)) throw new Error(`${file}: every scene needs its own id (${sc.id})`);
    ids.add(sc.id);
    if (!sc.card && !sc.clip) throw new Error(`${file}: scene ${sc.id} has neither a card nor a clip`);
    if (sc.clip && !captures[sc.clip.capture]) throw new Error(`${file}: scene ${sc.id} plays capture "${sc.clip.capture}", which captures does not name`);
    if (!Array.isArray(sc.lines) || !sc.lines.length) throw new Error(`${file}: scene ${sc.id} has no lines`);
    for (const l of sc.lines) {
      if (typeof l.text !== 'string' || !l.text.trim()) throw new Error(`${file}: scene ${sc.id}: a line with no text`);
      for (const k of ['text', 'say']) if (l[k] && STRIP_DASH.test(l[k])) throw new Error(`${file}: scene ${sc.id}: no em or en dashes ("${l[k]}")`);
      for (const k of ['ring', 'arrow', 'zoom']) for (const t of [].concat(l[k] || [])) if (typeof t === 'string' && !targets[t]) throw new Error(`${file}: scene ${sc.id}: ${k} "${t}" is not in targets`);
    }
  }
  // art paths in meta are relative to the game's directory (games/<game>), or to meta.root
  const root = meta.root ? resolve(dirname(file), meta.root) : resolve(dirname(file), '..');
  return { file, root, meta, scenes, captures, targets, module: s };
}

/** the spoken form of a line and its cache file */
export const spoken = (l) => l.say ?? l.text;
export function lineHash(text, voice, speed = 1) {
  return createHash('sha1').update(`kokoro-82m-v1.0|fp32|${voice}|${speed}|${text}`).digest('hex').slice(0, 16);
}
export const lineFile = (game, text, voice, speed) => join(workDir(game), 'audio', `${lineHash(text, voice, speed)}.f32`);
export function readF32(file) { const b = readFileSync(file); return new Float32Array(b.buffer, b.byteOffset, b.length / 4); }

/** 16-bit PCM wav from float channels (one array a channel, same length) */
export function writeWav(file, rate, channels) {
  const n = channels[0].length, ch = channels.length, data = Buffer.alloc(n * ch * 2);
  for (let i = 0, o = 0; i < n; i++) for (let c = 0; c < ch; c++, o += 2) data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(channels[c][i] * 32767))), o);
  const h = Buffer.alloc(44);
  h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVEfmt ', 8); h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20); h.writeUInt16LE(ch, 22); h.writeUInt32LE(rate, 24); h.writeUInt32LE(rate * ch * 2, 28);
  h.writeUInt16LE(ch * 2, 32); h.writeUInt16LE(16, 34); h.write('data', 36); h.writeUInt32LE(data.length, 40);
  writeFileSync(file, Buffer.concat([h, data]));
}

/** the timing tts.mjs wrote; fails when the script's lines changed since */
export function readTiming(game, scenes, voice) {
  const f = join(workDir(game), 'timing.json');
  if (!existsSync(f)) throw new Error(`no ${f}: run tts.mjs ${game} first`);
  const t = JSON.parse(readFileSync(f, 'utf8'));
  const want = scenes.flatMap((s) => s.lines.map((l) => lineHash(spoken(l), voice, l.speed ?? 1)));
  const got = t.scenes.flatMap((s) => s.lines.map((l) => l.hash));
  if (want.join() !== got.join()) throw new Error(`${f} is older than the script's lines: run tts.mjs ${game} again`);
  return t;
}

/** run a command, fail fast with its output */
export function run(cmd, args, opts = {}) {
  const r = spawnSync(cmd, args, { encoding: 'utf8', maxBuffer: 1 << 28, ...opts });
  if (r.status !== 0) throw new Error(`${cmd} ${args.join(' ').slice(0, 300)}: exit ${r.status}\n${(r.stderr || '').slice(-2000)}`);
  return r.stdout;
}

/** a media file's length in seconds */
export const mediaSeconds = (file) => +run('ffprobe', ['-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', file]).trim();
