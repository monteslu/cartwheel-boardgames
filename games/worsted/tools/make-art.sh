#!/usr/bin/env bash
# Worsted's launcher art (games/worsted/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a colliery's headframe and works by the railway), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Alfa Slab One (tools/fonts, SIL OFL; not in the cart).
#   games/worsted/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh worsted worsted_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/worsted"; ART="$ROOT/games/worsted/art"; FONT="$ROOT/games/worsted/tools/fonts/AlfaSlabOne-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/worsted/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" worsted-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3400x760 xc:none -font "$FONT" -pointsize 500 -gravity center -kerning 12 \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +10+16 "WORSTED" \
  -fill "#2a1a10" -stroke "#2a1a10" -strokewidth 46 -annotate +0+0 "WORSTED" \
  -fill "#a8422c" -stroke "#a8422c" -strokewidth 16 -annotate +0+0 "WORSTED" \
  -fill "#f4e6c2" -stroke "#f4e6c2" -strokewidth 3 -annotate +0+0 "WORSTED" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 2304x1296+1376+864 shot-1.jpg   # focus=2160x380+1455+1775 a person's turn: a brewery to build in Leeds, its points in words
trim play-2 1920x1080+1048+568 shot-2.jpg   # focus=1600x900+1120+660 the canal era: canals between the towns
trim play-3 1920x1080+720+800 shot-3.jpg   # focus=1600x900+880+900 the railway era: paying with a card
COVER_CX=0.65 ICON_CX=0.68 ICON_CY=0.42 ICON_S=0.55 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-c.png" "$OUT/stage-cover-c.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/worsted.jpg"
ls -la "$ART"
