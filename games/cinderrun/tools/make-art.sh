#!/usr/bin/env bash
# Cinder Run's launcher art (games/cinderrun/art/) and the README's screenshot, from the game's own frames: the frames
# come from the real cart through romdev (tests/cinderrun-art.mjs: CPU races stepped to good moments, a person's choice,
# with the HUD for the labelled screenshots and without it for the key art), then ImageMagick crops and composites
# them. The logo is the name in Fira Sans Bold (the engine's UI font family, SIL Open Font Licence): ember orange
# over a charcoal rim.
#   games/cinderrun/tools/make-art.sh [--shots-only | --compose-only]   (the frames and the compositing can run apart)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/cinderrun"; ART="$ROOT/games/cinderrun/art"
FONT="$ROOT/deps/cartwheel-engine/samples/ui_assets/fonts/FiraSans-Bold.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" != --compose-only ]; then
  (cd "$ROOT" && node tests/cinderrun-art.mjs gl)
fi
[ "${1:-}" = --shots-only ] && exit 0
for f in play-1 play-2 play-3 play-4 play-5 key-1 key-2; do [ -f "$OUT/$f.png" ] || { echo "make-art: no $OUT/$f.png (run without --compose-only)" >&2; exit 1; }; done
# the logo: the name, heavy, on transparency (it must read at a launcher grid's size over any picture)
convert -size 3000x760 xc:none -font "$FONT" -pointsize 360 -gravity center \
  -fill "#0b0706" -stroke "#0b0706" -strokewidth 40 -annotate +10+16 "CINDER RUN" \
  -fill "#2a1610" -stroke "#2a1610" -strokewidth 46 -annotate +0+0 "CINDER RUN" \
  -fill "#b8360f" -stroke "#b8360f" -strokewidth 16 -annotate +0+0 "CINDER RUN" \
  \( -size 3000x760 gradient:"#ffd27a-#ff6a1a" \) -compose src-atop -composite \
  -compose over -fill none -stroke "#ffe3a8" -strokewidth 3 -annotate +0+0 "CINDER RUN" \
  -trim +repage -bordercolor none -border 28 "$ART/logo.png"
# the screenshots, with the HUD
for i in 1 2 3 4 5; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; done
# the cover: the blast in the pack, upright 2:3, the name across the top
convert "$OUT/key-1.png" -resize 1920x1080! -gravity center -crop 720x1080+120+0 +repage -resize 800x1200! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-2.png" -resize 1920x1080! -brightness-contrast -22x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-2.png" -resize 1920x1080! -brightness-contrast -8x0 -fill "rgba(0,0,0,0.35)" -draw "rectangle 0,370 1920,710" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the blast close
convert "$OUT/key-1.png" -resize 1920x1080! -gravity center -crop 600x600+120+40 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-1.png" -resize 1920x1080! -quality 90 "$ROOT/docs/screenshots/cinderrun.jpg" # four crews mid-race
ls -la "$ART"
