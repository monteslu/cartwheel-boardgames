#!/usr/bin/env bash
# Tideholm's launcher art (games/tideholm/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a red hamlet on the island's sand by the sea), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Marcellus (tools/fonts, SIL OFL; not in the cart).
#   games/tideholm/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh tideholm tideholm_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/tideholm"; ART="$ROOT/games/tideholm/art"; FONT="$ROOT/games/tideholm/tools/fonts/Marcellus-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/tideholm/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" tideholm-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
NAME="TIDEHOLM"
convert -size 3600x700 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#061018" -stroke "#061018" -strokewidth 40 -annotate +12+18 "$NAME" \
  -fill "#0f2c3c" -stroke "#0f2c3c" -strokewidth 36 -annotate +0+0 "$NAME" \
  -fill "#3a9fb4" -stroke "#3a9fb4" -strokewidth 12 -annotate +0+0 "$NAME" \
  -fill "#f3f0e2" -stroke "#f3f0e2" -strokewidth 2 -annotate +0+0 "$NAME" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 2176x1224+1000+208 shot-1.jpg   # focus=1600x900+1120+270 a person's turn: an island to play on, named in words
trim play-2 2176x1224+832+936 shot-2.jpg   # focus=2080x1000+880+1160 laying a path, its cost and the longest-path rule in words
crop person.png.nohud 1920x1080+968+784 shot-3.jpg   # focus=1500x740+1180+1110 the island of hexes and harbours, the HUD hidden
COVER_CX=0.45 ICON_CX=0.47 ICON_CY=0.55 ICON_S=0.55 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/tideholm.jpg"
ls -la "$ART"
