#!/usr/bin/env bash
# Tramontane's launcher art (art/), from the game's own frames: the self-playing cart (two computer seats) through
# romdev (scripts/romdev-shot.mjs, under the GPU lock), then cropped and composed with ImageMagick. The logo is the
# name in Cinzel (tools/fonts, SIL OFL; not in the cart).
#   games/tramontane/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh tramontane tramontane_auto) and a romdev server (ROMDEV_URL, else
# 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/tramontane"; ART="$ROOT/games/tramontane/art"; FONT="$ROOT/games/tramontane/tools/fonts/Cinzel.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/tramontane_auto.wasc"
mkdir -p "$OUT" "$ART"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" "$@"; }
  s ${SHOT_A:-230} "$OUT/play-0.png"
  s ${SHOT_B:-440} "$OUT/play-1.png"
  s ${SHOT_C:-510} "$OUT/play-2.png"
  s ${SHOT_D:-650} "$OUT/play-3.png"
  s ${SHOT_KEY:-510} "$OUT/key-0.png" --size 3840x2160 BK_NO_HUD=1 # (no HUD: cover, background, title, icon)
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" tramontane-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Cinzel, parchment white with a deep sea edge and a brass rim, on transparency
convert -size 4200x760 xc:none -font "$FONT" -pointsize 420 -gravity center -kerning 14 \
  -fill "#04121a" -stroke "#04121a" -strokewidth 34 -annotate +10+16 TRAMONTANE \
  -fill "#0f3440" -stroke "#0f3440" -strokewidth 42 -annotate +0+0 TRAMONTANE \
  -fill "#c99a3f" -stroke "#c99a3f" -strokewidth 14 -annotate +0+0 TRAMONTANE \
  -fill "#f4ecd8" -stroke "#f4ecd8" -strokewidth 3 -annotate +0+0 TRAMONTANE \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait of the chart and its fleets, the name across the top
convert "$OUT/key-0.png" -crop ${COVER_W:-1440}x2160+${COVER_X:-1200}+${COVER_Y:-0} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" \
  -draw "rectangle 0,380 1920,700" \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: Crimson's lead boat on its plinth, close
convert "$OUT/key-0.png" -crop ${ICON_S:-440}x${ICON_S:-440}+${ICON_X:-1700}+${ICON_Y:-1500} +repage -resize 512x512! "$ART/icon.png"
# the README screenshot: a mid-game frame with its HUD
mkdir -p "$ROOT/docs/screenshots"
convert "$OUT/play-2.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/tramontane.jpg"
ls -la "$ART"
