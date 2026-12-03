#!/usr/bin/env bash
# Smokestack's launcher art (games/smokestack/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a city and its goods on the valley), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Bungee (tools/fonts, SIL OFL; not in the cart).
#   games/smokestack/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh smokestack smokestack_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/smokestack"; ART="$ROOT/games/smokestack/art"; FONT="$ROOT/games/smokestack/tools/fonts/Bungee-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/smokestack/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" smokestack-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x700 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +12+18 SMOKESTACK \
  -fill "#2a1a10" -stroke "#2a1a10" -strokewidth 40 -annotate +0+0 SMOKESTACK \
  -fill "#c98a3a" -stroke "#c98a3a" -strokewidth 14 -annotate +0+0 SMOKESTACK \
  -fill "#f6e2b4" -stroke "#f6e2b4" -strokewidth 2 -annotate +0+0 SMOKESTACK \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
crop person 2880x1620+0+540 shot-1.jpg   # a person's turn in the auction: Drop out lit and explained
crop play-3 3200x1800+160+360 shot-2.jpg   # four railways hauling goods
crop play-2 3200x1800+160+360 shot-3.jpg   # track laid across the large valley
crop play-4 3200x1800+160+360 shot-4.jpg   # two players on the small valley
COVER_CX=0.57 ICON_CX=0.62 ICON_CY=0.5 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-cover.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/smokestack.jpg"
ls -la "$ART"
