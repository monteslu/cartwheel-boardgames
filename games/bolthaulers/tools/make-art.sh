#!/usr/bin/env bash
# Bolt Haulers' launcher art (games/bolthaulers/art) and the README's screenshot, from the cart's own frames through
# romdev (tools/shot.mjs), cropped and composed with ImageMagick. The logo is the name set in Bungee (tools/fonts).
#   games/bolthaulers/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh bolthaulers bolthaulers_auto)
# The frames come from the self-playing cart at short pacing (BOLTHAULERS_FAST): the same game every run.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/bolthaulers"; ART="$ROOT/games/bolthaulers/art"; FONT="$ROOT/games/bolthaulers/tools/fonts/Bungee-Regular.ttf"
SHOT="node $ROOT/games/bolthaulers/tools/shot.mjs"
COVER_NAME="${COVER_NAME:-$ROOT/scripts/cover-name.sh}"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" != --compose-only ]; then
  # round two's build: three hulls taking shape, the yard full of tiles
  $SHOT bolthaulers_auto "$OUT/play-0.png" --frames 2050 BOLTHAULERS_FAST=1
  # the last round's flight: a side shower knocking tiles off the hulls, the route card up
  $SHOT bolthaulers_auto "$OUT/play-1.png" --until 'bh.rocks_shown>26' --after 5 BOLTHAULERS_FAST=1
  # a person's turn: the tile taken from the yard, its see-through copy on the hull where it would go
  $SHOT bolthaulers "$OUT/play-2.png" --press south@200 --frames 260 BOLTHAULERS_SEATS=p:c1 BOLTHAULERS_FAST=1 BOLTHAULERS_SEED=3
  # payday at the end of the game
  $SHOT bolthaulers_auto "$OUT/play-3.png" --until 'bh.finished>0' --after 30 BOLTHAULERS_FAST=1 BOLTHAULERS_ONE_MATCH=1
  # the key frames: the table alone at 4K, mid-flight with full hulls, and mid-build
  $SHOT bolthaulers_auto "$OUT/key-0.png" --size 3840x2160 --until 'bh.rocks_shown>12' --after 5 BOLTHAULERS_FAST=1 BK_NO_HUD=1
  $SHOT bolthaulers_auto "$OUT/key-1.png" --size 3840x2160 --frames 2050 BOLTHAULERS_FAST=1 BK_NO_HUD=1
  [ "${1:-}" = --shots-only ] && exit 0 # (the frames only, on a GPU lane; compose them where ImageMagick is)
fi
convert -size 2600x700 xc:none -font "$FONT" -pointsize 300 -gravity center \
  -fill "#1a1208" -stroke "#1a1208" -strokewidth 34 -annotate +12+16 "BOLT HAULERS" \
  -fill "#5a3a12" -stroke "#5a3a12" -strokewidth 26 -annotate +0+0 "BOLT HAULERS" \
  -fill "#e8a33a" -stroke "#e8a33a" -strokewidth 6 -annotate +0+0 "BOLT HAULERS" \
  -fill "#ffe2a0" -stroke none -annotate +0-4 "BOLT HAULERS" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait over the middle hull and the yard, the name across the top
convert "$OUT/key-1.png" -resize 3840x2160! -crop 1440x2160+1200+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$COVER_NAME" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the right-hand hull, close
convert "$OUT/key-1.png" -resize 3840x2160! -crop 940x940+2690+1010 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-1.png" -resize 1920x1080! -quality 90 "$ROOT/docs/screenshots/bolthaulers.jpg"
ls -la "$ART"
