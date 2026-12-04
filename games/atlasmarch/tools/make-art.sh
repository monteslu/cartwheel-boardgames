#!/usr/bin/env bash
# Atlas March's launcher art (games/atlasmarch/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on an army's pieces on the world map), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Oswald (tools/fonts, SIL OFL; not in the cart).
#   games/atlasmarch/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh atlasmarch atlasmarch_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/atlasmarch"; ART="$ROOT/games/atlasmarch/art"; FONT="$ROOT/games/atlasmarch/tools/fonts/Oswald-VF.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/atlasmarch/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" atlasmarch-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3400x760 xc:none -font "$FONT" -pointsize 500 -gravity center -kerning 14 \
  -fill "#0b0805" -stroke "#0b0805" -strokewidth 36 -annotate +10+16 "ATLAS MARCH" \
  -fill "#1e140c" -stroke "#1e140c" -strokewidth 46 -annotate +0+0 "ATLAS MARCH" \
  -fill "#b02a24" -stroke "#b02a24" -strokewidth 14 -annotate +0+0 "ATLAS MARCH" \
  -fill "#f3dfa8" -stroke "#f3dfa8" -strokewidth 3 -annotate +0+0 "ATLAS MARCH" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
trim person 1920x1080+848+1080 shot-1.jpg   # focus=1700x560+960+1590 a person's turn: the war's goal chosen, Conquer all in words
trim play-2 2496x1404+920+440 shot-2.jpg   # focus=2110x1340+1050+470 an attack: the roll plaques and the odds over the map
trim play-3 2176x1224+1240+504 shot-3.jpg   # focus=1800x1000+1450+620 late in a war: armies across Europe and Asia
COVER_CX=0.2 ICON_CX=0.4 ICON_CY=0.45 ICON_S=0.6 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover-c.png" "$OUT/stage-cover-b.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/atlasmarch.jpg"
ls -la "$ART"
