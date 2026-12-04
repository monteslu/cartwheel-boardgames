#!/usr/bin/env bash
# Wealdmark's launcher art (games/wealdmark/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on wardens standing on the land tiles by a church), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in IM FELL English SC (tools/fonts, SIL OFL; not in the cart).
#   games/wealdmark/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh wealdmark wealdmark_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/wealdmark"; ART="$ROOT/games/wealdmark/art"; FONT="$ROOT/games/wealdmark/tools/fonts/IMFellEnglishSC-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/wealdmark/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" wealdmark-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3200x760 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#0c1408" -stroke "#0c1408" -strokewidth 36 -annotate +10+16 "Wealdmark" \
  -fill "#2f4a1c" -stroke "#2f4a1c" -strokewidth 22 -annotate +0+0 "Wealdmark" \
  -fill "#f4ead0" -stroke "#f4ead0" -strokewidth 3 -annotate +0+0 "Wealdmark" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person-lay 2496x1404+472+440 shot-1.jpg   # focus=1600x900+920+900 a person's turn: a lit square the tile fits, in words
trim person-later 2944x1656+896+16 shot-2.jpg   # focus=1590x1640+2210+28 wide=the tooltip overlaps the next-tile panel, one piece 1632 px tall; which way round: the tile turned, its edges in words
crop play-3.png.nohud 1920x1080+1120+576 shot-3.jpg   # focus=1600x900+1280+670 the land spreading, wardens on roads and towns, the HUD hidden
crop play-4.png.nohud 1920x1080+960+376 shot-4.jpg   # focus=1600x900+1120+470 late: wardens across the land, the HUD hidden
COVER_CX=0.45 ICON_CX=0.5 ICON_CY=0.42 ICON_S=0.45 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-4.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/wealdmark.jpg"
ls -la "$ART"
