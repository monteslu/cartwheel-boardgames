#!/usr/bin/env bash
# Kitamae's launcher art (art/) and the README's screenshot, from the game's own frames: the self-playing cart (three
# or four computer seats) and a person's turn through romdev (scripts/romdev-shot.mjs, under the GPU lock), then cropped
# and composed with ImageMagick. The logo is the name in Oswald (tools/fonts, SIL OFL; not in the cart).
#   games/kitamae/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh kitamae kitamae_auto) and a romdev server (ROMDEV_URL, else 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/kitamae"; ART="$ROOT/games/kitamae/art"; FONT="$ROOT/games/kitamae/tools/fonts/Oswald-VF.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/kitamae_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/kitamae.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  s "$AUTO" ${F1:-800} "$OUT/play-1.png" KITAMAE_SEED=5
  s "$AUTO" ${F2:-1400} "$OUT/play-2.png" KITAMAE_SEED=5 KITAMAE_SEATS=c1,c2,c0,c1
  s "$GAME" ${F3:-420} "$OUT/play-3.png" KITAMAE_SEED=3 KITAMAE_SEATS=p,c1 KITAMAE_HELP=0
  s "$AUTO" ${F4:-900} "$OUT/play-4.png" KITAMAE_SEED=5 KITAMAE_SEATS=c2,c0
  s "$AUTO" ${FK:-1400} "$OUT/key-0.png" --size 3840x2160 KITAMAE_SEED=5 KITAMAE_SEATS=c1,c2,c0,c1 BK_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" kitamae-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Oswald, sumi ink with a vermilion stroke, on transparency
convert -size 3400x900 xc:none -font "$FONT" -pointsize 640 -gravity center -kerning 30 \
  -fill "#0c0a08" -stroke "#0c0a08" -strokewidth 44 -annotate +12+18 "KITAMAE" \
  -fill "#2a1c14" -stroke "#2a1c14" -strokewidth 48 -annotate +0+0 "KITAMAE" \
  -fill "#c8402c" -stroke "#c8402c" -strokewidth 18 -annotate +0+0 "KITAMAE" \
  -fill "#f6ead0" -stroke "#f6ead0" -strokewidth 2 -annotate +0+0 "KITAMAE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of the Inland Sea in play from the table's far edge, the name across the top over the wood and
# the open sea, clear of the towns and travellers
convert "$OUT/key-0.png" -crop ${COVER_W:-1000}x${COVER_H:-1500}+${COVER_X:-1560}+${COVER_Y:-0} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -8x-5 -fill "rgba(0,0,0,0.45)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: Osaka's castle with travellers and houses round it, close
convert "$OUT/key-0.png" -crop ${ICON_S:-640}x${ICON_S:-640}+${ICON_X:-1700}+${ICON_Y:-460} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/kitamae.jpg"
ls -la "$ART"
