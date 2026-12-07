#!/usr/bin/env bash
# Hoardwake's launcher art (games/hoardwake/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on the sleeping dragon on its hoard), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Fira Sans Bold (the engine's font).
#   games/hoardwake/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh hoardwake hoardwake_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/hoardwake"; ART="$ROOT/games/hoardwake/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/hoardwake/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" hoardwake-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3400x720 xc:none -font "$FONT" -pointsize 420 -gravity center \
  -fill "#0e0604" -stroke "#0e0604" -strokewidth 34 -annotate +12+16 "Hoardwake" \
  -fill "#3a0e08" -stroke "#3a0e08" -strokewidth 46 -annotate +0+0 "Hoardwake" \
  -fill "#e8622a" -stroke "#e8622a" -strokewidth 16 -annotate +0+0 "Hoardwake" \
  -fill "#ffe6c0" -stroke "#ffe6c0" -strokewidth 4 -annotate +0+0 "Hoardwake" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot person shot-1.jpg   # a person's turn: the Gate Hall named, the dragon's anger and the bag
shot play-2 shot-2.jpg   # the warren under the dragon, burglars in the halls
shot play-3 shot-3.jpg   # later in a game: four burglars deeper in the warren, the dragon's anger rising, the deep row of cards with their skills and costs
COVER_CX=0.45 ICON_CX=0.5 ICON_CY=0.45 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-cover.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/hoardwake.jpg"
ls -la "$ART"
