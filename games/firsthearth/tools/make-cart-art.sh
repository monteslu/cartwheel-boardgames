#!/usr/bin/env bash
# First Hearth's launcher art (games/firsthearth/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on the hearth's fire in its ring of stones), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Fira Sans Bold (the engine's UI font).
#   games/firsthearth/tools/make-cart-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh firsthearth firsthearth_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/firsthearth"; ART="$ROOT/games/firsthearth/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/firsthearth/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" firsthearth-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x720 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#120a04" -stroke "#120a04" -strokewidth 34 -annotate +12+16 "First Hearth" \
  -fill "#2c1608" -stroke "#2c1608" -strokewidth 46 -annotate +0+0 "First Hearth" \
  -fill "#b85a26" -stroke "#b85a26" -strokewidth 18 -annotate +0+0 "First Hearth" \
  -fill "#f4d9a0" -stroke "#f4d9a0" -strokewidth 4 -annotate +0+0 "First Hearth" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
crop person 2880x1620+240+160 shot-1.jpg   # a person's turn: the River named in words, what it gives below
crop play-3 2880x1620+640+0 shot-2.jpg   # a roll at the hunting grounds worked out, the round's feast
crop play-4 2880x1620+480+540 shot-3.jpg   # four villages' mats late in the game
crop play-2 2880x1620+480+0 shot-4.jpg   # the board mid season
COVER_CX=0.5 ICON_CX=0.5 ICON_CY=0.55 ICON_S=0.8 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-1.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/firsthearth.jpg"
ls -la "$ART"
