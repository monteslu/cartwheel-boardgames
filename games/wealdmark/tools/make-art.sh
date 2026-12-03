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
crop person-lay 2880x1620+280+540 shot-1.jpg   # a person's turn: a lit square the tile fits, in words
crop person-later 2880x1620+800+540 shot-2.jpg   # which way round: the tile turned, its edges in words
crop play-3 2560x1440+800+400 shot-3.jpg   # the land spreading, wardens on roads and towns
crop play-4 2560x1440+640+200 shot-4.jpg   # late: a warden stands on the town
COVER_CX=0.45 ICON_CX=0.5 ICON_CY=0.42 ICON_S=0.45 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-4.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/wealdmark.jpg"
ls -la "$ART"
