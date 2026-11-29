#!/usr/bin/env bash
# Remakes the old-format test data in tests/data/ with the RELEASED 1.0.2 binaries themselves: downloads the two release
# zips (checked against their SHA-256), runs tests/legacy_dump.c on each .so under Docker (ARM emulation on an x86 PC),
# checks both CPUs agree, and writes the result. Needs gh, Docker with ARM emulation, and python3.
set -euo pipefail
cd "$(dirname "$0")/.."
TAG=acid303-vst-v1.0.2
W="$PWD/build/release-1.0.2"
mkdir -p "$W/zips" tests/data
if [ ! -f "$W/zips/Acid-303-1.0.2-mpc-armv7.zip" ] || [ ! -f "$W/zips/Acid-303-1.0.2-mpc-aarch64.zip" ]; then
  gh release download "$TAG" -R sd88me/mpc-vst-acid303 -p 'Acid-303-1.0.2-mpc-*.zip' --dir "$W/zips" --clobber
fi
(cd "$W/zips" && sha256sum -c - <<'EOF'
bab0ff4d756d3690a0560e84575144c23f260b37b812314b677a71d106e3fc40  Acid-303-1.0.2-mpc-armv7.zip
4b64b868f810b355dd1966143dd771e123d970058347cfedc6036662b469a0c8  Acid-303-1.0.2-mpc-aarch64.zip
EOF
)
run() {   # <cpu> <docker platform> <image>
  rm -rf "${W:?}/$1"; mkdir -p "$W/$1/out"
  python3 -I - "$W/zips/Acid-303-1.0.2-mpc-$1.zip" "$W/$1/acid303.so" <<'PY'
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
name = [n for n in z.namelist() if n.endswith("/acid303.so")]
assert len(name) == 1, name
open(sys.argv[2], "wb").write(z.read(name[0]))
PY
  docker run --rm --platform "$2" -u "$(id -u):$(id -g)" -v "$PWD/tests":/src:ro -v "$W/$1":/w "$3" \
    sh -ec 'gcc -O1 -Wall -Wextra -o /w/legacy_dump /src/legacy_dump.c -ldl && /w/legacy_dump /w/acid303.so /w/out'
}
run armv7 linux/arm/v7 arm32v7/gcc:11-bullseye
run aarch64 linux/arm64 arm64v8/gcc:12-bookworm
diff -r "$W/armv7/out" "$W/aarch64/out" && echo "armv7 and aarch64 releases agree"
cp "$W/armv7/out/"* tests/data/
ls -l tests/data
