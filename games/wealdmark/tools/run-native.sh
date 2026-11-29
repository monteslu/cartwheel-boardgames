#!/usr/bin/env bash
# Run a native app of the game headless for N frames and show the end of its log (a check on a GPU lane).
#   games/wealdmark/tools/run-native.sh <app> <frames> [VAR=value ...]
cd "$(dirname "$0")/../../.."; mkdir -p out
app=$1; frames=$2; shift 2
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy timeout ${RUN_TIMEOUT:-240} env CW_FRAMES=$frames "$@" build/native/games/wealdmark/$app > out/run-$app.log 2>&1
echo "exit $?"
grep -v "^\s*$" out/run-$app.log | sort | uniq -c | sort -rn | head -30; tail -5 out/run-$app.log
