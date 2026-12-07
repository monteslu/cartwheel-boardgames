#!/usr/bin/env bash
# Smalti's launcher art (games/smalti/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on one workshop's four tiles), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in Cinzel, in gold on lapis.
#   games/smalti/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh smalti smalti_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/smalti"; ART="$ROOT/games/smalti/art"; FONT="$ROOT/games/smalti/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/smalti/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" smalti-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2600x760 xc:none -font "$FONT" -pointsize 440 -gravity center \
  -fill "#0b1220" -stroke "#0b1220" -strokewidth 34 -annotate +10+16 SMALTI \
  -fill "#14305e" -stroke "#14305e" -strokewidth 44 -annotate +0+0 SMALTI \
  -fill "#c8a24a" -stroke "#c8a24a" -strokewidth 16 -annotate +0+0 SMALTI \
  -fill "#f7efdc" -stroke "#f7efdc" -strokewidth 4 -annotate +0+0 SMALTI \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot play-1 shot-1.jpg   # a person's pick: the workshop chosen and its tiles named
shot play-2 shot-2.jpg   # the tiles held, their ghost on the staging row
shot play-3 shot-3.jpg   # round five: four players' boards of coloured glass around the round trays and the centre pool
shot play-4 shot-4.jpg   # a board filling, a tile falling into place
COVER_CX=0.49 ICON_CX=0.5 ICON_CY=0.55 ICON_S=0.85 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-wide.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/smalti.jpg"
ls -la "$ART"
