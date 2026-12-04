#!/usr/bin/env bash
# Cupola's launcher art (games/cupola/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a domed tower and its builders), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in Oswald, white on blue.
#   games/cupola/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh cupola cupola_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/cupola"; ART="$ROOT/games/cupola/art"; FONT="$ROOT/games/cupola/tools/fonts/Oswald-VF.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/cupola/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" cupola-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2600x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 22 \
  -fill "#06142e" -stroke "#06142e" -strokewidth 34 -annotate +10+16 CUPOLA \
  -fill "#1d4fa3" -stroke "#1d4fa3" -strokewidth 40 -annotate +0+0 CUPOLA \
  -fill "#f7f4ec" -stroke "#f7f4ec" -strokewidth 4 -annotate +0+0 CUPOLA \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop play-1 2560x1440+792+352 shot-1.jpg   # a person's turn: a builder chosen, its steps lit
crop play-2 1984x1116+696+352 shot-2.jpg   # stepped: where it may build lit
crop play-3 1920x1080+960+616 shot-3.jpg   # two computer players: builders on the terrace, the first towers rising
crop play-4 1920x1080+960+456 shot-4.jpg   # four in two teams: builders on the towers, a domed tower standing
COVER_CX=0.5 ICON_CX=0.5 ICON_CY=0.55 ICON_S=0.85 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-4.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/cupola.jpg"
ls -la "$ART"
