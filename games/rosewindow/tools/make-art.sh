#!/usr/bin/env bash
# Rose Window's launcher art (games/rosewindow/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a window of glass dice), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Uncial Antiqua (tools/fonts, SIL OFL; not in the cart).
#   games/rosewindow/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh rosewindow rosewindow_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/rosewindow"; ART="$ROOT/games/rosewindow/art"; FONT="$ROOT/games/rosewindow/tools/fonts/UncialAntiqua-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/rosewindow/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" rosewindow-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x760 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#120a06" -stroke "#120a06" -strokewidth 34 -annotate +10+16 "Rose Window" \
  -fill "#2b2b30" -stroke "#2b2b30" -strokewidth 40 -annotate +0+0 "Rose Window" \
  -fill "#c22a3c" -stroke "#c22a3c" -strokewidth 14 -annotate +0+0 "Rose Window" \
  -fill "#ffe7b0" -stroke "#ffe7b0" -strokewidth 3 -annotate +0+0 "Rose Window" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot person-frames shot-1.jpg   # a person's turn: two windows offered, one named in words
shot person-ghost shot-2.jpg   # a die held over a lit pane, the pane's rule in words
shot person-later shot-3.jpg   # a die in the pool picked, where it fits
shot play-3 shot-4.jpg   # windows filling, the tools above
COVER_CX=0.55 ICON_CX=0.45 ICON_CY=0.6 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-4.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/rosewindow.jpg"
ls -la "$ART"
