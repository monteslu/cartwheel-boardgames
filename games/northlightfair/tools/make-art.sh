#!/usr/bin/env bash
# Northlight Fair's launcher art (games/northlightfair/art) and the README's screenshot, from the cart's own frames
# through romdev (tools/shot.mjs), composed with ImageMagick. The logo is the name set in the game's Oswald.
#   games/northlightfair/tools/make-art.sh [--compose-only | --capture-only]   (build the carts first: scripts/build.sh northlightfair northlightfair_auto)
# Run it where a romdev server has a GPU (ROMDEV_URL or ROMDEV_PORT names it).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
G="$ROOT/games/northlightfair"
OUT="$ROOT/out/art/northlightfair"; ART="$G/art"; FONT="$G/assets/fonts/Oswald-VF.ttf"
CARTS="$ROOT/build/cart-wgpu/carts"; SHOT="node $G/tools/shot.mjs"
COVER_NAME="${COVER_NAME:-$ROOT/scripts/cover-name.sh}"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
press() { echo "{\"input\":{\"ports\":[{\"$1\":true}]},\"frames\":3},{\"input\":{\"ports\":[{}]},\"frames\":$2}"; }
if [ "${1:-}" != --compose-only ]; then
  # three computer traders mid-fair, the table with its HUD; then a season's scoring card
  $SHOT "$CARTS/northlightfair_auto.wasc" "$OUT" NF_SEED=11 'play-0=until:nf.track_n=4&nf.settled=1,20000' 'play-2=until:nf.flow=2&nf.settled=1'
  # a person's sale: one good drawn, the computer's turn, the bell rung, and the person bidding its stone over the row
  $SHOT "$CARTS/northlightfair.wasc" "$OUT" NF_SEATS=p:c1 NF_SEED=3 NF_SKIP_HOWTO=1 NF_FAST=1 \
    "play-1=[{\"input\":{\"ports\":[{}]},\"frames\":60},$(press south 150),$(press south 150),$(press right 30),$(press south 160),$(press left 20),$(press left 40)]"
  # a finished fair
  $SHOT "$CARTS/northlightfair_auto.wasc" "$OUT" NF_SEED=11 NF_ONE_MATCH=1 NF_FAST=1 'play-3=until:nf.flow=3&nf.settled=1'
  # the key frames: the table alone, at 4K
  $SHOT "$CARTS/northlightfair_auto.wasc" "$OUT" --size 3840x2160 BK_NO_HUD=1 NF_ART_CAM=1 NF_SEED=11 'key-0=until:nf.track_n=4&nf.settled=1,40000'
fi
[ "${1:-}" = --capture-only ] && exit 0
convert -size 2600x700 xc:none -font "$FONT" -pointsize 330 -gravity center \
  -fill "#06141a" -stroke "#06141a" -strokewidth 34 -annotate +8+12 "NORTHLIGHT FAIR" \
  -fill "#0d3b3a" -stroke "#0d3b3a" -strokewidth 22 -annotate +0+0 "NORTHLIGHT FAIR" \
  -fill "#5fe0b0" -stroke "#5fe0b0" -strokewidth 8 -annotate +0+0 "NORTHLIGHT FAIR" \
  -fill "#f4f0e2" -stroke none -annotate +0+0 "NORTHLIGHT FAIR" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait over the bid stone, the first goods on the row and the sky board, the name across the top
convert "$OUT/key-0.png" -resize 3840x2160! -crop 1440x2160+${COVER_X:-420}+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$COVER_NAME" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,400 1920,680" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a good on the row, close
convert "$OUT/key-0.png" -resize 3840x2160! -crop 600x600+1300+1020 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-0.png" -resize 1920x1080! -quality 90 "$ROOT/docs/screenshots/northlightfair.jpg"
ls -la "$ART"
