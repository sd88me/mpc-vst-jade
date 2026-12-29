#!/usr/bin/env bash
# Real-time check that the plugin does not flood the host with parameter updates (tests/flood_test.cpp, the JV-880 2.0.6 test).
# Must print OK. JADE_ROMS: your ROM folder (default ~/roms/jd990). Without the three wave chips the engine runs silently
# (JADE_SILENT_WAVES) and the sound checks are skipped.
set -euo pipefail
cd "$(dirname "$0")/.."
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk}"
ROMS="${JADE_ROMS:-$HOME/roms/jd990}"
python3 tools/gen_params.py >/dev/null
T=build/flood
S=""
cmake -S . -B $T -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="$S -DJADE_TEST" -DCMAKE_C_FLAGS="$S" \
  -DCMAKE_EXE_LINKER_FLAGS="$S" >/dev/null
cmake --build $T --target jade_engine >/dev/null
g++ -std=c++20 -O1 -g $S -DJADE_TEST -pthread -I"$SDK/framework" -Isrc -Isrc/gearmulator/3rdparty -c src/JadePlugin.cpp -o $T/front.o
g++ -std=c++20 -O1 -g $S -pthread -I"$SDK/framework" -Isrc -c tests/flood_test.cpp -o $T/flood_test.o
libs="$(cd $T && find . -name '*.a' | sed "s|^\.|$T|" | tr '\n' ' ')"
g++ $S -o $T/jadetest $T/flood_test.o $T/front.o -Wl,--start-group $libs -Wl,--end-group -lpthread -ldl -lrt -lm
pf="$(mktemp -d)"; trap 'rm -rf "$pf"' EXIT
mkdir -p "$pf/jade-roms/roms" "$pf/jade-roms/banks"
find "$ROMS" -maxdepth 1 -type f -exec cp {} "$pf/jade-roms/roms/" \;
# one expansion board, when there is one: the card banks, a board refit and their wave names
exp="$(ls "${JADE_EXP:-$ROMS/expansions}"/SR-JV80-04* 2>/dev/null | grep -v ':[^/]*$' | head -1 || true)"
[ -n "$exp" ] && cp "$exp" "$pf/jade-roms/roms/"
# and one disk of the JD-800 library: its patches (a user bank) with the PCM card they play from
for f in "$ROMS/expansions/SO-JD80-01.bin:roms" "$ROMS/banks/sl-jd80-01p.syx:banks"; do
  [ -f "${f%:*}" ] && cp "${f%:*}" "$pf/jade-roms/${f##*:}/"
done
cp plugin.json "$pf/"
MPC_PLUGIN_FOLDER="$pf" JADE_SILENT_WAVES=1 $T/jadetest warm >/dev/null 2>&1 || { echo "the plugin did not come up (ROMs in $ROMS?)" >&2; exit 1; }
MPC_PLUGIN_FOLDER="$pf" JADE_SILENT_WAVES=1 $T/jadetest 2>&1 | grep -E '^(==|  |OK|[0-9]+ FAILED)'
exit "${PIPESTATUS[0]}"
