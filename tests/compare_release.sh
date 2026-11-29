#!/usr/bin/env bash
# The port against the released 1.0.2 binary, same CPU, same input (tests/render_host.c), under Docker's ARM
# emulation. Run ./build.sh first (and tests/make_legacy_chunks.sh once: it fetches the release). The printed times are
# emulated render times: only a rough check for a gross slowdown, not a CPU figure.
set -euo pipefail
cd "$(dirname "$0")/.."
R="$PWD/build/release-1.0.2"
NEW="$PWD/build/folder/sd88me - VST - Acid-303/VST"
[ -f "$R/armv7/acid303.so" ] && [ -f "$R/aarch64/acid303.so" ] || tests/make_legacy_chunks.sh
[ -f "$NEW/acid303-arm64.so" ] || { echo "run ./build.sh first" >&2; exit 1; }
status=0
run() {   # <cpu> <docker platform> <image> <new .so>
  local W="$PWD/build/compare/$1"
  rm -rf "${W:?}"; mkdir -p "$W/released" "$W/port"
  cp "$R/$1/acid303.so" "$W/released.so"; cp "$NEW/$4" "$W/port.so"
  echo "== $1"
  docker run --rm --platform "$2" -u "$(id -u):$(id -g)" -v "$PWD/tests":/src:ro -v "$W":/w "$3" sh -ec '
    gcc -O1 -Wall -Wextra -o /w/render_host /src/render_host.c -ldl -lm
    /w/render_host /w/released.so /w/released > /w/released.time
    /w/render_host /w/port.so /w/port > /w/port.time'
  python3 tests/compare_release.py "$W/released" "$W/port" || status=1
  awk 'NR==FNR {a+=$3; next} {b+=$3} END {printf "  emulated render time: released %.1f s, port %.1f s (%.2f x)\n", a, b, b/a}' \
      "$W/released.time" "$W/port.time"
}
run armv7 linux/arm/v7 arm32v7/gcc:11-bullseye acid303-arm32.so
run aarch64 linux/arm64 arm64v8/gcc:12-bookworm acid303-arm64.so
exit $status
