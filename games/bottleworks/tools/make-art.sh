#!/usr/bin/env bash
# Bottleworks' launcher art (games/bottleworks/art) and the README's screenshot, from the cart's own frames through
# romdev (tools/shot.mjs), cropped and composed with ImageMagick. The logo is the name set in Bungee (tools/fonts, SIL OFL;
# not in the cart).
#   games/bottleworks/tools/make-art.sh [--shots-only | --compose-only]   (build the carts first: scripts/build.sh bottleworks bottleworks_auto)
# The frames come from seeded games at short pacing (BOTTLEWORKS_FAST): the same games every run.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/bottleworks"; ART="$ROOT/games/bottleworks/art"; FONT="$ROOT/games/bottleworks/tools/fonts/Bungee-Regular.ttf"
SHOT="node $ROOT/games/bottleworks/tools/shot.mjs"
COVER_NAME="${COVER_NAME:-$ROOT/scripts/cover-name.sh}"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" != --compose-only ]; then
  # four works in round three: bottlers turning, robot arms swinging, the market on the belt
  $SHOT bottleworks_auto "$OUT/play-1.png" --until 'bw.round>2' --after ${A1:-150} BOTTLEWORKS_SEATS=c1,c2,c0,c1 BOTTLEWORKS_SEED=${S1:-4} BOTTLEWORKS_FAST=1
  # a person's choice: the order auction's plates lit, the tile under the cursor ringed
  $SHOT bottleworks "$OUT/play-2.png" --frames ${F2:-400} BOTTLEWORKS_SEATS=p:c1:c0 BOTTLEWORKS_SEED=${S2:-3} BOTTLEWORKS_HELP=0
  # three works building in round two: tiles bought off the belt, a see-through tile where the next would go
  $SHOT bottleworks_auto "$OUT/play-3.png" --until 'bw.round>1' --after ${A3:-120} BOTTLEWORKS_SEED=${S3:-9} BOTTLEWORKS_FAST=1
  # the end of a two-player game: the final count
  $SHOT bottleworks_auto "$OUT/play-4.png" --until 'bw.games_done>0' --after 60 BOTTLEWORKS_SEATS=c2,c1 BOTTLEWORKS_SEED=${S4:-5} BOTTLEWORKS_FAST=1
  # the key frame: the table alone at 4K, four full works late in the game
  $SHOT bottleworks_auto "$OUT/key-0.png" --size 3840x2160 --until 'bw.round>3' --after ${AK:-150} BOTTLEWORKS_SEATS=c1,c2,c0,c1 BOTTLEWORKS_SEED=${S1:-4} BOTTLEWORKS_FAST=1 BK_NO_HUD=1
  [ "${1:-}" = --shots-only ] && exit 0
fi
# the logo: the name in Bungee, soda red and cream on a dark outline, on transparency
convert -size 3000x700 xc:none -font "$FONT" -pointsize 330 -gravity center \
  -fill "#10161a" -stroke "#10161a" -strokewidth 36 -annotate +12+16 "BOTTLEWORKS" \
  -fill "#1f5f5c" -stroke "#1f5f5c" -strokewidth 26 -annotate +0+0 "BOTTLEWORKS" \
  -fill "#e04432" -stroke "#e04432" -strokewidth 6 -annotate +0+0 "BOTTLEWORKS" \
  -fill "#fff2d8" -stroke none -annotate +0-4 "BOTTLEWORKS" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
cp "$ROOT/games/bottleworks/tools/art.json" "$ART/art.json" # (the manifest goes in with the pictures: a build with it and no pictures fails)
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of one whole works (bays, machines, crew and the canteen), from below the supply shelf so no
# label row is cut at an edge, the name across the top over the floor
convert "$OUT/key-0.png" -resize 3840x2160! -crop ${COVER_W:-992}x${COVER_H:-1488}+${COVER_X:-56}+${COVER_Y:-672} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$COVER_NAME" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -18x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -25x-5 -fill "rgba(0,0,0,0.5)" -draw "rectangle 0,390 1920,690" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a bottler and its neighbours, close
convert "$OUT/key-0.png" -resize 3840x2160! -crop ${ICON_S:-640}x${ICON_S:-640}+${ICON_X:-1040}+${ICON_Y:-1090} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-1}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/bottleworks.jpg"
ls -la "$ART"
