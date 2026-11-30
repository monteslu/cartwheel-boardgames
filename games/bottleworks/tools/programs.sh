#!/bin/sh
# Bottleworks' program table (programs/bottleworks.txt): survey both apps natively and as carts, with a person's seat
# (its ghosts and hint rings) and without. Run under the GPU lock after a build.
set -e
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
export CW_PROJECT_ROOT="$ROOT"
T="$ROOT/deps/cartwheel-sdk/linux-x64/tools/programs.mjs"
node "$T" bottleworks bottleworks_auto --build "$ROOT/build/native" --frames 1200 --scenes BOTTLEWORKS_SEATS=p:c1
node "$T" --carts bottleworks bottleworks_auto --build "$ROOT/build/native" --frames 1200 --scenes BOTTLEWORKS_SEATS=p:c1
