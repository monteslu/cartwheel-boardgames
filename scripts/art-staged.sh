#!/usr/bin/env bash
# The launcher art a game stages in 3D (its art tool renders the frames with the cover switch BK_COVER, bk_shell.h:
# a close camera on one hero piece, the HUD off, depth of field), composed here with ImageMagick:
#   cover.jpg       1200x1800: a portrait cut of the staged frame around x = COVER_CX (0..1 of its width), the
#                   game's name across it (scripts/cover-name.sh, COVER_NAME_AT=bottom for the foot)
#   background.jpg  1920x1080: the wide staged frame (the staged frame when none is given), darkened a little
#   title.jpg       1920x1080: the wide staged frame, darker, a band and the logo across the middle
#   icon.png        512x512: a square cut of the icon frame (ICON_CX, ICON_CY its centre, 0..1; ICON_S its side as a
#                   share of the frame's height)
#
#   scripts/art-staged.sh <art dir> <logo.png> <staged frame.png> <icon frame.png> [wide staged frame.png]
set -euo pipefail
ART="$1"; LOGO="$2"; KEY="$3"; ICON="$4"; WIDE="${5:-$3}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
read -r W H < <(identify -format '%w %h\n' "$KEY")
CW=$((H * 2 / 3)); CX=$(awk -v w="$W" -v c="${COVER_CX:-0.5}" -v cw="$CW" 'BEGIN { x = int(w * c - cw / 2); if (x < 0) x = 0; if (x > w - cw) x = w - cw; print x }')
convert "$KEY" -crop "${CW}x${H}+${CX}+0" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$LOGO" "${COVER_NAME_AT:-top}"
convert "$WIDE" -resize 1920x1080! -brightness-contrast -18x-5 -quality 90 "$ART/background.jpg"
convert "$WIDE" -resize 1920x1080! -brightness-contrast -28x-5 -fill "rgba(0,0,0,0.5)" -draw "rectangle 0,380 1920,700" \
  \( "$LOGO" -resize 1400x300 \) -gravity center -composite -quality 92 "$ART/title.jpg"
read -r IW IH < <(identify -format '%w %h\n' "$ICON")
read -r S X Y < <(awk -v w="$IW" -v h="$IH" -v cx="${ICON_CX:-0.5}" -v cy="${ICON_CY:-0.5}" -v s="${ICON_S:-0.9}" 'BEGIN {
  n = int(h * s); x = int(w * cx - n / 2); y = int(h * cy - n / 2); if (x < 0) x = 0; if (y < 0) y = 0
  if (x > w - n) x = w - n; if (y > h - n) y = h - n; print n, x, y }')
convert "$ICON" -crop "${S}x${S}+${X}+${Y}" +repage -resize 512x512! "$ART/icon.png"
