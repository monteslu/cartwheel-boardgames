#!/usr/bin/env bash
# Kilowatt Country's launcher art (games/kilowattcountry/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on lit houses of three companies on the glowing grid), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Oswald (tools/fonts, SIL OFL; not in the cart).
#   games/kilowattcountry/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh kilowattcountry kilowattcountry_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/kilowattcountry"; ART="$ROOT/games/kilowattcountry/art"; FONT="$ROOT/games/kilowattcountry/tools/fonts/Oswald-VF.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/kilowattcountry/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" kilowattcountry-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3800x760 xc:none -font "$FONT" -pointsize 470 -gravity center -kerning 10 \
  -fill "#04070f" -stroke "#04070f" -strokewidth 34 -annotate +10+16 "KILOWATT COUNTRY" \
  -fill "#0e1a33" -stroke "#0e1a33" -strokewidth 44 -annotate +0+0 "KILOWATT COUNTRY" \
  -fill "#e08a20" -stroke "#e08a20" -strokewidth 14 -annotate +0+0 "KILOWATT COUNTRY" \
  -fill "#ffe6a0" -stroke "#ffe6a0" -strokewidth 3 -annotate +0+0 "KILOWATT COUNTRY" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
crop person 2880x1620+0+400 shot-1.jpg   # a person's turn: a plant in the market named in words
crop play-2 2560x1440+960+400 shot-2.jpg   # the grid across the USA map, the resource market beside it
crop play-3 2880x1620+480+540 shot-3.jpg   # the France map late, each company's plants
COVER_CX=0.45 ICON_CX=0.5 ICON_CY=0.55 ICON_S=0.5 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-f.png" "$OUT/stage-cover-f.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/kilowattcountry.jpg"
ls -la "$ART"
