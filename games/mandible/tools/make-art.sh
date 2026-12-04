#!/usr/bin/env bash
# Mandible's launcher art (games/mandible/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a carved insect piece), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Oswald (tools/fonts, SIL OFL; not in the cart).
#   games/mandible/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh mandible mandible_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/mandible"; ART="$ROOT/games/mandible/art"; FONT="$ROOT/games/mandible/tools/fonts/Oswald-VF.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/mandible/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" mandible-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2800x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 18 \
  -fill "#0d0805" -stroke "#0d0805" -strokewidth 34 -annotate +10+16 MANDIBLE \
  -fill "#3a2414" -stroke "#3a2414" -strokewidth 44 -annotate +0+0 MANDIBLE \
  -fill "#d6a93e" -stroke "#d6a93e" -strokewidth 14 -annotate +0+0 MANDIBLE \
  -fill "#f3ead8" -stroke "#f3ead8" -strokewidth 3 -annotate +0+0 MANDIBLE \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person-ghost 1920x1080+960+568 shot-1.jpg   # focus=1600x900+1120+660 a person's turn: the Empress's ghost where it would go, the move in words
trim person-reply 1984x1116+848+368 shot-2.jpg   # focus=1600x900+1040+560 a person's turn: a piece chosen in the tray, its moves in words
crop play-3 2560x1440+520+500 shot-3.jpg   # focus=1600x900+1000+770 the group mid-game, the reachable spaces ringed
crop play-4 2560x1440+640+480 shot-4.jpg   # focus=1600x900+1120+750 the opening: each side's reserve stacked
COVER_CX=0.5 ICON_CX=0.55 ICON_CY=0.5 ICON_S=0.8 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-3.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/mandible.jpg"
ls -la "$ART"
