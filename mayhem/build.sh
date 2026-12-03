#!/usr/bin/env bash
#
# mayhem/build.sh — webots fuzz harnesses + known-answer self-test.
#
# Builds, from this tree (no network):
#   * libController (src/controller/c/*.c, the C controller library) as a static archive,
#     instrumented with $SANITIZER_FLAGS — the .motion reader lives there;
#   * the simulator's WbIniParser.cpp and WbWaveFile.cpp (src/webots) against apt's Qt6Core,
#     instrumented the same way;
#   * three libFuzzer targets + their -standalone reproducers in /mayhem/mayhem/out;
#   * mayhem/build/plain/selftest with the project's normal flags (run by test.sh).
# stb (a git submodule upstream; libController's g_image.c includes it) comes from the image:
# /opt/toolchains/deps/stb-7ee7f4b/src, pinned to the submodule commit.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${STB_DIR:=/opt/toolchains/deps/stb-7ee7f4b/src}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
[ -f "$STB_DIR/stb_image.h" ] || { echo "stb not found at $STB_DIR" >&2; exit 1; }

B="$SRC/mayhem/build"      # gitignored by upstream's `build` rule
OUT="$SRC/mayhem/out"
mkdir -p "$B/fuzz" "$B/plain" "$OUT"

VERSION="$(cat resources/version.txt)"
CTRL_DEFS=(-DLIBCONTROLLER_VERSION="\"$VERSION\"" -Iinclude/controller/c -Iinclude -isystem "$STB_DIR")
QT_CFLAGS="$(pkg-config --cflags Qt6Core) -fPIC"
QT_LIBS="$(pkg-config --libs Qt6Core)"
SIM_INC=(-Isrc/webots/core -Isrc/webots/sound)
CTRL_LIBS=(-lm -lpthread -ldl -lrt)

# build_variant <dir> <cflags...>: libController.a + the two simulator objects
build_variant() {
  local dir="$1"; shift
  local flags=("$@")
  mkdir -p "$dir/ctrl"
  local objs=()
  local -a pids=()
  for c in src/controller/c/*.c; do
    o="$dir/ctrl/$(basename "${c%.c}").o"
    objs+=("$o")
    $CC "${flags[@]}" -std=gnu99 -fPIC -w "${CTRL_DEFS[@]}" -c "$c" -o "$o" &
    pids+=($!)
    if [ "${#pids[@]}" -ge "$MAYHEM_JOBS" ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
  done
  for p in "${pids[@]}"; do wait "$p"; done
  rm -f "$dir/libController.a"
  ${AR:-llvm-ar} rcs "$dir/libController.a" "${objs[@]}"
  # shellcheck disable=SC2086
  $CXX "${flags[@]}" -std=c++17 $QT_CFLAGS "${SIM_INC[@]}" -c src/webots/core/WbIniParser.cpp -o "$dir/WbIniParser.o"
  # shellcheck disable=SC2086
  $CXX "${flags[@]}" -std=c++17 $QT_CFLAGS "${SIM_INC[@]}" -c src/webots/sound/WbWaveFile.cpp -o "$dir/WbWaveFile.o"
  # shellcheck disable=SC2086
  $CXX "${flags[@]}" -std=c++17 $QT_CFLAGS "${SIM_INC[@]}" -c mayhem/harnesses/WbStandardPaths_stub.cpp -o "$dir/WbStandardPaths_stub.o"
}

# 1) sanitized + instrumented project code
# shellcheck disable=SC2086
read -r -a FUZZ_FLAGS <<< "$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
build_variant "$B/fuzz" "${FUZZ_FLAGS[@]}"
F="$B/fuzz"

# shellcheck disable=SC2086
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$F/lsan_off.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$F/standalone_main.o"

# 2) harnesses: libFuzzer binary + standalone reproducer
# shellcheck disable=SC2086
{
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -Iinclude/controller/c -c mayhem/harnesses/motion_fuzzer.c -o "$F/motion_fuzzer.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $QT_CFLAGS "${SIM_INC[@]}" -c mayhem/harnesses/iniparser_fuzzer.cpp -o "$F/iniparser_fuzzer.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $QT_CFLAGS "${SIM_INC[@]}" -c mayhem/harnesses/wavefile_fuzzer.cpp -o "$F/wavefile_fuzzer.o"

for mode in fuzz standalone; do
  if [ "$mode" = fuzz ]; then drv="$LIB_FUZZING_ENGINE"; sfx=""; else drv="$F/standalone_main.o"; sfx="-standalone"; fi
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $drv "$F/motion_fuzzer.o" "$F/libController.a" "$F/lsan_off.o" \
      "${CTRL_LIBS[@]}" -o "$OUT/motion_fuzzer$sfx"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $drv "$F/iniparser_fuzzer.o" "$F/WbIniParser.o" "$F/lsan_off.o" \
      $QT_LIBS -o "$OUT/iniparser_fuzzer$sfx"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $drv "$F/wavefile_fuzzer.o" "$F/WbWaveFile.o" "$F/WbStandardPaths_stub.o" \
      "$F/lsan_off.o" $QT_LIBS -o "$OUT/wavefile_fuzzer$sfx"
done
}

# 3) known-answer self-test, normal flags
P="$B/plain"
# shellcheck disable=SC2086
read -r -a PLAIN_FLAGS <<< "-O2 $COVERAGE_FLAGS"
build_variant "$P" "${PLAIN_FLAGS[@]}"
# shellcheck disable=SC2086
$CXX -O2 $COVERAGE_FLAGS -std=c++17 $QT_CFLAGS "${SIM_INC[@]}" -Iinclude/controller/c \
    mayhem/harnesses/selftest.cpp "$P/WbIniParser.o" "$P/WbWaveFile.o" "$P/WbStandardPaths_stub.o" \
    "$P/libController.a" "${CTRL_LIBS[@]}" $QT_LIBS -o "$P/selftest"

ls -l "$OUT"
