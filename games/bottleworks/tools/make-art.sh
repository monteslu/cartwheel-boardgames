#!/usr/bin/env bash
# Bottleworks's launcher art (games/bottleworks/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on the green glass bottles of a bottling carousel), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in Bungee (tools/fonts, SIL OFL; not in the cart).
#   games/bottleworks/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh bottleworks bottleworks_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/bottleworks"; ART="$ROOT/games/bottleworks/art"; FONT="$ROOT/games/bottleworks/tools/fonts/Bungee-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/bottleworks/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" bottleworks-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x700 xc:none -font "$FONT" -pointsize 330 -gravity center \
  -fill "#10161a" -stroke "#10161a" -strokewidth 36 -annotate +12+16 "BOTTLEWORKS" \
  -fill "#1f5f5c" -stroke "#1f5f5c" -strokewidth 26 -annotate +0+0 "BOTTLEWORKS" \
  -fill "#e04432" -stroke "#e04432" -strokewidth 6 -annotate +0+0 "BOTTLEWORKS" \
  -fill "#fff2d8" -stroke none -annotate +0-4 "BOTTLEWORKS" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 1920x1080+1392+544 shot-1.jpg   # focus=1600x900+1420+570 a person's turn in the order auction: Drop out lit and explained
crop person 1920x1080+992+1080 shot-2.jpg   # focus=1700x700+1100+1400 the same turn: the works below and the choice in words
crop play-1 2176x1224+464+936 shot-3.jpg   # focus=1600x900+480+990 round four: works full of machines, an order tile picked for auction
crop play-3 1920x1080+960+392 shot-4.jpg   # focus=1600x900+1120+470 round two: tiles bought off the belt
COVER_CX=0.56 ICON_CX=0.57 ICON_CY=0.57 ICON_S=0.72 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/bottleworks.jpg"
ls -la "$ART"
