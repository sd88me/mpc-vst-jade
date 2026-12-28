#!/usr/bin/env bash
# Offline test for the host-rate bridge (#1: exports and project previews at another rate came out sharp). No ROMs, no SDK.
# Must print OK.
set -euo pipefail
cd "$(dirname "$0")/.."
T=build/ratetest; mkdir -p "$T"
L=src/gearmulator/3rdparty/libresample
S="-fsanitize=address,undefined -fno-sanitize-recover=undefined -O1 -g"
for f in "$L"/src/resample.c "$L"/src/resamplesubs.c "$L"/src/filterkit.c; do
  cc $S -w -I"$L/include" -I"$L/src" -c "$f" -o "$T/$(basename "$f" .c).o"
done
g++ $S -std=c++17 -Isrc -Isrc/gearmulator/3rdparty -o "$T/ratetest" tests/rate_test.cpp "$T"/*.o -lm
"$T/ratetest"
