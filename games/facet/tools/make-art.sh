#!/usr/bin/env bash
# Facet's launcher art (games/facet/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a cut ruby on its stack), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in the game's Cinzel, in gold.
#   games/facet/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh facet facet_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/facet"; ART="$ROOT/games/facet/art"; FONT="$ROOT/games/facet/assets/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/facet/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" facet-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2400x720 xc:none -font "$FONT" -pointsize 440 -gravity center \
  -fill "#120a02" -stroke "#120a02" -strokewidth 30 -annotate +10+14 FACET \
  -fill "#2e1c06" -stroke "#2e1c06" -strokewidth 44 -annotate +0+0 FACET \
  -fill "#b07c22" -stroke "#b07c22" -strokewidth 20 -annotate +0+0 FACET \
  -fill "#f6e3a4" -stroke "#f6e3a4" -strokewidth 6 -annotate +0+0 FACET \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 2304x1296+1184+864 shot-1.jpg   # focus=1600x900+1540+900 a person's turn: a commission lifted, Set aside lit and explained
trim person 2368x1332+1016+0 shot-2.jpg   # focus=1720x1000+1070+10 the chosen commission's cost and the market
crop play-2 2560x1440+1280+304 shot-3.jpg   # focus=1600x900+1760+830 guild mats mid-game
crop play-3 2240x1260+104+472 shot-4.jpg   # focus=1600x900+480+670 the stone tray with its counts, early
COVER_CX=0.48 ICON_CX=0.5 ICON_CY=0.42 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover.png" "$OUT/stage-wide.png"
convert "$ART/shot-1.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/facet.jpg"
ls -la "$ART"
