#!/usr/bin/env bash
# Saltmark's launcher art (games/saltmark/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on an office house and a trader on the sea chart), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/saltmark/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh saltmark saltmark_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/saltmark"; ART="$ROOT/games/saltmark/art"; FONT="$ROOT/games/saltmark/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/saltmark/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" saltmark-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3400x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 18 \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +10+16 "SALTMARK" \
  -fill "#3a2414" -stroke "#3a2414" -strokewidth 46 -annotate +0+0 "SALTMARK" \
  -fill "#b0302a" -stroke "#b0302a" -strokewidth 16 -annotate +0+0 "SALTMARK" \
  -fill "#f6e8c4" -stroke "#f6e8c4" -strokewidth 3 -annotate +0+0 "SALTMARK" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person 1920x1080+0+800 shot-1.jpg   # focus=1400x760+20+1085 a person's turn: an empty trading post named in words, the lit route
crop play-2 1984x1116+1088+648 shot-2.jpg   # focus=1920x900+1110+700 traders and offices across the chart
trim play-3 1920x1080+960+800 shot-3.jpg   # focus=1600x900+1120+900 four companies late in a game
COVER_CX=0.25 ICON_CX=0.24 ICON_CY=0.6 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/saltmark.jpg"
ls -la "$ART"
