#!/usr/bin/env bash
# Northlight Fair's launcher art (games/northlightfair/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on the fair's brass bell under the night sky), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in the game's Oswald.
#   games/northlightfair/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh northlightfair northlightfair_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
G="$ROOT/games/northlightfair"
OUT="$ROOT/out/art/northlightfair"; ART="$G/art"; FONT="$G/assets/fonts/Oswald-VF.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/northlightfair/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" northlightfair-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2600x700 xc:none -font "$FONT" -pointsize 330 -gravity center \
  -fill "#06141a" -stroke "#06141a" -strokewidth 34 -annotate +8+12 "NORTHLIGHT FAIR" \
  -fill "#0d3b3a" -stroke "#0d3b3a" -strokewidth 22 -annotate +0+0 "NORTHLIGHT FAIR" \
  -fill "#5fe0b0" -stroke "#5fe0b0" -strokewidth 8 -annotate +0+0 "NORTHLIGHT FAIR" \
  -fill "#f4f0e2" -stroke none -annotate +0+0 "NORTHLIGHT FAIR" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person 2240x1260+816+776 shot-1.jpg   # focus=2130x1100+870+860 a person's bid: its stone named in words, the row's worth on the seat panel
trim play-2 2112x1188+1392+544 shot-2.jpg   # focus=2096x880+1398+700 goods on the row, two traders' stones and goods
trim play-3 2112x1188+1392+544 shot-3.jpg   # focus=2096x880+1398+700 the first season: light on the sky board, bids on the stones
COVER_CX=0.5 ICON_CX=0.5 ICON_CY=0.5 ICON_S=0.75 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/northlightfair.jpg"
ls -la "$ART"
