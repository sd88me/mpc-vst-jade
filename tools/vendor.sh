#!/usr/bin/env bash
# Copy the JD-990 subset of gearmulator into src/gearmulator and its panel art / parameter map into skin/upstream.
# Usage: tools/vendor.sh <gearmulator checkout (with the dsp56300 and mc68k submodules)>
set -euo pipefail
U="$(cd "$1" && pwd)/source"
cd "$(dirname "$0")/.."
D=src/gearmulator
rm -rf "${D:?}"
copy() { mkdir -p "$D/$(dirname "$2")"; cp -r "$U/$1" "$D/$2"; }
for p in framework/baseLib framework/synthLib framework/hardwareLib 3rdparty/libresample 3rdparty/jdtools \
         cpu/common cpu/h8500 cpu/mc68k ronaldo/common ronaldo/jade/jadeLib ronaldo/custom_chips/csp \
         ronaldo/custom_chips/ep ronaldo/custom_chips/tvf ronaldo/custom_chips/jitHost.h \
         ronaldo/custom_chips/jitCompileWorker.h ronaldo/custom_chips/pcmInterpolation.h; do copy "$p" "$p"; done
for p in asmjit dsp56kBase vtuneSdk; do copy "cpu/dsp56300/source/$p" "cpu/dsp56300/$p"; done
cp "$U/../LICENSE.md" "$D/LICENSE.md"
find "$D" -name .git -prune -exec rm -rf {} +
rm -rf skin/upstream; mkdir -p skin/upstream
cp -r "$U/ronaldo/jade/jadeJucePlugin/skins/." skin/upstream/
cp "$U/ronaldo/jade/jadeJucePlugin/parameterDescriptions_jade.json" "$U/ronaldo/jade/jadeJucePlugin/jade_init_patch.syx" skin/upstream/
du -sh "$D" skin/upstream
