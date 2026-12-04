#!/usr/bin/env bash
# Kitamae's launcher art (games/kitamae/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a traveller and the houses of a port on the coast road), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Oswald (tools/fonts, SIL OFL; not in the cart).
#   games/kitamae/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh kitamae kitamae_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/kitamae"; ART="$ROOT/games/kitamae/art"; FONT="$ROOT/games/kitamae/tools/fonts/Oswald-VF.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/kitamae/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" kitamae-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3400x900 xc:none -font "$FONT" -pointsize 640 -gravity center -kerning 30 \
  -fill "#0c0a08" -stroke "#0c0a08" -strokewidth 44 -annotate +12+18 "KITAMAE" \
  -fill "#2a1c14" -stroke "#2a1c14" -strokewidth 48 -annotate +0+0 "KITAMAE" \
  -fill "#c8402c" -stroke "#c8402c" -strokewidth 18 -annotate +0+0 "KITAMAE" \
  -fill "#f6ead0" -stroke "#f6ead0" -strokewidth 2 -annotate +0+0 "KITAMAE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person 2432x1368+1256+792 shot-1.jpg   # focus=1600x900+1760+990 a person's turn: the Broker card in words
trim play-2 2048x1152+912+512 shot-2.jpg   # focus=1600x900+1120+570 the coast roads, houses and travellers
trim play-3 1920x1080+992+1080 shot-3.jpg   # focus=1000x620+1450+1530 late: playing the Magistrate
COVER_CX=0.45 ICON_CX=0.5 ICON_CY=0.6 ICON_S=0.5 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-c.png" "$OUT/stage-cover-c.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/kitamae.jpg"
ls -la "$ART"
