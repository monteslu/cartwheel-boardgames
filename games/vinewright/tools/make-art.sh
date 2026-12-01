#!/usr/bin/env bash
# Vinewright's launcher art (art/) and the README's screenshot, from the game's own frames: the self-playing cart and a
# person's turn through romdev (scripts/romdev-shot.mjs, under the GPU lock), then cropped and composed with
# ImageMagick. The logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/vinewright/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh vinewright vinewright_auto) and a romdev server (ROMDEV_URL, default 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/vinewright"; ART="$ROOT/games/vinewright/art"; FONT="$ROOT/games/vinewright/tools/fonts/Cinzel.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/vinewright_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/vinewright.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  s "$AUTO" ${F1:-1150} "$OUT/play-1.png" VINEWRIGHT_SEED=1
  s "$AUTO" ${F2:-3300} "$OUT/play-2.png" VINEWRIGHT_SEED=1
  s "$GAME" ${F3:-520} "$OUT/play-3.png" VINEWRIGHT_SEED=3 VINEWRIGHT_SEATS=p,c1
  s "$AUTO" ${F4:-2600} "$OUT/play-4.png" VINEWRIGHT_SEED=2 VINEWRIGHT_SEATS=c2,c0
  s "$AUTO" ${FK:-3300} "$OUT/key-0.png" --size 3840x2160 VINEWRIGHT_SEED=1 BK_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" vinewright-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Cinzel, wine red and gold leaf on a dark cellar edge, on transparency
convert -size 3800x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 14 \
  -fill "#120808" -stroke "#120808" -strokewidth 40 -annotate +10+16 "VINEWRIGHT" \
  -fill "#2a0e14" -stroke "#2a0e14" -strokewidth 46 -annotate +0+0 "VINEWRIGHT" \
  -fill "#8a1e34" -stroke "#8a1e34" -strokewidth 16 -annotate +0+0 "VINEWRIGHT" \
  -fill "#f3dc9a" -stroke "#f3dc9a" -strokewidth 3 -annotate +0+0 "VINEWRIGHT" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of two estates and the board's edge, the name across the top over the table above the
# estates, clear of the vines
convert "$OUT/key-0.png" -crop ${COVER_W:-1280}x${COVER_H:-1920}+${COVER_X:-60}+${COVER_Y:-0} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -8x-5 -fill "rgba(0,0,0,0.45)" -draw "rectangle 0,400 1920,680" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a field of vines, close
convert "$OUT/key-0.png" -crop ${ICON_S:-640}x${ICON_S:-640}+${ICON_X:-200}+${ICON_Y:-300} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/vinewright.jpg"
ls -la "$ART"
