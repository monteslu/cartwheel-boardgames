#!/usr/bin/env bash
# Fever Line's launcher art (games/feverline/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on pawns, fever cubes and clinics on the world map), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Fira Sans Bold (the engine's font).
#   games/feverline/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh feverline feverline_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/feverline"; ART="$ROOT/games/feverline/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/feverline/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" feverline-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#03070c" -stroke "#03070c" -strokewidth 34 -annotate +12+16 "Fever Line" \
  -fill "#0b2a33" -stroke "#0b2a33" -strokewidth 46 -annotate +0+0 "Fever Line" \
  -fill "#2ab8c8" -stroke "#2ab8c8" -strokewidth 16 -annotate +0+0 "Fever Line" \
  -fill "#e8fbff" -stroke "#e8fbff" -strokewidth 4 -annotate +0+0 "Fever Line" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot person shot-1.jpg   # a person's turn: a city named in words, its fever and what the hand can do
shot play-2 shot-2.jpg   # late in a game: three cures found, the fever's cubes and clinics across the world map, four roles' hands along the front
shot play-3 shot-3.jpg   # early in a game: four roles at work, each one's city and hand of city cards along the front, the fever map above
COVER_CX=0.3 ICON_CX=0.7 ICON_CY=0.4 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-wide.png" "$OUT/stage-cover-c.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/feverline.jpg"
ls -la "$ART"
