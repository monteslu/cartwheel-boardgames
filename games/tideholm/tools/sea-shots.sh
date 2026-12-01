#!/usr/bin/env bash
# Frames of each sea map through romdev on GL and WebGPU (the self-playing cart, four CPUs), into out/sea-shots, to look
# at: games/tideholm/tools/sea-shots.sh (a GPU job: run it on the GPU pool). MAPS, BACKENDS, F (frames), SEED, SIZE.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/sea-shots"; mkdir -p "$OUT"
AUTO="$ROOT/build/cart-wgpu/carts/tideholm_auto.wasc"
F=${F:-1500}
for m in ${MAPS:-outer cross saltwaste scattered}; do
  for b in ${BACKENDS:-gl webgpu}; do
    g=""; [ "$b" = gl ] && g="--gl"
    for f in $F; do
      node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" $f "$OUT/$m-$b-$f.png" --size ${SIZE:-1920x1080} $g TIDEHOLM_SEATS=c1:c2:c0:c1 TIDEHOLM_MAP=$m TIDEHOLM_SEED=${SEED:-5} || echo "SHOT FAILED $m $b $f"
    done
  done
done
ls -la "$OUT"
