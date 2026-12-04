#!/usr/bin/env bash
# Lantern Harbor's launcher art (games/lanternharbor/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: the harbour boats nose to tail on the water, the lanterns behind on the quay), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/lanternharbor/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh lanternharbor lanternharbor_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/lanternharbor"; ART="$ROOT/games/lanternharbor/art"; FONT="$ROOT/games/lanternharbor/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/lanternharbor/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" lanternharbor-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3600x900 xc:none -font "$FONT" -pointsize 360 -gravity center -interline-spacing -40 \
  -fill "#070a14" -stroke "#070a14" -strokewidth 34 -annotate +10+16 "LANTERN\nHARBOR" \
  -fill "#16243f" -stroke "#16243f" -strokewidth 44 -annotate +0+0 "LANTERN\nHARBOR" \
  -fill "#c8702a" -stroke "#c8702a" -strokewidth 16 -annotate +0+0 "LANTERN\nHARBOR" \
  -fill "#ffd58a" -stroke "#ffd58a" -strokewidth 4 -annotate +0+0 "LANTERN\nHARBOR" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person 2432x1368+1272+120 shot-1.jpg   # focus=1600x900+1600+360 a person's turn: the Ferryman job named in words
crop person 2048x1152+224+704 shot-2.jpg   # focus=1600x900+640+900 the same turn: the person's harbour board and the job row
crop play-2 2560x1440+1112+560 shot-3.jpg   # focus=1600x900+1120+630 mid-game: the job row and the boards
trim play-3 1920x1080+960+1080 shot-4.jpg   # focus=1560x700+1140+1460 late: placing townsfolk after the Ferryman
COVER_CX=0.5 ICON_CX=0.5 ICON_CY=0.4 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-l.png" "$OUT/stage-cover-l.png" "$OUT/stage-wide.png"
convert "$ART/shot-1.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/lanternharbor.jpg"
ls -la "$ART"
