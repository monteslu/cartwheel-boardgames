#!/usr/bin/env bash
# Hoardwake's launcher art (art/) and the README's screenshot, from the game's own frames: the dual cart through romdev
# (scripts/romdev-shot.mjs for the self-playing burglars, tools/run-cart.mjs --host romdev for a person's turn, under
# the GPU lock), then cropped and composed with ImageMagick. The logo is the name in Fira Sans Bold (the engine's font,
# OFL), ember orange on a dark rim.
#   games/hoardwake/tools/make-art.sh [--shots-only | --compose-only]
# Needs the carts built (scripts/build.sh hoardwake hoardwake_auto) and a romdev server.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/hoardwake"; ART="$ROOT/games/hoardwake/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
AUTO="$ROOT/build/cart-wgpu/carts/hoardwake_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shots() {
  s() { node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" "$@"; }
  # a person's turn: the card closed, the cursor walked onto a room next to the gate: its ring, the ghost, the tunnel's cost
  printf '%s' '[{"frame":260,"buttons":["south"]},{"frame":263,"buttons":[]},{"frame":330,"buttons":["left"]},{"frame":333,"buttons":[]},{"frame":350,"buttons":["down"]},{"frame":353,"buttons":[]}]' > "$OUT/turn.json"
  CW_PROJECT_ROOT="$ROOT" node "$ROOT/deps/cartwheel-engine/tools/run-cart.mjs" --host romdev --app hoardwake --frames 420 \
    --shot "$OUT/play-0.png" --env '{"HOARDWAKE_SEATS":"p:c1:c1","HOARDWAKE_SEED":"21"}' --gpu webgpu --input "$OUT/turn.json" > /dev/null
  s "${SHOT1:-1300}" "$OUT/play-1.png" HOARDWAKE_SEED=4
  s "${SHOT2:-3700}" "$OUT/play-2.png" HOARDWAKE_SEED=4
  s "${SHOT3:-4400}" "$OUT/play-3.png" HOARDWAKE_SEED=9
  s "${KEY:-3000}" "$OUT/key-0.png" --size 3840x2160 BK_NO_HUD=1 HOARDWAKE_SEED=4
  for f in play-0 play-1 play-2 play-3 key-0; do [ -s "$OUT/$f.png" ] || { echo "make-art: no frame $f" >&2; exit 1; }; done
}
if [ "${1:-}" = --shots-inner ]; then shots; exit 0; fi
if [ "${1:-}" != --compose-only ]; then
  if [ -n "${CW_GPU_SUITE_INNER:-}" ]; then shots
  else node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" hoardwake-art bash "${BASH_SOURCE[0]}" --shots-inner; fi
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name, thick, ember orange over a deep red glow with a dark rim, on transparency
convert -size 3400x720 xc:none -font "$FONT" -pointsize 420 -gravity center \
  -fill "#0e0604" -stroke "#0e0604" -strokewidth 34 -annotate +12+16 "Hoardwake" \
  -fill "#3a0e08" -stroke "#3a0e08" -strokewidth 46 -annotate +0+0 "Hoardwake" \
  -fill "#e8622a" -stroke "#e8622a" -strokewidth 16 -annotate +0+0 "Hoardwake" \
  -fill "#ffe6c0" -stroke "#ffe6c0" -strokewidth 4 -annotate +0+0 "Hoardwake" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait slice of the warren with the dragon beyond it, the name across the foot (across the top it
# covered the dragon)
convert "$OUT/key-0.png" -crop "${COVER_W:-1300}x1950+${COVER_X:-1270}+${COVER_Y:-60}" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png" bottom
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -18x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -28x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the game's own dragon and treasure icons (assets/textures/art.png, cells 22 and 13) over a night glow
ATLAS="$ROOT/games/hoardwake/assets/textures/art.png"
convert -size 512x512 radial-gradient:"#3a3050"-"#08060e" \
  \( "$ATLAS" -crop 256x256+1536+512 +repage -resize 420x420 \) -gravity center -geometry -10-30 -composite \
  \( "$ATLAS" +gravity -crop 256x256+1280+256 +repage -resize 190x190 \) -gravity northwest -geometry +300+290 -composite "$ART/icon.png"
convert "$OUT/play-${README_SHOT:-2}.png" -resize 1920x1080! -quality 88 "$ROOT/docs/screenshots/hoardwake.jpg"
ls -la "$ART"
