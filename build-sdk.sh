#!/usr/bin/env bash
# Build Jade into build/sdk/"sd88me - VST - Jade"/ (arm64, MPC Gen2), with gcc in Docker as the other gearmulator ports.
#   ./build-sdk.sh          the plugin folder (plugin.json, version.xml, Plugin Skins, VST/jade-arm64.so, jade-roms/)
#   ./build-sdk.sh beta     "Jade Beta" (uid JadB) with your ROMs inside, for a device test. Never a release.
#   ./build-sdk.sh test     tests/run.sh (ASan/UBSan, your firmware)
# MPC_SDK: the plugin builder checkout. JADE_ROMS: your ROM folder (default ~/roms/jd990).
set -euo pipefail
cd "$(dirname "$0")"
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk}"
[ -f "$SDK/framework/mpc_plugin.h" ] || SDK="$HOME/mpc-vst-plugins/vendor/mpc-plugin-builder-sdk"
[ -f "$SDK/framework/mpc_plugin.h" ] || { echo "need the plugin builder (MPC_SDK)" >&2; exit 1; }
python3 tools/gen_params.py
if [ "${1:-}" = test ]; then exec env MPC_SDK="$SDK" tests/run.sh; fi

NAME="Jade"; UIDS=Jade; SLUG=jade; B=build/a64
if [ "${1:-}" = beta ]; then NAME="Jade Beta"; UIDS=JadB; SLUG=jadebeta; B=build/a64-beta; fi
FOLDER="build/sdk/sd88me - VST - $NAME"
IMAGE=jade-a64-builder
docker image inspect $IMAGE >/dev/null 2>&1 || docker build -q -t $IMAGE -f scripts/Dockerfile scripts
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/b -v "$SDK":/sdk:ro -w /b $IMAGE bash -euc "
  cmake -S . -B $B -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-toolchain.cmake -DMPC_SDK=/sdk -DJADE_NAME='$NAME' -DJADE_UID=$UIDS >/dev/null
  cmake --build $B --target jade_plugin
  aarch64-linux-gnu-strip -s $B/jade.so"

rm -rf "$FOLDER"; mkdir -p "$FOLDER/VST" "$FOLDER/Plugin Skins" "$FOLDER/jade-roms/roms" "$FOLDER/jade-roms/banks"
cp "$B/jade.so" "$FOLDER/VST/$SLUG-arm64.so"
cp LICENSE.md "$FOLDER/"
python3 - "$NAME" "$SLUG" "$UIDS" "$FOLDER" <<'PY'
import json, sys
name, slug, uid, folder = sys.argv[1:]
m = json.load(open("plugin.json"))
m.update(name=name, uid=uid, file64="VST/%s-arm64.so" % slug)
json.dump(m, open(folder + "/plugin.json", "w"), indent=2)
open(folder + "/version.xml", "w").write('<?xml version="1.0" encoding="utf-8"?>\n<plugincontent version="1.0">\n    <version>%s.0</version>\n    <uiversion>0.1.0.0</uiversion>\n</plugincontent>\n' % m["version"])
PY
# a beta for the device carries your ROMs (the update replaces the whole folder)
if [ "$SLUG" = jadebeta ] && [ -d "${JADE_ROMS:-$HOME/roms/jd990}" ]; then
  R="${JADE_ROMS:-$HOME/roms/jd990}"
  find "$R" -maxdepth 1 -type f ! -name '*:*' -exec cp {} "$FOLDER/jade-roms/roms/" \;
  [ -d "$R/expansions" ] && find "$R/expansions" -type f ! -name '*:*' -exec cp {} "$FOLDER/jade-roms/roms/" \;
  [ -d "$R/banks" ] && find "$R/banks" -type f ! -name '*:*' -exec cp {} "$FOLDER/jade-roms/banks/" \;
fi
if [ -f tools/make_tui.py ]; then python3 tools/make_tui.py && cp -r skins/. "$FOLDER/Plugin Skins/"; fi
python3 "$SDK/tools/validate.py" "$FOLDER" || true
echo "built: $FOLDER"
