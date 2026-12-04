#!/usr/bin/env bash
# Vinewright's launcher art (games/vinewright/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a purple bunch of grapes hanging under the vines), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/vinewright/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh vinewright vinewright_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/vinewright"; ART="$ROOT/games/vinewright/art"; FONT="$ROOT/games/vinewright/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/vinewright/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" vinewright-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3800x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 14 \
  -fill "#120808" -stroke "#120808" -strokewidth 40 -annotate +10+16 "VINEWRIGHT" \
  -fill "#2a0e14" -stroke "#2a0e14" -strokewidth 46 -annotate +0+0 "VINEWRIGHT" \
  -fill "#8a1e34" -stroke "#8a1e34" -strokewidth 16 -annotate +0+0 "VINEWRIGHT" \
  -fill "#f3dc9a" -stroke "#f3dc9a" -strokewidth 3 -annotate +0+0 "VINEWRIGHT" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 2304x1296+136+0 shot-1.jpg   # focus=1440x560+990+40 a person's turn: a dawn row picked, what it gives in words
crop play-2 1920x1080+72+256 shot-2.jpg   # focus=1760x1000+150+300 summer: a worker sent to an action
crop play-3 2048x1152+104+440 shot-3.jpg   # focus=1600x900+480+570 later: estates with vines, wine and orders
COVER_CX=0.58 ICON_CX=0.58 ICON_CY=0.56 ICON_S=0.42 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-bunch-3.png" "$OUT/stage-bunch-3.png" "$OUT/stage-bunch-2.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/vinewright.jpg"
ls -la "$ART"
