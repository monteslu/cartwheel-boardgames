#!/usr/bin/env bash
# Lampline's launcher art (art/) and the README's screenshot, from the game's own frames: the dual cart through romdev
# (scripts/romdev-shot.mjs for CPU games, tools/run-cart.mjs --host romdev for a person's turn, under the GPU lock),
# then cropped and composed with ImageMagick. The logo is the name in Fira Sans Bold (the engine's font, OFL), lamp
# gold on a dark rim.
#   games/lampline/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh lampline lampline_auto) and a romdev server (ROMDEV_URL, else 127.0.0.1:7331).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/lampline"; ART="$ROOT/games/lampline/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
GAME="$ROOT/build/cart-wgpu/carts/lampline.wasc"; AUTO="$ROOT/build/cart-wgpu/carts/lampline_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
  # a person's turn on North America: the card closed, the opening tickets kept, then the cursor on the suggested
  # move with its ghost and the line that says what it does
  node -e '
    const a = [];
    for (const f of [200, 260, 320, 380, 440, 500, 560, 620]) a.push({ frame: f, buttons: ["south"] }, { frame: f + 3, buttons: [] });
    require("fs").writeFileSync(process.argv[1], JSON.stringify(a));' "$OUT/turn.json"
  CW_PROJECT_ROOT="$ROOT" node "$ROOT/deps/cartwheel-engine/tools/run-cart.mjs" --host romdev --app lampline --frames "${TURN:-2400}" \
    --shot "$OUT/play-0.png" --env '{"LAMPLINE_SEATS":"p:c1:c1","LAMPLINE_MAP":"1","LAMPLINE_SEED":"21"}' --gpu webgpu --input "$OUT/turn.json" > /dev/null
  s "$GAME" "${SHOT1:-3600}" "$OUT/play-1.png" LAMPLINE_SEATS=c1:c2:c1 LAMPLINE_MAP=2 LAMPLINE_SEED=4 LAMPLINE_FAST=1
  s "$AUTO" "${SHOT2:-6200}" "$OUT/play-2.png"
  s "$GAME" "${SHOT3:-5200}" "$OUT/play-3.png" LAMPLINE_SEATS=c1:c1:c2:c1 LAMPLINE_MAP=5 LAMPLINE_SEED=8 LAMPLINE_FAST=1
  s "$AUTO" "${KEY:-7200}" "$OUT/key-0.png" --size 3840x2160 BK_NO_HUD=1 # (no HUD: cover, background, title, icon)
  for f in play-0 play-1 play-2 play-3 key-0; do [ -s "$OUT/$f.png" ] || { echo "make-art: no frame $f" >&2; exit 1; }; done
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" lampline-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name, thick, lamp gold over a warm glow with a dark rim, on transparency
convert -size 3000x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#1a120a" -stroke "#1a120a" -strokewidth 34 -annotate +12+16 "Lampline" \
  -fill "#3a240e" -stroke "#3a240e" -strokewidth 46 -annotate +0+0 "Lampline" \
  -fill "#e89a2a" -stroke "#e89a2a" -strokewidth 16 -annotate +0+0 "Lampline" \
  -fill "#fff3d0" -stroke "#fff3d0" -strokewidth 4 -annotate +0+0 "Lampline" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait slice of the board where the trains are thickest, the name across the top over the table and
# the map's northern edge, clear of the trains
convert "$OUT/key-0.png" -crop "${COVER_W:-860}x1290+${COVER_X:-1560}+${COVER_Y:-0}" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -15x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -25x-5 -fill "rgba(0,0,0,0.5)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a city with trains running into it, close
convert "$OUT/key-0.png" -crop "${ICON_S:-560}x${ICON_S:-560}+${ICON_X:-1900}+${ICON_Y:-700}" +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/lampline.jpg"
ls -la "$ART"
