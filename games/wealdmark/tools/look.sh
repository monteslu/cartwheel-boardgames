#!/usr/bin/env bash
# Frames of a Wealdmark cart through romdev to look at while working (under a GPU lane):
#   games/wealdmark/tools/look.sh <app> <out dir> <frame,frame,...> [--gl] [--size WxH] [KEY=VALUE ...]
# Each frame is its own load stepped to that frame in one step (scripts/romdev-shot.mjs).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
app=$1; out=$2; frames=$3; shift 3
mkdir -p "$ROOT/$out"
for f in ${frames//,/ }; do
  node "$ROOT/scripts/romdev-shot.mjs" "$ROOT/build/cart-wgpu/carts/$app.wasc" "$f" "$ROOT/$out/$app-$f.png" "$@"
done
