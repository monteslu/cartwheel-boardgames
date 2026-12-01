#!/usr/bin/env bash
# Ashlar's launcher art (art/) and the README's screenshot, from the game's own frames: the self-playing cart (three or
# four computer seats) and a person's pick through romdev (tests/ashlar-art.mjs, under the GPU lock), then cropped and
# composed with ImageMagick. The logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/ashlar/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh ashlar ashlar_auto) and a romdev server (ROMDEV_URL, else 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/ashlar"; ART="$ROOT/games/ashlar/art"; FONT="$ROOT/games/ashlar/tools/fonts/Cinzel.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" != --compose-only ]; then
  (cd "$ROOT" && node tests/ashlar-art.mjs ${ART_GPU:-webgpu})
fi
[ "${1:-}" = --shots-only ] && exit 0
for f in play-1 play-2 play-3 play-4 play-5 key-0; do [ -f "$OUT/$f.png" ] || { echo "make-art: no $OUT/$f.png (run without --compose-only)" >&2; exit 1; }; done
# the logo: the name in Cinzel, cut stone and bronze on transparency
convert -size 3000x760 xc:none -font "$FONT" -pointsize 540 -gravity center -kerning 30 \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +10+16 "ASHLAR" \
  -fill "#3a2a18" -stroke "#3a2a18" -strokewidth 46 -annotate +0+0 "ASHLAR" \
  -fill "#c08a3a" -stroke "#c08a3a" -strokewidth 16 -annotate +0+0 "ASHLAR" \
  -fill "#f4e6c4" -stroke "#f4e6c4" -strokewidth 3 -annotate +0+0 "ASHLAR" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4 5; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a wonder and its city in play, portrait, the name across the top over the table's far edge, clear of the
# wonder
convert "$OUT/key-0.png" -crop ${COVER_W:-1240}x${COVER_H:-1860}+${COVER_X:-60}+${COVER_Y:-0} +repage -resize 1200x1800! -brightness-contrast 10x6 -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -8x-5 -fill "rgba(0,0,0,0.45)" -draw "rectangle 0,400 1920,680" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a wonder, close
convert "$OUT/key-0.png" -crop ${ICON_S:-700}x${ICON_S:-700}+${ICON_X:-200}+${ICON_Y:-300} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/ashlar.jpg"
ls -la "$ART"
