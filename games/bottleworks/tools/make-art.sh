#!/usr/bin/env bash
# Bottleworks's launcher art (games/bottleworks/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on the green glass bottles of a bottling carousel), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in Bungee (tools/fonts, SIL OFL; not in the cart).
#   games/bottleworks/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh bottleworks bottleworks_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/bottleworks"; ART="$ROOT/games/bottleworks/art"; FONT="$ROOT/games/bottleworks/tools/fonts/Bungee-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/bottleworks/tools/art-plan.mjs"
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
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot person shot-1.jpg   # a person's turn in the order auction: Drop out lit and explained
shot play-1 shot-2.jpg   # round four: works full of machines, an order tile picked for auction
shot play-3 shot-3.jpg   # round two: tiles bought off the belt
COVER_CX=0.56 ICON_CX=0.57 ICON_CY=0.57 ICON_S=0.72 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/bottleworks.jpg"
ls -la "$ART"
