#!/usr/bin/env bash
# Tideholm's launcher art (art/), from the game's own frames: the self-playing cart (computer seats settling the island)
# through romdev (scripts/romdev-shot.mjs, under the GPU lock), then cropped and composed with ImageMagick. The logo is the
# name in Marcellus (tools/fonts, SIL OFL; not in the cart).
#   games/tideholm/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh tideholm tideholm_auto) and a romdev server (ROMDEV_URL, else 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/tideholm"; ART="$ROOT/games/tideholm/art"; FONT="$ROOT/games/tideholm/tools/fonts/Marcellus-Regular.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/tideholm_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/tideholm.wasc"
SEATS="TIDEHOLM_SEATS=c1:c2:c0:c1 TIDEHOLM_MAP=wild"
SEED=TIDEHOLM_SEED=${ART_SEED:-5}
mkdir -p "$OUT" "$ART"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  s "$AUTO" ${F0:-400} "$OUT/play-0.png" $SEATS $SEED
  s "$AUTO" ${F1:-1300} "$OUT/play-1.png" $SEATS $SEED
  s "$AUTO" ${F2:-700} "$OUT/play-2.png" $SEATS $SEED
  s "$AUTO" ${F3:-3100} "$OUT/play-3.png" $SEATS $SEED
  s "$AUTO" ${F4:-1000} "$OUT/play-4.png" TIDEHOLM_SEATS=c1:c2:c0:c1 TIDEHOLM_MAP=classic TIDEHOLM_SEED=11
  s "$AUTO" ${F5:-1800} "$OUT/play-5.png" TIDEHOLM_SEATS=c1:c2:c0:c1 TIDEHOLM_MAP=cross $SEED
  s "$AUTO" ${FK:-1300} "$OUT/key-0.png" --size 3840x2160 $SEATS $SEED BK_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" tideholm-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Marcellus, sea-foam white on a deep sea edge with a soft shadow, on transparency
NAME="TIDEHOLM"
convert -size 3600x700 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#061018" -stroke "#061018" -strokewidth 40 -annotate +12+18 "$NAME" \
  -fill "#0f2c3c" -stroke "#0f2c3c" -strokewidth 36 -annotate +0+0 "$NAME" \
  -fill "#3a9fb4" -stroke "#3a9fb4" -strokewidth 12 -annotate +0+0 "$NAME" \
  -fill "#f3f0e2" -stroke "#f3f0e2" -strokewidth 2 -annotate +0+0 "$NAME" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3 4 5; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait of the island's middle, the name across the top over the sea beyond it, clear of the lands
convert "$OUT/key-0.png" -crop ${COVER_W:-1240}x${COVER_H:-1860}+${COVER_X:-1260}+${COVER_Y:-60} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
# the background: the table, darkened; the title: the same with the name over a band
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,760 1920,1000" \
  \( "$ART/logo.png" -resize 1300x \) -gravity south -geometry +0+110 -composite -quality 92 "$ART/title.jpg"
# the icon: a close square of hamlets and paths on the land
convert "$OUT/key-0.png" -crop ${ICON_S:-760}x${ICON_S:-760}+${ICON_X:-1600}+${ICON_Y:-700} +repage -resize 512x512! "$ART/icon.png"
# the README screenshot: a mid-game frame with its HUD, on a sea map (ships between the islands)
mkdir -p "$ROOT/docs/screenshots"
convert "$OUT/play-5.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/tideholm.jpg"
ls -la "$ART"
