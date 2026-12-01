#!/usr/bin/env bash
# Worsted's launcher art (art/) and the README's screenshot, from the game's own frames: the self-playing cart (two,
# three or four computer seats) and a person's turn through romdev (scripts/romdev-shot.mjs, under the GPU lock), then
# cropped and composed with ImageMagick. The logo is the name in Alfa Slab One (tools/fonts, SIL OFL; not in the cart).
#   games/worsted/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh worsted worsted_auto) and the romdev server on 127.0.0.1:7331 (ROMDEV_URL).
# GPU_SUITE names the command that holds the GPU for the shots (default: the engine's with-gpu-suite.mjs).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/worsted"; ART="$ROOT/games/worsted/art"; FONT="$ROOT/games/worsted/tools/fonts/AlfaSlabOne-Regular.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/worsted_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/worsted.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  s "$AUTO" ${F1:-330} "$OUT/play-1.png" WORSTED_SEED=5
  s "$AUTO" ${F2:-760} "$OUT/play-2.png" WORSTED_SEED=9 WORSTED_SEATS=c1,c2,c0,c1
  # (BK_TIP_POINTER rests a mouse on the bare table right of the hand, so no tooltip covers the ringed spaces)
  s "$GAME" ${F3:-150} "$OUT/play-3.png" WORSTED_SEED=9 WORSTED_SEATS=p,c1,c2 WORSTED_HELP=0 BK_TIP_POINTER=0.93,0.8
  s "$AUTO" ${F4:-700} "$OUT/play-4.png" WORSTED_SEED=5 WORSTED_SEATS=c2,c0
  s "$AUTO" ${FK:-780} "$OUT/key-0.png" --size 3840x2160 WORSTED_SEED=9 WORSTED_SEATS=c1,c2,c0,c1 BK_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  ${GPU_SUITE:-node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs"} worsted-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in a Victorian slab, soot black, brick red and cream, on transparency
convert -size 3400x760 xc:none -font "$FONT" -pointsize 500 -gravity center -kerning 12 \
  -fill "#120c08" -stroke "#120c08" -strokewidth 40 -annotate +10+16 "WORSTED" \
  -fill "#2a1a10" -stroke "#2a1a10" -strokewidth 46 -annotate +0+0 "WORSTED" \
  -fill "#a8422c" -stroke "#a8422c" -strokewidth 16 -annotate +0+0 "WORSTED" \
  -fill "#f4e6c2" -stroke "#f4e6c2" -strokewidth 3 -annotate +0+0 "WORSTED" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of the mill towns in play, the name across the top over the table above the map, clear of the
# buildings and trains
convert "$OUT/key-0.png" -crop ${COVER_W:-1000}x${COVER_H:-1500}+${COVER_X:-1350}+${COVER_Y:-20} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -8x-5 -fill "rgba(0,0,0,0.45)" -draw "rectangle 0,400 1920,680" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a town's mills and their smoke, close
convert "$OUT/key-0.png" -crop ${ICON_S:-640}x${ICON_S:-640}+${ICON_X:-1900}+${ICON_Y:-500} +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/worsted.jpg"
ls -la "$ART"
