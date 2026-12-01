#!/usr/bin/env bash
# Sunpeak Trail's launcher art (art/) and the README's screenshot, from the game's own frames: the dual cart through
# romdev (scripts/romdev-shot.mjs for the self-playing expeditions, tools/run-cart.mjs --host romdev for a person's
# turn, under the GPU lock), then cropped and composed with ImageMagick. The logo is the name in Fira Sans Bold (the
# engine's font, OFL), warm gold on a dark rim.
#   games/sunpeaktrail/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh sunpeaktrail sunpeaktrail_auto) and the romdev server.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/sunpeaktrail"; ART="$ROOT/games/sunpeaktrail/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/sunpeaktrail_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --shots-inner ]; then # (inside the GPU lock)
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" "$@"; }
  # a person's turn: the card closed, a card picked, its reach lit on the map and the ghost of the move
  printf '%s' '[{"frame":200,"buttons":["south"]},{"frame":203,"buttons":[]},{"frame":240,"buttons":["left"]},{"frame":243,"buttons":[]},{"frame":262,"buttons":["left"]},{"frame":265,"buttons":[]},{"frame":290,"buttons":["south"]},{"frame":293,"buttons":[]}]' > "$OUT/turn.json"
  CW_PROJECT_ROOT="$ROOT" node "$ROOT/deps/cartwheel-engine/tools/run-cart.mjs" --host romdev --app sunpeaktrail --frames 340 \
    --shot "$OUT/play-0.png" --env '{"SUNPEAKTRAIL_SEATS":"p:c1:c1","SUNPEAKTRAIL_ROUTE":"0","SUNPEAKTRAIL_SEED":"21"}' --gpu webgpu --input "$OUT/turn.json" > /dev/null
  s "${SHOT1:-2500}" "$OUT/play-1.png" SUNPEAKTRAIL_SEED=4
  s "${SHOT2:-5300}" "$OUT/play-2.png" SUNPEAKTRAIL_SEED=4
  s "${SHOT3:-1200}" "$OUT/play-3.png" SUNPEAKTRAIL_SEED=8 SUNPEAKTRAIL_ROUTE=1
  s "${KEY:-1800}" "$OUT/key-0.png" --size 3840x2160 BK_NO_HUD=1 SUNPEAKTRAIL_SEED=4
  for f in play-0 play-1 play-2 play-3 key-0; do [ -s "$OUT/$f.png" ] || { echo "make-art: no frame $f" >&2; exit 1; }; done
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sunpeaktrail-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name, thick, warm gold over an amber glow with a dark rim, on transparency
convert -size 3400x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#120a04" -stroke "#120a04" -strokewidth 34 -annotate +12+16 "Sunpeak Trail" \
  -fill "#3a2208" -stroke "#3a2208" -strokewidth 46 -annotate +0+0 "Sunpeak Trail" \
  -fill "#e89a28" -stroke "#e89a28" -strokewidth 16 -annotate +0+0 "Sunpeak Trail" \
  -fill "#fff1c8" -stroke "#fff1c8" -strokewidth 4 -annotate +0+0 "Sunpeak Trail" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait slice of the route, the name across the top
convert "$OUT/key-0.png" -crop "${COVER_W:-1300}x1950+${COVER_X:-700}+${COVER_Y:-100}" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -18x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -28x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: an explorer among the trees, close
convert "$OUT/key-0.png" -crop "${ICON_S:-560}x${ICON_S:-560}+${ICON_X:-1200}+${ICON_Y:-760}" +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-1}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/sunpeaktrail.jpg"
ls -la "$ART"
