#!/usr/bin/env bash
# Cupola's launcher art (art/) and README screenshot, from the game's own frames: the carts through romdev
# (scripts/romdev-shot.mjs, under the GPU lock), then cropped and composed with ImageMagick. The logo is the name in
# Oswald (tools/fonts, SIL OFL; not in the cart).
#   games/cupola/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh cupola cupola_auto) and a romdev server (ROMDEV_URL, else 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/cupola"; ART="$ROOT/games/cupola/art"; FONT="$ROOT/games/cupola/tools/fonts/Oswald-VF.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/cupola_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/cupola.wasc"
mkdir -p "$OUT" "$ART"
shots() {
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  # two seats, plain rules: the self-playing cart mid-game
  s "$AUTO" "${F1:-1150}" "$OUT/play-1.png" CUPOLA_SEED="${S1:-2026}"
  # four seats in two teams, with gifts
  s "$GAME" "${F2:-2600}" "$OUT/play-2.png" CUPOLA_SEATS=c2,c1,c2,c1 CUPOLA_GIFTS=1 CUPOLA_SEED="${S2:-31}"
  # three seats, with gifts
  s "$GAME" "${F3:-1900}" "$OUT/play-3.png" CUPOLA_SEATS=c2,c1,c1 CUPOLA_GIFTS=1 CUPOLA_SEED="${S3:-12}"
  # four seats, earlier in the same game
  s "$GAME" "${F4:-2100}" "$OUT/play-4.png" CUPOLA_SEATS=c2,c1,c2,c1 CUPOLA_GIFTS=1 CUPOLA_SEED="${S2:-31}"
  # the key frame: no HUD, 4K (cover, background, title, icon)
  s "$GAME" "${FK:-2600}" "$OUT/key-0.png" --size 3840x2160 BK_NO_HUD=1 CUPOLA_SEATS=c2,c1,c2,c1 CUPOLA_GIFTS=1 CUPOLA_SEED="${S2:-31}"
}
if [ "${1:-}" = --shots-inner ]; then shots; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then shots
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" cupola-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name in Oswald, white with a cobalt edge and a deep shadow, on transparency
convert -size 2600x760 xc:none -font "$FONT" -pointsize 520 -gravity center -kerning 22 \
  -fill "#06142e" -stroke "#06142e" -strokewidth 34 -annotate +10+16 CUPOLA \
  -fill "#1d4fa3" -stroke "#1d4fa3" -strokewidth 40 -annotate +0+0 CUPOLA \
  -fill "#f7f4ec" -stroke "#f7f4ec" -strokewidth 4 -annotate +0+0 CUPOLA \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: a portrait of the terrace's towers under the name
convert "$OUT/key-0.png" -crop 1180x1770+${COVER_X:-1330}+${COVER_Y:-300} +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -18x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -25x-5 -fill "rgba(0,0,0,0.45)" \
  -draw "rectangle 0,380 1920,700" \( "$ART/logo.png" -resize 1300x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a capped tower, close
convert "$OUT/key-0.png" -crop ${ICON_S:-560}x${ICON_S:-560}+${ICON_X:-1640}+${ICON_Y:-640} +repage -resize 512x512! "$ART/icon.png"
# the README screenshot: a mid-game frame with its HUD
mkdir -p "$ROOT/docs/screenshots"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/cupola.jpg"
ls -la "$ART"
