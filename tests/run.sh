#!/usr/bin/env bash
# Offline x86 test (no device): the native front end + the real engine and voice, driven by tests/host_test.cpp under
# ASan/UBSan, then its two-thread part under ThreadSanitizer. Must print OK twice.
# AC_NAME_ / AC_UID_HEX: the build's name and uid, to test a beta ("Acid-303 2 Beta" / 41333042).
set -euo pipefail
cd "$(dirname "$0")/.."
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk}"
python3 tools/gen_params.py >/dev/null
T=build/test; mkdir -p "$T"
DEFS=(-DAC_TEST)
if [ -n "${AC_UID_HEX:-}" ]; then
  DEFS+=(-DAC_UID="$(echo "$AC_UID_HEX" | sed -E "s/(..)(..)(..)(..)/0x\1,0x\2,0x\3,0x\4/")" -DAC_EXPECT_UID="0x$AC_UID_HEX"
         -DAC_NAME="\"$AC_NAME_\"" -DAC_EXPECT_NAME="\"$AC_NAME_\"")
fi
SRC=(src/Acid303Plugin.cpp src/lemus_voice.cpp src/lemus_oversampler.cpp tests/host_test.cpp)
FLAGS=(-std=c++17 -g -pthread -Wall -Wextra "${DEFS[@]}" -I"$SDK/framework" -Isrc -Isrc/lemus)
g++ "${FLAGS[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -o "$T/host_test" "${SRC[@]}" -lm
rm -f "$T/acid303-presets.dat"
ASAN_OPTIONS=detect_leaks=1 "$T/host_test" tests/data all "$T"
g++ "${FLAGS[@]}" -O1 -fsanitize=thread -o "$T/host_test_tsan" "${SRC[@]}" -lm
TSAN_OPTIONS=halt_on_error=1 "$T/host_test_tsan" tests/data threads "$T"
rm -f "$T/acid303-presets.dat"
