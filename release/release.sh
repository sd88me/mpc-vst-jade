#!/usr/bin/env bash
# The release zips (one per CPU) and the Akai SDK zip, into dist/. MPC_VST: a current checkout of open-mpc/mpc-vst-plugins.
# MPC_SDK: the plugin builder 1.1. No ROMs go in: the script stops if one is found.
set -euo pipefail
cd "$(dirname "$0")/.."
VST="${MPC_VST:-$HOME/mpc-vst-plugins}"
VER="$(python3 -c 'import json; print(json.load(open("plugin.json"))["version"])')"
./build-sdk.sh
F="build/sdk/sd88me - VST - Jade"
if find "$F" -type f \( -iname '*.bin' -o -iname '*.syx' -o -iname '*.mid' \) | grep -q .; then echo "ROM or sound data in the package" >&2; exit 1; fi
rm -rf dist; mkdir -p dist
python3 "$VST/tools/sdk_release.py" "$F" --version "$VER" --id jade --repo sd88me/mpc-vst-jade --license GPL-3.0-only -o dist \
  --requires "Your own JD-990 ROMs (OS 1.05 and three wave ROMs). The 32-bit Gen1/Force build is untested." \
  --user-data jade-roms --user-data jade-favourites.dat --user-files release/user-files.json
python3 "$VST/tools/sdk_zip.py" "dist/Jade-$VER-mpc-sdk.zip" dist/*-mpc-armv7.zip dist/*-mpc-aarch64.zip
for z in dist/*-mpc-armv7.zip dist/*-mpc-aarch64.zip; do python3 "$VST/tools/catalog_check.py" "$z" --catalog; done
(cd dist && sha256sum *.zip)
