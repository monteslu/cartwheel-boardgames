#!/usr/bin/env bash
# Saltmark's launcher art (games/saltmark/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on an office house and a trader on the sea chart), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/saltmark/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh saltmark saltmark_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/saltmark"; ART="$ROOT/games/saltmark/art"; FONT="$ROOT/games/saltmark/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/saltmark/tools/art-plan.mjs"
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
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot person shot-1.jpg   # a person's turn: an empty trading post named in words, the lit route
shot play-2 shot-2.jpg   # traders and offices of three companies across the sea chart of the northern ports, a computer pushing a rival's trader aside
shot play-3 shot-3.jpg   # four companies late in a game
COVER_CX=0.25 ICON_CX=0.24 ICON_CY=0.6 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-b.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/saltmark.jpg"
ls -la "$ART"
