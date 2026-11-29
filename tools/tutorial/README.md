# Tutorial videos

Each game can have a how-to-play video of at most four minutes: real play captured through romdev, a narrated walk
through it with captions, highlight rings and arrows on what the narration names, a title card and an end card.
These tools make it from one file per game, `games/<game>/tutorial/script.mjs`. Plain JavaScript, run on the CPU
(the narration, the speech recognition and ffmpeg); only the gameplay capture uses a GPU, through romdev.

```sh
npm install --prefix tools/tutorial          # once: kokoro-js, transformers.js, @napi-rs/canvas (the CPU build only)
node tools/tutorial/test/standin.mjs         # the tools end to end on a stand-in capture, with controls
node tools/tutorial/test/flash.mjs           # the flash check on a still tutorial-like video, with controls
node tools/tutorial/scenario.mjs build <game>   # through the GPU pool: play the script's build(), write the pad schedule
node tools/tutorial/scenario.mjs check <game> --control   # through the GPU pool: the schedule replays, screenshots
node tools/tutorial/capture.mjs <game> [--capture name]   # through the GPU pool: record each capture (romdev video op)
node tools/tutorial/make.mjs <game>          # narration, speech check, video, flash check, contact sheet
```

The models are not downloaded by the tools (`allowRemoteModels` is off): copy Kokoro-82M-v1.0-ONNX and
whisper-base.en (onnx-community builds) into `out/tutorial/models/onnx-community/`.

## The tools

| File | Does |
|---|---|
| `tts.mjs <game>` | speaks every line with Kokoro-82M, voice af_heart (never a British voice, never am_liam), cached per line; writes `narration.wav` and `timing.json` in `out/tutorial/<game>/` |
| `asr.mjs <game>` | hears every line back with Whisper base.en and compares the words with its caption (numbers as words); control: each line against the next line's caption |
| `scenario.mjs build\|check <game>` | the gameplay scenario through romdev: `build` plays the capture's `build(play)` and writes the pad schedule; `check` replays the fixed schedule in ranges, checks `expect`, takes `shots`; `--control` presses back for confirm and must miss the expect entries |
| `nodes.mjs <game> --at f,f [--names A,B]` | through the GPU pool: the capture's schedule replayed, and at each frame the `screen` box of every node whose name starts with one of the names (out/tutorial/<game>/<capture>-nodes.json): which numbered slot holds the piece a line names, for a watch window |
| `compose.mjs <game>` | the video: cards, clips of each capture, captions, rings and arrows that follow the sidecar's boxes, eased zooms, crossfades; the game audio ducked under every line; H.264 crf 18 + AAC 192k 48 kHz, two-pass loudnorm to -16 LUFS; `--stills t,t` for a quick look |
| `duck.mjs <game>` | the game's sound under the narration: heard (its loud moments within 30 dB of the voice) and ducked (8 dB or more under a `--no-duck` mix) while lines play; control: the `--no-duck` mix must not pass as ducked |
| `flash.mjs <video>` | the engine's flash check (`deps/cartwheel-engine/tools/lib/flash.mjs`) over every frame, with its 8 Hz strobe control. A tutorial is mostly a still board and moves less than the engine's floor (0.0005 a frame), so here the control is the proof the check sees the video: it passes when no flash is found and the strobe over the same video fails, above a tutorial floor (`lib/flashjudge.mjs`) that only a frozen video stays under. `node tools/tutorial/test/flash.mjs` tests it, with controls |
| `sheet.mjs <game>` | a contact sheet with a frame at every line, and those frames at full size in `out/tutorial/<game>/cues/` |
| `make.mjs <game>` | the narration, speech check, video, duck check, flash check and sheet in order; the video, sheet and transcript go to `videos/boardgames/<game>/` beside the main checkout (outside every repository; `TUTORIAL_VIDEO_DIR` moves it) |

## The script

```js
export const meta = { game, title, cover: 'art/cover.jpg', logo: 'art/logo.png', background: 'art/background.jpg',
  tagline, voice: 'af_heart', accent: '#rrggbb' };      // art paths relative to games/<game>
export const captures = { main: { app, seed, env, frames, pad: [[frame, button, held = 3], ...], expect, shots, log, build } };
export const targets = { name: { box: [x, y, w, h] } | { source: { field: 'x.box' }, box?, pad? } };
export const scenes = [
  { id: 'title', card: 'title', lines: [{ text: 'Welcome to ...' }] },
  { id: 'auction', clip: { capture: 'main', from: 440, to?, fit?, speed? }, lines: [
    { text: 'The caption, as spoken.', say: 'a spelling the voice gets right', ring: 'market', arrow: 'bid',
      zoom: 'card', caption: 'top', hold: 0.5 },   // caption: 'top' moves it off what it covers (also per scene);
                                                  // 'top-left', 'top-right', 'bottom-left', 'bottom-right' keep it in that
                                                  // half, clear of a panel the game draws in the other
  ] },
  { id: 'end', card: 'end', lines: [{ text: 'Have fun!' }] },
];
```

- The narration drives the timeline: each line's spoken length sets where the next starts (`hold` adds a pause after
  it). Every overlay keys off its line: it eases in as the line starts and out after it ends. `ring`, `arrow` and
  `zoom` take a target name, a list, or `{ target, at, for, until: 'scene', side, scale }` (`at`: seconds after the
  line starts).
- A clip plays its capture from game frame `from` at normal speed and holds on frame `to` (or the capture's last
  frame) while the narration goes on; with `fit: true` it is sped or slowed (0.5x to 4x) so `to` comes at the scene's
  end, and plays without game sound. A clip that starts where the one before it stopped carries on with no crossfade.
- A capture is a replay: the cart, its `deterministicSeed`, the test switches (`env`) and a fixed pad schedule. Build
  the schedule with `scenario.mjs build` (the person's presses chosen from what the screen shows), paste it into
  `pad`, then `scenario.mjs check` proves it replays to the `expect` states.
- Captions are plain, friendly American English, one idea a line, no button names or colours (the game shows the
  prompts), no jargon. Every line must pass `asr.mjs`: rephrase a line Whisper mishears, or spell it in `say`.

## Captures

`capture.mjs <game> [--capture name]` (through the GPU pool) records a capture with romdev's video op
(`frame({op:'video'})`, romdevtools 0.157.0+, AGENTS.md "Video recording"): the cart reloaded with the capture's seed,
its `env` as a start command, its pad schedule, straight to `out/tutorial/<game>/capture-<name>.mp4` (H.264, the game's
audio from the same run) and `capture-<name>.json`, romdev's sidecar (`lib/sidecar.mjs` reads it: per frame `i`
and each target's `{x, y, w, h, visible}`). The pad schedule uses the cart's own frame numbers (`cw.frame`, as
`scenario.mjs` builds them); a two-frame probe call learns the host frame the recording starts on and shifts it. Every
target with a `box` is recorded as a fixed rect; a target with `source` (a romdev target source: `{field}`,
`{command, path}`, `{world, viewProj, box}`) is tracked frame by frame, and the composer reads its box from the
sidecar by name. Pieces: give the capture `commands: ['screen watch <node> ...']` (at most 16 nodes; the engine boxes
them at every frame's end into the debug field `screen.box`, 8 numbers a node) and each piece a target
`{ source: { field: 'screen.box', index: 8 * k } }`. A hidden node comes back as an empty box, which counts as not
visible, and a ring or arrow on a piece swells in as it appears and fades as it goes. `{ union: [names], within: [x, y,
w, h], box }` boxes the members whose centre lies in `within` (the stones on one mat), following them; `box` is the
fallback. A numbered node is a slot, not an identity: pick the one the line names from the game state or its motion.
HUDs are drawn directly, so HUD highlights stay fixed boxes. A game that makes its pieces new when a match begins (after a setup card) needs the watch again
then: `commandsAt: [[frame, command], ...]` posts a command before that cart frame of the recording. A target with
`capture: name` (or a list) is recorded only for that capture, since a watched index means something only in the capture
that watches it.
Nodes a match makes (an estate's tiles) exist only once it starts, so a capture can watch in windows instead:
`watch: [{ at: <cart frame>, nodes: { <sidecar name>: '<node>' } }]` sends `screen watch` at each window's frame and
keeps each name only inside its window (`nodes.mjs` finds the slots). A union's members, and those of
`{ first: [names] }` (the first that has a box: one tile from a stall, through the air, into the store and onto the
estate), are other targets or sidecar names.
Then, here: `capture.mjs <game> --no-record --check f,f` compares the video with `scenario.mjs check`'s screenshots at
those frames (with a control 30 frames off), so a shifted schedule cannot pass. Never a screenshot a frame for video.

Disk: raw frames are never kept; the composer streams frames through ffmpeg. Delete `out/tutorial/<game>/cues/` once
looked at.
