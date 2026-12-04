#!/usr/bin/env bash
# Ashlar's launcher art (games/ashlar/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a finished wonder on its plinth among the coins and city cards), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel, cut stone and bronze.
#   games/ashlar/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh ashlar ashlar_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/ashlar"; ART="$ROOT/games/ashlar/art"; FONT="$ROOT/games/ashlar/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/ashlar/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" ashlar-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x760 xc:none -font "$FONT" -pointsize 540 -gravity center -kerning 30 \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +10+16 "ASHLAR" \
  -fill "#3a2a18" -stroke "#3a2a18" -strokewidth 46 -annotate +0+0 "ASHLAR" \
  -fill "#c08a3a" -stroke "#c08a3a" -strokewidth 16 -annotate +0+0 "ASHLAR" \
  -fill "#f4e6c4" -stroke "#f4e6c4" -strokewidth 3 -annotate +0+0 "ASHLAR" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 2240x1260+0+280 shot-1.jpg   # focus=1260x1220+240+280 a person's pick: the Herbalist card in words, what it costs and gives
crop play-1 1920x1080+936+312 shot-2.jpg   # focus=1800x900+1000+400 age II: cities of cards around the table
crop play-2 1920x1080+888+1080 shot-3.jpg   # focus=1900x500+900+1650 age III: a society card in words
COVER_CX=0.45 ICON_CX=0.45 ICON_CY=0.5 ICON_S=0.85 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-f.png" "$OUT/stage-cover-f.png" "$OUT/stage-wide.png"
convert "$ART/shot-1.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/ashlar.jpg"
ls -la "$ART"
