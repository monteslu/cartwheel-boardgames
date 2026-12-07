#!/usr/bin/env bash
# Ochre Row's launcher art (games/ochrerow/art) and the README's screenshot. The frames come from the carts through romdev
# in one run (tools/art-plan.mjs, scripts/art-shots.mjs, under the GPU lock): the cover, title, background and icon
# are the table staged with the cover switch (BK_COVER: a close camera on the supply bowls' heaps of pigment), the screenshots
# whole frames. Composed with ImageMagick (scripts/art-staged.sh); the logo is the name set in the game's Marcellus, in ochre.
#   games/ochrerow/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh ochrerow ochrerow_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/ochrerow"; ART="$ROOT/games/ochrerow/art"; FONT="$ROOT/games/ochrerow/assets/fonts/Marcellus-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
PLAN="$ROOT/games/ochrerow/tools/art-plan.mjs"
if [ "${1:-}" = --shots-inner ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then node "$ROOT/scripts/art-shots.mjs" "$PLAN"
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" ochrerow-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2600x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#160c04" -stroke "#160c04" -strokewidth 30 -annotate +10+14 "OCHRE ROW" \
  -fill "#3a2108" -stroke "#3a2108" -strokewidth 40 -annotate +0+0 "OCHRE ROW" \
  -fill "#c98a22" -stroke "#c98a22" -strokewidth 16 -annotate +0+0 "OCHRE ROW" \
  -fill "#f7dc9a" -stroke "#f7dc9a" -strokewidth 4 -annotate +0+0 "OCHRE ROW" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the screenshots: each the whole frame as a player sees it (the whole table and its HUD), resized
shot() { convert "$OUT/$1.png" -resize 1920x1080! -quality 90 "$ART/$2"; }
shot play-1 shot-1.jpg   # a person's turn: the Refine card chosen, Refine lit beside the bowls of pigment and the prompt to raise another cube or finish
shot play-2 shot-2.jpg   # a person's turn: the second trade card chosen with a cube left on the first, Take card lit to finish
shot play-3 shot-3.jpg   # three traders at the market: painted commissions with their coins, the row of trade cards, the four bowls of pigment and each trader's mat
shot play-4 shot-4.jpg   # a computer trader's turn: its played card and its mat
COVER_CX=0.47 ICON_CX=0.5 ICON_CY=0.55 ICON_S=0.85 "$ROOT/scripts/art-staged.sh" "$ART" "$ART/logo.png" "$OUT/stage-cover.png" "$OUT/stage-icon.png" "$OUT/stage-wide.png"
convert "$ART/shot-1.jpg" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/ochrerow.jpg"
ls -la "$ART"
