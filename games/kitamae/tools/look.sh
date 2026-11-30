#!/usr/bin/env bash
# Frames to look at while working on Kitamae: each argument is one scripts/romdev-shot.mjs call (cart, frames, out png,
# options), run in turn on one romdev host at a time. Run it under the GPU lock.
#   games/kitamae/tools/look.sh "build/cart-wgpu/carts/kitamae_auto.wasc 400 out/kitamae-shots/a.png KITAMAE_SEED=5" ...
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
mkdir -p "$ROOT/out/kitamae-shots"
cd "$ROOT"
for spec in "$@"; do eval "node scripts/romdev-shot.mjs $spec"; done
