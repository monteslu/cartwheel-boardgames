#!/usr/bin/env bash
# Larchmere's launcher art (games/larchmere/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on an estate's hex tiles, a castle in front), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/larchmere/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh larchmere larchmere_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/larchmere"; ART="$ROOT/games/larchmere/art"; FONT="$ROOT/games/larchmere/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/larchmere/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" larchmere-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3600x700 xc:none -font "$FONT" -pointsize 420 -gravity center \
  -fill "#0a0d10" -stroke "#0a0d10" -strokewidth 34 -annotate +10+16 "LARCHMERE" \
  -fill "#1d3a52" -stroke "#1d3a52" -strokewidth 44 -annotate +0+0 "LARCHMERE" \
  -fill "#8a5a24" -stroke "#8a5a24" -strokewidth 16 -annotate +0+0 "LARCHMERE" \
  -fill "#f6e2b0" -stroke "#f6e2b0" -strokewidth 4 -annotate +0+0 "LARCHMERE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person-die 2176x1224+1208+16 shot-1.jpg   # focus=1600x900+1300+225 a person's turn: a stall's tile picked, its rule in words
crop person-start 1920x1080+1328+928 shot-2.jpg   # focus=1600x900+1500+1035 a person's turn: the dice, the one chosen and what it does
crop play-3 1920x1080+1680+144 shot-3.jpg   # focus=1600x900+1840+225 a lake filled on a computer estate
crop play-3 2400x1350+0+624 shot-4.jpg   # focus=1600x900+400+1035 an estate filling, the market and the dice
COVER_CX=0.55 ICON_CX=0.72 ICON_CY=0.5 ICON_S=0.75 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/larchmere.jpg"
ls -la "$ART"
