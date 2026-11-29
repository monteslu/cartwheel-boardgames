#!/usr/bin/env bash
# Saltmark's launcher art (art/) and the README's screenshot, from the game's own frames: the self-playing cart (three
# or four computer seats) and a person's turn through romdev (scripts/romdev-shot.mjs, under the GPU lock), then cropped
# and composed with ImageMagick. The logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/saltmark/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh saltmark saltmark_auto) and the romdev server on 127.0.0.1:7331 (ROMDEV_URL).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/saltmark"; ART="$ROOT/games/saltmark/art"; FONT="$ROOT/games/saltmark/tools/fonts/Cinzel.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/saltmark_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/saltmark.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  s "$AUTO" ${F1:-950} "$OUT/play-1.png" SALTMARK_SEED=5
  s "$AUTO" ${F2:-1350} "$OUT/play-2.png" SALTMARK_SEED=9 SALTMARK_SEATS=c1,c2,c0,c1
  s "$GAME" ${F3:-420} "$OUT/play-3.png" SALTMARK_SEED=3 SALTMARK_SEATS=c1,p SALTMARK_HELP=0
  s "$AUTO" ${F4:-1320} "$OUT/play-4.png" SALTMARK_SEED=5 SALTMARK_SEATS=c2,c0
  s "$AUTO" ${FK:-1250} "$OUT/key-0.png" --size 3840x2160 SALTMARK_SEED=9 SALTMARK_SEATS=c1,c2,c0,c1 BK_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" saltmark-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Cinzel, sea-chart ink and wax red on parchment light, on transparency
convert -size 3400x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 18 \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +10+16 "SALTMARK" \
  -fill "#3a2414" -stroke "#3a2414" -strokewidth 46 -annotate +0+0 "SALTMARK" \
  -fill "#b0302a" -stroke "#b0302a" -strokewidth 16 -annotate +0+0 "SALTMARK" \
  -fill "#f6e8c4" -stroke "#f6e8c4" -strokewidth 3 -annotate +0+0 "SALTMARK" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of the Baltic in play, the name across the top
convert "$OUT/key-0.png" -crop ${COVER_W:-900}x${COVER_H:-1350}+${COVER_X:-1450}+${COVER_Y:-330} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -8x-5 -fill "rgba(0,0,0,0.45)" -draw "rectangle 0,400 1920,680" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a town with traders and offices, close
convert "$OUT/key-0.png" -crop ${ICON_S:-620}x${ICON_S:-620}+${ICON_X:-1934}+${ICON_Y:-878} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/saltmark.jpg"
ls -la "$ART"
