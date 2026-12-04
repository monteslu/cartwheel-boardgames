#!/usr/bin/env bash
# Lampline's launcher art (games/lampline/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on trains of every colour on the routes), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Fira Sans Bold (the engine's font).
#   games/lampline/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh lampline lampline_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/lampline"; ART="$ROOT/games/lampline/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/lampline/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" lampline-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#1a120a" -stroke "#1a120a" -strokewidth 34 -annotate +12+16 "Lampline" \
  -fill "#3a240e" -stroke "#3a240e" -strokewidth 46 -annotate +0+0 "Lampline" \
  -fill "#e89a2a" -stroke "#e89a2a" -strokewidth 16 -annotate +0+0 "Lampline" \
  -fill "#fff3d0" -stroke "#fff3d0" -strokewidth 4 -annotate +0+0 "Lampline" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person 2560x1440+1264+176 shot-1.jpg   # focus=1600x900+1440+450 a person's turn: the yellow card in the market, in words
crop play-3 2048x1152+840+248 shot-2.jpg   # focus=1600x900+1120+470 Europe late: a ticket joined, its points in words
crop play-2 2176x1224+632+392 shot-3.jpg   # focus=1600x900+960+570 the Alps: routes claimed in every colour
COVER_CX=0.5 ICON_CX=0.55 ICON_CY=0.6 ICON_S=0.65 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-wide.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/lampline.jpg"
ls -la "$ART"
