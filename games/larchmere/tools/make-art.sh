#!/usr/bin/env bash
# Larchmere's launcher art (art/), from the game's own frames:
# the self-playing cart (four computer seats) through romdev (scripts/romdev-shot.mjs, under the GPU lock), then
# cropped and composed with ImageMagick. The logo is the name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/larchmere/tools/make-art.sh [--shots-only | --compose-only]
# Needs the cart built (scripts/build.sh larchmere_auto) and a romdev server (ROMDEV_URL, default 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/larchmere"; ART="$ROOT/games/larchmere/art"; FONT="$ROOT/games/larchmere/tools/fonts/Cinzel.ttf"
CART="$ROOT/build/cart-wgpu/carts/larchmere_auto.wasc"
mkdir -p "$OUT" "$ART"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"; }
  s ${SHOT0:-1100} "$OUT/play-0.png" LARCHMERE_SEED=1
  s ${SHOT1:-2300} "$OUT/play-1.png" LARCHMERE_SEED=1
  s ${SHOT2:-3400} "$OUT/play-2.png" LARCHMERE_SEED=1
  s ${SHOT3:-4500} "$OUT/play-3.png" LARCHMERE_SEED=1
  s ${KEY:-3900} "$OUT/key-0.png" --size 3840x2160 LARCHMERE_SEED=1 BK_NO_HUD=1 # (no HUD: cover, background, title, icon)
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" larchmere-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Cinzel, warm parchment on a deep lake-blue edge with a soft shadow, on transparency
convert -size 3600x700 xc:none -font "$FONT" -pointsize 420 -gravity center \
  -fill "#0a0d10" -stroke "#0a0d10" -strokewidth 34 -annotate +10+16 "LARCHMERE" \
  -fill "#1d3a52" -stroke "#1d3a52" -strokewidth 44 -annotate +0+0 "LARCHMERE" \
  -fill "#8a5a24" -stroke "#8a5a24" -strokewidth 16 -annotate +0+0 "LARCHMERE" \
  -fill "#f6e2b0" -stroke "#f6e2b0" -strokewidth 4 -annotate +0+0 "LARCHMERE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
# the README screenshot: four estates mid-game
mkdir -p "$ROOT/docs/screenshots"
convert "$OUT/play-2.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/larchmere.jpg"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait of two estates on the left of the table, the name across the top on the felt above them (the
# frame's top rows mirrored above it make the room, so the name stays clear of the first row of tiles)
convert "$OUT/key-0.png" -crop 1533x2160+${COVER_X:-80}+0 +repage \( +clone -crop 1533x140+0+0 +repage -flip \) +swap -append \
  -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
# the background: the table, darkened; the title: the same with the name over a band
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1100x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a close square of built tiles on an estate
convert "$OUT/key-0.png" -crop 640x640+${ICON_X:-560}+${ICON_Y:-240} +repage -resize 512x512! "$ART/icon.png"
ls -la "$ART"
