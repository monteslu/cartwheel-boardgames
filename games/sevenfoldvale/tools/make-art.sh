#!/usr/bin/env bash
# Sevenfold Vale's launcher art (games/sevenfoldvale/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a cottage on the vale's hexes), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Marcellus (tools/fonts, SIL OFL; not in the cart).
#   games/sevenfoldvale/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh sevenfoldvale sevenfoldvale_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/sevenfoldvale"; ART="$ROOT/games/sevenfoldvale/art"; FONT="$ROOT/games/sevenfoldvale/tools/fonts/Marcellus-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/sevenfoldvale/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sevenfoldvale-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
NAME="SEVENFOLD VALE"
convert -size 3600x700 xc:none -font "$FONT" -pointsize 340 -gravity center \
  -fill "#0e0a06" -stroke "#0e0a06" -strokewidth 40 -annotate +12+18 "$NAME" \
  -fill "#2b2014" -stroke "#2b2014" -strokewidth 36 -annotate +0+0 "$NAME" \
  -fill "#7aa04a" -stroke "#7aa04a" -strokewidth 12 -annotate +0+0 "$NAME" \
  -fill "#f7ecc8" -stroke "#f7ecc8" -strokewidth 2 -annotate +0+0 "$NAME" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 1920x1080+0+760 shot-1.jpg   # focus=1780x940+20+880 a person's turn: a folk chosen, its home land and keep in words
crop play-2 2144x1206+640+536 shot-2.jpg   # focus=1600x900+1120+670 the first cottages: the hexes a cottage may start on lit
crop play-3 2176x1224+832+936 shot-3.jpg   # focus=1600x900+1120+990 building on new land, its cost in words
crop play-4 1920x1080+720+736 shot-4.jpg   # focus=1600x900+880+830 reshaping a hex, two players
COVER_CX=0.5 ICON_CX=0.55 ICON_CY=0.55 ICON_S=0.8 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/sevenfoldvale.jpg"
ls -la "$ART"
