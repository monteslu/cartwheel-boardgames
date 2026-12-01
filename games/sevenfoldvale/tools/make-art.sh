#!/usr/bin/env bash
# Sevenfold Vale's launcher art (art/), from the game's own frames: the self-playing cart (computer seats in the
# valley) through romdev (scripts/romdev-shot.mjs, under the GPU lock), then cropped and composed with ImageMagick.
# The logo is the name in Marcellus (tools/fonts, SIL OFL; not in the cart).
#   games/sevenfoldvale/tools/make-art.sh [--shots-only | --compose-only]
# Needs the cart built (scripts/build.sh sevenfoldvale_auto) and a romdev server (ROMDEV_URL, else 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/sevenfoldvale"; ART="$ROOT/games/sevenfoldvale/art"; FONT="$ROOT/games/sevenfoldvale/tools/fonts/Marcellus-Regular.ttf"
CART="$ROOT/build/cart-wgpu/carts/sevenfoldvale_auto.wasc"
SEATS=SEVENFOLDVALE_SEATS=c1:c2:c0:c1
SEED=SEVENFOLDVALE_SEED=${ART_SEED:-5}
mkdir -p "$OUT" "$ART"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"; }
  s ${F0:-120} "$OUT/play-0.png" $SEATS $SEED
  s ${F1:-430} "$OUT/play-1.png" $SEATS $SEED
  s ${F2:-780} "$OUT/play-2.png" $SEATS $SEED
  s ${F3:-300} "$OUT/play-3.png" SEVENFOLDVALE_SEATS=c2:c1 SEVENFOLDVALE_SEED=9
  s ${FK:-800} "$OUT/key-0.png" --size 3840x2160 $SEATS $SEED SEVENFOLDVALE_CLEAN=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sevenfoldvale-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Marcellus, pale gold on a deep earth edge with a soft shadow, on transparency
NAME="SEVENFOLD VALE"
convert -size 3600x700 xc:none -font "$FONT" -pointsize 340 -gravity center \
  -fill "#0e0a06" -stroke "#0e0a06" -strokewidth 40 -annotate +12+18 "$NAME" \
  -fill "#2b2014" -stroke "#2b2014" -strokewidth 36 -annotate +0+0 "$NAME" \
  -fill "#7aa04a" -stroke "#7aa04a" -strokewidth 12 -annotate +0+0 "$NAME" \
  -fill "#f7ecc8" -stroke "#f7ecc8" -strokewidth 2 -annotate +0+0 "$NAME" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait of the valley's middle, the name across the foot on the board's rim and the table (across the
# top it covered the power cards and the first row of cottages)
convert "$OUT/key-0.png" -crop ${COVER_W:-1060}x${COVER_H:-1590}+${COVER_X:-560}+${COVER_Y:-420} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png" bottom
# the background: the table, darkened; the title: the same with the name over a band
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,390 1920,690" \
  \( "$ART/logo.png" -resize 1600x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a close square of buildings on reshaped land
convert "$OUT/key-0.png" -crop ${ICON_S:-600}x${ICON_S:-600}+${ICON_X:-670}+${ICON_Y:-960} +repage -resize 512x512! "$ART/icon.png"
# the README screenshot: a mid-game frame with its HUD
mkdir -p "$ROOT/docs/screenshots"
convert "$OUT/play-1.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/sevenfoldvale.jpg"
ls -la "$ART"
