#!/usr/bin/env bash
# Sunpeak Trail's launcher art (games/sunpeaktrail/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on explorers on the hex trail through jungle and water), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Fira Sans Bold (the engine's font), warm gold on a dark rim.
#   games/sunpeaktrail/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh sunpeaktrail sunpeaktrail_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/sunpeaktrail"; ART="$ROOT/games/sunpeaktrail/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/sunpeaktrail/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sunpeaktrail-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3400x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#120a04" -stroke "#120a04" -strokewidth 34 -annotate +12+16 "Sunpeak Trail" \
  -fill "#3a2208" -stroke "#3a2208" -strokewidth 46 -annotate +0+0 "Sunpeak Trail" \
  -fill "#e89a28" -stroke "#e89a28" -strokewidth 16 -annotate +0+0 "Sunpeak Trail" \
  -fill "#fff1c8" -stroke "#fff1c8" -strokewidth 4 -annotate +0+0 "Sunpeak Trail" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person-b 1920x1080+328+1080 shot-1.jpg   # focus=1700x630+440+1490 a person's turn: buying the Drifter, the cards that pay marked
trim play-2 1920x1080+960+176 shot-2.jpg   # focus=1600x900+1120+270 the trail through water and jungle
trim play-3 2112x1188+776+960 shot-3.jpg   # focus=1600x900+1120+990 an explorer on the move, its hand of cards
COVER_CX=0.3 ICON_CX=0.33 ICON_CY=0.65 ICON_S=0.45 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-wide.png" "$OUT/stage-wide.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/sunpeaktrail.jpg"
ls -la "$ART"
