#!/usr/bin/env bash
# The release zips, from the release build (./build.sh: build/folder/"sd88me - VST - Acid-303", identity Acid-303 / A303):
#   dist/Acid-303-<ver>-mpc-armv7.zip, dist/Acid-303-<ver>-mpc-aarch64.zip   one per CPU, made by mpc-vst-plugins' release.py
#   dist/Acid-303-<ver>-mpc-sdk.zip                                          one folder for both CPUs (its sdk_zip.py)
# As 1.x, the .so is acid303.so at the folder root, so the installer upgrades a 1.x install in place and 1.x preset files
# stay valid. acid303-presets.dat (the user's presets) is user data, kept on upgrade. Presets/*.xpl are the factory presets
# as MPC preset files; they name acid303.so, so the one-folder zip (whose .so files are named per CPU) leaves them out and
# has the PRESET menu only.
# MPC_VST: an mpc-vst-plugins checkout with tools/release.py, sdk_zip.py, xpl.py and catalog_check.py.
# BENCH: optionally a tools/bench.sh -j result from a Gen1 device, for the armv7 zip.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
MPC_VST="${MPC_VST:-$HOME/mpc-vst-plugins}"
[ -f "$MPC_VST/tools/release.py" ] || { echo "need mpc-vst-plugins with tools/release.py (MPC_VST)" >&2; exit 1; }
export MPC_VST_TOOLS="$MPC_VST/tools"
DIR="sd88me - VST - Acid-303"
SRC="$here/build/folder/$DIR"
VER=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["version"])' "$here/plugin.json")
python3 -c 'import json,sys; m=json.load(open(sys.argv[1])); sys.exit(0 if m["uid"]=="A303" and m["name"]=="Acid-303" else "not the release identity: run ./build.sh")' "$SRC/plugin.json"
python3 "$here/tools/check_identity.py"
[ -f "$here/build/native/acid303.so" ] || { echo "run ./build.sh test first" >&2; exit 1; }
out="$here/dist"; rm -rf "${out:?}"; mkdir -p "$out"
for pair in armv7:arm32 aarch64:arm64; do
  IFS=: read -r cpu so <<<"$pair"
  [ -f "$SRC/VST/acid303-$so.so" ] || { echo "missing $SRC/VST/acid303-$so.so: run ./build.sh" >&2; exit 1; }
  st="$here/build/catalog/$cpu"; rm -rf "${st:?}"; mkdir -p "$st/$DIR/legal"
  cp -r "$SRC/Plugin Skins" "$SRC/version.xml" "$st/$DIR/"
  cp "$here/LICENSE" "$here/THIRD-PARTY-NOTICES.txt" "$here/README.md" "$st/$DIR/legal/"
  python3 "$here/tools/preset_files.py" "$st/$DIR"
  python3 - "$SRC/plugin.json" "$st/$DIR/plugin.json" "$cpu" <<'PY'
import json, sys
m = json.load(open(sys.argv[1]))
m.pop("file32", None); m.pop("file64", None)
m["file32" if sys.argv[3] == "armv7" else "file64"] = "acid303.so"
json.dump(m, open(sys.argv[2], "w"), indent=2)
PY
  cp "$SRC/VST/acid303-$so.so" "$st/acid303.so"
  printf '<PLUGIN name="Acid-303" descriptiveName="Acid-303" format="VST" category="Synth" manufacturer="sd88me" version="%s" file="acid303.so" uid="41333033" isInstrument="1" fileTime="0" infoUpdateTime="0" numInputs="0" numOutputs="2" isShell="0"/>\n' "$VER" > "$st/entry.xml"
  bench=(); if [ "$cpu" = armv7 ] && [ -n "${BENCH:-}" ]; then bench=(--bench "$BENCH"); fi
  python3 "$MPC_VST/tools/release.py" --so "$st/acid303.so" --skin "$st/$DIR" --entry "$st/entry.xml" --version "$VER" "${bench[@]}" \
    --user-data acid303-presets.dat --user-data acid303-skin.txt --repo sd88me/mpc-vst-acid303 --license AGPL-3.0-only --id acid-303 \
    --about "A circuit-modelled TB-303 bass synth with switchable Devil Fish mods (voice from Lemus), a distortion and presets." \
    -o "$st/dist" >/dev/null
  z=$(ls "$st/dist"/*.zip); cp "$z" "$out/Acid-303-$VER-mpc-$cpu.zip"
  python3 "$MPC_VST/tools/catalog_check.py" "$out/Acid-303-$VER-mpc-$cpu.zip" --catalog --expect-id acid-303 --expect-repo sd88me/mpc-vst-acid303 --require-portable
done
python3 "$here/tests/check_preset_files.py" "$here/build/native/acid303.so" "$here/build/catalog/aarch64/$DIR"
sdk="$out/Acid-303-$VER-mpc-sdk.zip"
python3 "$MPC_VST/tools/sdk_zip.py" "$sdk" "$out/Acid-303-$VER-mpc-armv7.zip" "$out/Acid-303-$VER-mpc-aarch64.zip"
python3 - "$sdk" <<'PY'
import os, sys, zipfile
src = sys.argv[1]
with zipfile.ZipFile(src) as a, zipfile.ZipFile(src + ".tmp", "w", zipfile.ZIP_DEFLATED) as b:
    for i in a.infolist():
        if "/Presets/" not in i.filename:
            b.writestr(i, a.read(i))
os.replace(src + ".tmp", src)
PY
(cd "$out" && sha256sum Acid-303-"$VER"-mpc-*.zip > SHA256SUMS)
ls -l "$out"
