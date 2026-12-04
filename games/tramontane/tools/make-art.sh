#!/usr/bin/env bash
# Tramontane's launcher art (games/tramontane/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a Crimson flagship under sail, the fleets behind), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/tramontane/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh tramontane tramontane_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/tramontane"; ART="$ROOT/games/tramontane/art"; FONT="$ROOT/games/tramontane/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/tramontane/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" tramontane-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 4200x760 xc:none -font "$FONT" -pointsize 420 -gravity center -kerning 14 \
  -fill "#04121a" -stroke "#04121a" -strokewidth 34 -annotate +10+16 TRAMONTANE \
  -fill "#0f3440" -stroke "#0f3440" -strokewidth 42 -annotate +0+0 TRAMONTANE \
  -fill "#c99a3f" -stroke "#c99a3f" -strokewidth 14 -annotate +0+0 TRAMONTANE \
  -fill "#f4ecd8" -stroke "#f4ecd8" -strokewidth 3 -annotate +0+0 TRAMONTANE \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person-ghost 2304x1296+1480+688 shot-1.jpg   # focus=1600x900+1520+900 a person's turn: a ship chosen, the square it would sail to and its words
crop person-reply 2432x1368+1304+328 shot-2.jpg   # focus=1600x900+1520+560 a person's turn: a wind card chosen, its moves in words
crop play-4 2176x1224+568+696 shot-3.jpg   # focus=1600x900+1120+830 the fleets close in
crop play-3 2560x1440+640+400 shot-4.jpg   # focus=1600x900+1120+670 a win: the lead boat in the far harbour
COVER_CX=0.47 ICON_CX=0.47 ICON_CY=0.5 ICON_S=0.8 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-cover.png" "$OUT/stage-wide.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/tramontane.jpg"
ls -la "$ART"
