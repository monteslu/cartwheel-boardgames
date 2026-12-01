#!/usr/bin/env bash
# Atlas March's launcher art (art/) and the README's screenshot, from the game's own frames: the self-playing cart
# (two, three or four computer seats) and a person choosing the goal through romdev (scripts/romdev-shot.mjs, under
# the GPU lock), then cropped and composed with ImageMagick. The logo is the name in Oswald (tools/fonts, SIL OFL; not
# in the cart).
#   games/atlasmarch/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh atlasmarch atlasmarch_auto) and the romdev server on 127.0.0.1:7331 (ROMDEV_URL).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/atlasmarch"; ART="$ROOT/games/atlasmarch/art"; FONT="$ROOT/games/atlasmarch/tools/fonts/Oswald-VF.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/atlasmarch_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/atlasmarch.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  s "$AUTO" ${F1:-3000} "$OUT/play-1.png" ATLASMARCH_SEED=5
  s "$AUTO" ${F2:-700} "$OUT/play-2.png" ATLASMARCH_SEED=9 ATLASMARCH_SEATS=c1,c2,c0,c1 ATLASMARCH_GOAL=1
  s "$GAME" ${F3:-300} "$OUT/play-3.png" ATLASMARCH_SEED=3 ATLASMARCH_SEATS=p,c1,c2 ATLASMARCH_HELP=0
  s "$AUTO" ${F4:-2200} "$OUT/play-4.png" ATLASMARCH_SEED=5 ATLASMARCH_SEATS=c2,c0
  s "$AUTO" ${FK:-3000} "$OUT/key-0.png" --size 3840x2160 ATLASMARCH_SEED=5 BK_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" atlasmarch-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Oswald, parchment gold with a dark ink edge and a crimson rim, on transparency
convert -size 3400x760 xc:none -font "$FONT" -pointsize 500 -gravity center -kerning 14 \
  -fill "#0b0805" -stroke "#0b0805" -strokewidth 36 -annotate +10+16 "ATLAS MARCH" \
  -fill "#1e140c" -stroke "#1e140c" -strokewidth 46 -annotate +0+0 "ATLAS MARCH" \
  -fill "#b02a24" -stroke "#b02a24" -strokewidth 14 -annotate +0+0 "ATLAS MARCH" \
  -fill "#f3dfa8" -stroke "#f3dfa8" -strokewidth 3 -annotate +0+0 "ATLAS MARCH" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of Europe and Africa at war from the map's top edge, the name across the top over the northern
# sea, clear of the armies
convert "$OUT/key-0.png" -crop ${COVER_W:-900}x${COVER_H:-1350}+${COVER_X:-1560}+${COVER_Y:-230} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -8x-5 -fill "rgba(0,0,0,0.45)" -draw "rectangle 0,400 1920,680" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: armies on the map, close
convert "$OUT/key-0.png" -crop ${ICON_S:-560}x${ICON_S:-560}+${ICON_X:-1800}+${ICON_Y:-640} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-1}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/atlasmarch.jpg"
ls -la "$ART"
