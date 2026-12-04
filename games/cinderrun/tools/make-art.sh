#!/usr/bin/env bash
# Cinder Run's launcher art (games/cinderrun/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on a red rig on the burning road), the screenshots
# frames cut around what each shows. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name in Fira Sans Bold (the engine's UI font family, SIL Open Font Licence): ember orange over a charcoal rim.
#   games/cinderrun/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh cinderrun cinderrun_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/cinderrun"; ART="$ROOT/games/cinderrun/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/cinderrun/tools/art-plan.mjs"
# every frame with its text audit and HUD-less twin (scripts/art-shots.mjs): trim lines and scripts/shot-crops.mjs read them
export ART_TEXTS=1
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" cinderrun-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 3000x760 xc:none -font "$FONT" -pointsize 360 -gravity center \
  -fill "#0b0706" -stroke "#0b0706" -strokewidth 40 -annotate +10+16 "CINDER RUN" \
  -fill "#2a1610" -stroke "#2a1610" -strokewidth 46 -annotate +0+0 "CINDER RUN" \
  -fill "#b8360f" -stroke "#b8360f" -strokewidth 16 -annotate +0+0 "CINDER RUN" \
  \( -size 3000x760 gradient:"#ffd27a-#ff6a1a" \) -compose src-atop -composite \
  -compose over -fill none -stroke "#ffe3a8" -strokewidth 3 -annotate +0+0 "CINDER RUN" \
  -trim +repage -bordercolor none -border 28 "$ART/logo.png"
# the screenshots: each frame cut around what it shows, so the words read on a phone
crop() { convert "$OUT/$1.png" -crop "$2" +repage -resize 1920x1080! -quality 90 "$ART/$3"; }
# a trim line cuts as crop does and leaves out every text and HUD piece its edge would cut (scripts/shot-crops.mjs --trim)
trim() { node "$ROOT/scripts/shot-crops.mjs" --trim "$OUT/$1.png" "$2" "$OUT/$3.png" > /dev/null; convert "$OUT/$3.png" -resize 1920x1080! -quality 90 "$ART/$3"; rm -f "$OUT/$3.png"; }
crop person-way 2048x1152+640+432 shot-1.jpg   # focus=1600x900+880+570 a person's turn: the way chosen, straight on for seven rows
crop play-1 2560x1440+640+344 shot-2.jpg   # focus=1600x900+1120+570 four crews mid-race, a sting fired
crop play-4 1920x1080+720+400 shot-3.jpg   # focus=1600x900+880+470 the road falls away into the ash
COVER_CX=0.5 ICON_CX=0.5 ICON_CY=0.55 ICON_S=0.7 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-cover.png" "$OUT/stage-wide.png"
convert "$ART/shot-2.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/cinderrun.jpg"
ls -la "$ART"
