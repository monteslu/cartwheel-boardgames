#!/usr/bin/env bash
# Ochre Row's launcher art (games/ochrerow/art) and the README's screenshot, from the cart's own frames through romdev
# (tools/shot.mjs, run under the GPU lock), cropped and composed with ImageMagick. The logo is the name set in the
# game's Marcellus, in ochre.
#   games/ochrerow/tools/make-art.sh [--shots-only | --compose-only]     (build the carts first: scripts/build.sh ochrerow ochrerow_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/ochrerow"; ART="$ROOT/games/ochrerow/art"; FONT="$ROOT/games/ochrerow/assets/fonts/Marcellus-Regular.ttf"
CARTS="$ROOT/build/cart-wgpu/carts"; SHOT="node $ROOT/games/ochrerow/tools/shot.mjs"
COVER_NAME="${COVER_NAME:-$ROOT/scripts/cover-name.sh}"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
idle() { echo "[{\"input\":{\"ports\":[{}]},\"frames\":$1}]"; }
press() { echo "{\"input\":{\"ports\":[{\"$1\":true}]},\"frames\":3},{\"input\":{\"ports\":[{}]},\"frames\":${2:-14}}"; }
if [ "${1:-}" != --compose-only ]; then
  # three computer traders mid-game, the table with its HUD
  $SHOT "$CARTS/ochrerow_auto.wasc" "$OUT/play-0.png" OCHREROW_SEED=4 --steps "$(idle 2600)"
  # a person's turn: the refine card chosen, an ochre raised, its ghost in the chest and the words over the rail
  # (BK_TIP_POINTER rests a mouse on the dark corner, so no tooltip covers the chest or the hand)
  $SHOT "$CARTS/ochrerow.wasc" "$OUT/play-1.png" OCHREROW_SEATS=p:c1 OCHREROW_SEED=4 BK_TIP_POINTER=0.01,0.02 \
    --steps "[{\"input\":{\"ports\":[{}]},\"frames\":120},$(press south 40),$(press right),$(press south),$(press south 50)]"
  # a person's turn: the second trade card chosen, an ochre picked to leave on the first, Take card lit
  $SHOT "$CARTS/ochrerow.wasc" "$OUT/play-2.png" OCHREROW_SEATS=p:c1 OCHREROW_SEED=4 BK_TIP_POINTER=0.01,0.02 \
    --steps "[{\"input\":{\"ports\":[{}]},\"frames\":120},$(press south 40),$(press up),$(press right),$(press south),$(press south 50)]"
  # a finished match
  $SHOT "$CARTS/ochrerow.wasc" "$OUT/play-3.png" OCHREROW_SEATS=c1:c0 OCHREROW_ONE_MATCH=1 OCHREROW_FAST=1 --steps "$(idle 12000)" --stop or.finished=1
  # the key frames: the table alone, at 4K
  $SHOT "$CARTS/ochrerow_auto.wasc" "$OUT/key-0.png" --size 3840x2160 BK_NO_HUD=1 OCHREROW_SEED=4 --steps "$(idle 2600)"
  $SHOT "$CARTS/ochrerow_auto.wasc" "$OUT/key-1.png" --size 3840x2160 BK_NO_HUD=1 OCHREROW_SEED=4 --steps "$(idle 900)"
fi
[ "${1:-}" = --shots-only ] && exit 0 # the frames only (a GPU host); compose them where ImageMagick is
convert -size 2600x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#160c04" -stroke "#160c04" -strokewidth 30 -annotate +10+14 "OCHRE ROW" \
  -fill "#3a2108" -stroke "#3a2108" -strokewidth 40 -annotate +0+0 "OCHRE ROW" \
  -fill "#c98a22" -stroke "#c98a22" -strokewidth 16 -annotate +0+0 "OCHRE ROW" \
  -fill "#f7dc9a" -stroke "#f7dc9a" -strokewidth 4 -annotate +0+0 "OCHRE ROW" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a portrait over the commissions and the trade row, the name across the top
convert "$OUT/key-1.png" -resize 3840x2160! -crop 1440x2160+260+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$COVER_NAME" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.6)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the supply bowls' heaps of pigment, close
convert "$OUT/key-1.png" -resize 3840x2160! -crop 900x900+180+1000 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-0.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/ochrerow.jpg"
ls -la "$ART"
