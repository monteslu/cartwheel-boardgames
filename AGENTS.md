# Working in cartwheel-boardgames

Original board games built with [cartwheel-engine](https://github.com/monteslu/cartwheel-engine), one directory
each under `games/`, sharing one board-game kit (`games/common/boardkit`, guide: `docs/boardkit.md`). They build
against the prebuilt engine SDKs pinned in `scripts/deps.lock` and ship as dual GL + WebGPU carts (`.wasc`).

Every game: one shared screen (up to four players, never a second screen or hidden hands), gamepad first, touch
second; the keyboard reaches a game as pad 0 through the host (see "The keyboard" below); playable solo against CPU seats; little or no hidden information.

## Rules for every game

- Our own names, art, text and layouts. No commercial game names anywhere (code, docs, commits, file names, art,
  in-game text) except one line on the game's credits screen and in its README credits section:
  "inspired by <game>". Never in a title.
- Art is made by scripts committed next to their output (JavaScript, no Python).
- No strobe effects (flashes swell and fade) and no screen shake (rumble the pad instead).
- At most four seats.
- Rules read actions only, for every seat: a CPU presses the same actions a pad does (`cw_input_set_actions`, via
  the kit's `bk_cpu`), so recordings, replays and the input hash carry CPU moves.
- Fail fast: never swallow an error. Every check has a control that must fail.
- Readable text: every HUD text, a seat's colour above all, reaches 4.5:1 against what it sits on (3:1 from 42 px at
  1080 lines); draw coloured text through `bk_ink_on` with its ground (docs/boardkit.md "Readable text") and check it
  with `node tests/contrast.mjs <game>`.

## Adding a game

1. `games/<codename>/CMakeLists.txt` declaring its apps with `bk_add_app` (`cw_add_app` plus the kit), as
   `games/kitdemo/CMakeLists.txt` does: the game, and `<codename>_auto` (the self-playing cart that cart-smoke runs:
   CPU seats on every seat). In a scene app the tree, and with it the game's fixed_update, is paused outside play:
   start test seats from the shell's menu tick (`bk_title_desc` with `test_env`, which also puts How to play and
   Credits on the title), as kitdemo does.
2. `games/<codename>/src/` split as kitdemo is (read `docs/boardkit.md` first): `rules.c` (pure, a `bk_game`), `game.c` (the match: turns, CPU
   seats, events), `main.c` (shell, input, view).
3. `games/<codename>/assets/` (scenes, fonts) and `programs/<codename>.txt` (three.c program table: run
   `node deps/cartwheel-sdk/linux-x64/tools/programs.mjs <app> --build build/native` under the GPU lock with
   `CW_PROJECT_ROOT` set to this repo, re-run it with `--carts`, rebuild and commit the table and its generated C).
   Each app takes the table named after it by default, so give `<codename>_auto` (and any other app of the game)
   the game's one table with `PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/<codename>.txt` in its `bk_add_app`, as
   kitdemo does; survey every app together (`programs.mjs <codename> <codename>_auto ...`) so the one table holds
   what each draws, with a person's seat in the survey (`--scenes <GAME>_SEATS=p:c1`) when people see things CPUs
   never show (ghost previews). Then survey the carts too: `programs.mjs --carts <codename> <codename>_auto` (it finds
   the project and its apps itself).
4. Append the codename to `games.txt` (the one game list: CI, cart-smoke, the prompt check and the release read
   it).
5. Tests in `tests/<codename>-*.mjs` / `tests/<codename>-gates.json`, each with a control that must fail.
6. A README section and a `games/<codename>/CREDITS` with the "inspired by" line and every licence.

## Build and test

| Command | Does |
|---|---|
| `scripts/fetch-deps.sh` | fetches the pinned SDKs and the engine source at the same commit (its test tools) into `deps/` |
| `scripts/build.sh [app ...]` | builds `build/native` and `build/cart-wgpu` (the cart that ships); `TARGETS=native` for one tree |
| `scripts/games.sh [targets]` | the game list (`games.txt`), or the ninja targets CI builds |
| `node tests/boardkit.mjs` | the kit's headless tests, each with a control that must fail |
| `node tests/gate.mjs --gates-file <game>-gates.json [gate ...]` | a game's gates (the engine's gate runner) |
| `node tests/cart-smoke.mjs [game ...]` | a short headless run of each game's cart (what CI runs) |
| `node tests/contrast.mjs [game ...] [--gpu gl\|webgpu]` | every HUD text of each game measured on its own frames through romdev against the kit's contrast rule (docs/boardkit.md "Readable text"), with its controls |
| `node tests/colour.mjs [game ...] [--gpu gl\|webgpu]` | each game's table reads as lit and colourful: mean lightness, saturation (chroma) and lightness spread of one fixed in-play frame against their floors (tests/lib/colour.mjs, a game's own in tests/colour-floors.json), with the old lighting restored as the control that must fail (tests/colour-old.json); `tests/colour-try.mjs` tries lighting variants on one frame (pictures, not a gate) |
| `node tests/end-panels.mjs [game ...] [--gpu gl\|webgpu]` | every light results card's play again / title line is plain words in the card's ink with the engine's glyphs (`bk_prompt_plain`), never the outlined prompt text, through romdev; control: `--carts <old carts> --expect-fail` |
| `node tests/seat-names.mjs [game ...] [--gpu gl\|webgpu]` | every seat named as a person or by its colour, a computer's level a small word beside the name (no "CPU 1 (Normal)", "CPU Normal", "Guild 1", "Player 1"): Tideholm, Facet, Ochre Row, Lampline, Mandible and Tramontane on the HUD, banners and results, nine more games mid-game; control: `--carts <old carts> --expect-fail` |
| `node tests/look-overlaps.mjs [scenario ...] [--gpu gl\|webgpu]` | nothing drawn over the seats' panels and prompt bars: Tideholm's flying cards, Lantern Harbor's change badges, Facet's move line, the tooltips of Ashlar, Atlas March, Hoardwake, Larchmere and Tideholm (swept over every thing, `bk.tip_box`; Tideholm's island card too), Atlas March's dice words; switch controls always run, `--old-carts DIR` the rest |
| `node tests/kitdemo-play.mjs [--gpu gl,webgpu]` | kitdemo through romdev on GL and WebGPU: pad, CPU, pointer, undo, the die, a replay of the match (and its control), pictures in out/kitdemo |
| `node tests/cart-version.mjs [game ...]` | every cart's manifest carries this build's version, with a control |
| `node scripts/shot-crops.mjs <game> ... [--fix]` | every launcher screenshot is cut close (at most 2560 of a 4K frame's 3840, so its words read at a third of 1080p; a line's `wide=<why>` allows 3072 for one panel too tall) around its `focus=` and cuts no HUD text, panel, bar or tooltip with its edge (a bar across the whole frame may run off its sides), from the frames `ART_TEXTS=1 scripts/art-shots.mjs` writes (each frame's text audit and its HUD-less twin); `--fix` moves a failing crop to the tightest clean cut holding its focus, or makes it a trim line (`--trim`: what the edge would cut is left out, the twin's pixels there); control: `--control` |
| `node deps/cartwheel-engine/tools/check-prompts.mjs games/<game>` | the prompt check below (CI runs it for every game) |

Anything that uses the GPU goes through the engine's GPU lock, headless:
`node deps/cartwheel-engine/tools/with-gpu-suite.mjs <name> <command>`. Split long suites into short lock holds.
Verify a game through the romdev MCP server on 127.0.0.1:7331 (loadMedia the cart, step frames with an input
schedule, screenshot) on GL and on WebGPU, and look at the pictures.

In a worktree run `scripts/fetch-deps.sh` (deps are per worktree). If a download fails (a release whose files are
not up yet), copy `deps/` from the main checkout with `cp -a` (never a symlink: a linked deps/ follows the other
checkout's pin), then run fetch-deps again so it checks every sha256.

The repository pins one engine release. When you move the pin, change the engine commit and every SDK line (with
its sha256) in `scripts/deps.lock`, run `scripts/fetch-deps.sh`, and re-run every game's gates.

Delete extra builds and frames as you go: the disk is shared.

## Launcher art and the README screenshot

Every release game (games.txt without `dev`) ships launcher art, checked by `node tests/cart-art.mjs` (CI runs it;
a manifest without its cover is the control that must fail):

- `games/<game>/art/`: `icon.png`, `cover.jpg` (box art with the name across the top: `scripts/cover-name.sh`),
  `background.jpg`, `logo.png`, `title.jpg` and 3 to 6 screenshots, named by `art/art.json` with a label each.
  `bk_add_app` takes `ART ${CMAKE_CURRENT_SOURCE_DIR}/art`, a DESCRIPTION of 300 characters or less and an AUTHOR.
- All of it is made by a committed script, `games/<game>/tools/make-art.sh`: frames captured through romdev
  and composed with ImageMagick. A logo font lives in `games/<game>/tools/fonts/` with its licence (it is not packed
  into the cart). A game moved to the staged art keeps its frames in `games/<game>/tools/art-plan.mjs`, every frame
  in one run of `scripts/art-shots.mjs` (one GPU job), and composes them with `scripts/art-staged.sh`:
  - the cover, title, background and icon are staged 3D renders of the game's own models, never drawn or generated
    art: the cover switch `BK_COVER=ex,ey,ez,tx,ty,tz,fov,focus_range,blur` (bk_shell.h) hides the HUD and puts the
    camera close on one hero piece with depth of field. The cover is a portrait cut of a 4K frame with the name across
    it; the icon a square cut of a closer frame that must read at 64 and 128 px.
  - screenshots are 4K frames cut around one thing each (the words must read at a third of 1920x1080, a phone's
    view: a crop of 2560 or less), at least one a person's turn with the choice lit, few dominated by a score panel;
    labelled screenshots keep their HUD. A crop line names its focus (`focus=WxH+X+Y`); a `trim` line cuts like
    `crop` and leaves out the place names, panels and badges its edge would cut (`scripts/shot-crops.mjs --trim`
    takes the HUD-less twin's pixels there), for a map or a table whose labels leave no clean edge; a crop of
    `<frame>.png.nohud` hides the HUD for a shot it is not about. The art tool sets
    `ART_TEXTS=1` so every frame comes with its twin; `node scripts/shot-crops.mjs <game>` must pass. A seeded load (`seeded`) ignores the preferred size, so a 4K frame loads unseeded.
- `docs/screenshots/<game>.jpg`: a real mid-game frame (16:9), shown in the game's README section with alt text
  describing the scene.
- Look at every image: the cover's name must read at a launcher grid's size, and the screenshots must show the
  game at its best.

## CI and releases

`.github/workflows/ci.yml` (push to main, pull requests) builds every game in `games.txt` as a cart, runs the
prompt check, the kit tests, cart-version and cart-smoke. `.github/workflows/release.yml` (a `v*` tag) waits for
the commit's green run on main, builds the release carts and attaches them to the tag's GitHub release, with the
version's `CHANGELOG.md` section as notes. CHANGELOG.md holds releases only (no Unreleased section).

## Showing controls

Prompts use the engine's button prompts (`cartwheel/prompt.h`): text names the
action, and the engine draws the glyph for the device each player holds. A pad
gets a diamond of four dots with the button to press solid, a touch screen the
on-screen control.

### The keyboard

Every wasmcart host (the play site, wasmcart-native, the libretro core, romdev's
playtest) maps the keyboard to pad 0 with one common keymap, the same for every
cart. So games read the controller only:

- Bind no keys: no `key:` in a binding string or a project.cwproj input map, no
  raw keyboard reads (`cw_input_raw()->keys`, `CW_EVENT_KEY`). Every action
  has a pad binding; mouse and touch bindings stay.
- Name no keys: no "Space", "Enter", "Esc", "Tab", "WASD", "arrow keys", key
  letters or `{key:...}` markup in any prompt, tip, help or rules text, and no
  branch on `CW_PROMPT_KEYBOARD` with keyboard-only lines.
- A keyboard player reads the pad's glyphs: `bk_prompt_pad()` (boardkit, called
  first in every game's render) draws a seat the engine sees on the keyboard or
  the mouse as the pad. Call it in a new game too.
- `node tests/no-game-keys.mjs` checks the first two (CI runs it), with a control
  that must fail.

- Never write a button's name or colour in text or art: `{jump}: hop a gap`, not
  a letter or "the green button". Different pads put different letters and
  colours on the same button, and a phone has none. The word "Start"
  is the one exception.
- Text says what the button does; the glyph says which one. Draw text that holds
  prompts with `cw_prompt_text` (markup: `{action}`, `{left|right}` for a pair,
  `{pad:west}` for one physical input), and single glyphs with
  `cw_prompt_action` or `cw_prompt_binding`.
- Colours belong to the game. A green lane is fine; telling the player to press
  green is not.
- When a design is about position (lanes, answer slots), lay it out where the
  buttons sit: west, south, east left to right, or a diamond.
- Confirm is south and back is east on every pad.
- Do not track the last device yourself: ask `cw_prompt_device_of`.
- Pass the seat to a prompt that one player reads (a split-screen HUD, a ready
  slot) and `-1` to one every seat reads (a title, an instructions card).
- Every pad has four face buttons, a d-pad, two shoulders, Start and Back.
  Sticks and analog triggers are not always there: anything a game needs must
  also have a binding on a button or the d-pad.

`check-prompts.mjs` fails on the usual slips in string literals ("A: jump",
"(B)", "press X", "LB / RB", "RT: gas"). It cannot see letters drawn in art or in
code, so review those by hand; keyboard hints such as "W / S: gas" have no place
at all (the keyboard is pad 0). A line that really means it carries `prompt-ok: <reason>` on it
or on the line above.
