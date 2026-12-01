#!/usr/bin/env bash
# Wealdmark's launcher art (art/), from the game's own frames: the self-playing cart (four computer seats) through
# romdev (scripts/romdev-shot.mjs, on a GPU lane), then cropped and composed with ImageMagick. The logo is the name in
# IM FELL English SC (tools/fonts, SIL OFL; not in the cart).
#   games/wealdmark/tools/make-art.sh [--shots-only | --compose-only]
#   (the shots step: games/wealdmark/tools/make-art.sh --shots-inner, run under a GPU lane with a romdev server)
# Needs the cart built (scripts/build.sh wealdmark_auto).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/wealdmark"; ART="$ROOT/games/wealdmark/art"; FONT="$ROOT/games/wealdmark/tools/fonts/IMFellEnglishSC-Regular.ttf"
CART="$ROOT/build/cart-wgpu/carts/wealdmark_auto.wasc"
mkdir -p "$OUT" "$ART"
if [ "${1:-}" = --shots-inner ]; then
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"; }
  s ${SHOT0:-860} "$OUT/play-0.png" WEALDMARK_SEED=${SEED:-3}
  s ${SHOT1:-1900} "$OUT/play-1.png" WEALDMARK_SEED=${SEED:-3}
  s ${SHOT2:-2700} "$OUT/play-2.png" WEALDMARK_SEED=${SEED:-3}
  s ${SHOT3:-3300} "$OUT/play-3.png" WEALDMARK_SEED=${SEED:-3}
  s ${KEY:-3000} "$OUT/key-0.png" --size 3840x2160 WEALDMARK_SEED=${SEED:-3} BK_NO_HUD=1 # (no HUD: cover, background, title, icon)
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  echo "run the shots on a GPU lane: games/wealdmark/tools/make-art.sh --shots-inner" >&2
  exit 2
fi
# the logo: the name in a fell type, cream on a dark green edge, on transparency
convert -size 3200x760 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#0c1408" -stroke "#0c1408" -strokewidth 36 -annotate +10+16 "Wealdmark" \
  -fill "#2f4a1c" -stroke "#2f4a1c" -strokewidth 22 -annotate +0+0 "Wealdmark" \
  -fill "#f4ead0" -stroke "#f4ead0" -strokewidth 3 -annotate +0+0 "Wealdmark" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
mkdir -p "$ROOT/docs/screenshots"
convert "$OUT/play-2.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/wealdmark.jpg"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait of the landscape below the towns, the name across the top over a row of meadows, clear of the
# wardens
convert "$OUT/key-0.png" -crop ${COVER_W:-900}x${COVER_H:-1350}+${COVER_X:-1140}+${COVER_Y:-800} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -25x-5 -fill "rgba(0,0,0,0.5)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
convert "$OUT/key-0.png" -crop 800x800+${ICON_X:-1520}+${ICON_Y:-680} +repage -resize 512x512! "$ART/icon.png"
ls -la "$ART"
