#!/usr/bin/env bash
#
# mayhem/build.sh — builds the fuzz harnesses (sanitized) and the functional self-test (normal flags).
# The parsers fuzzed here (request JSON, audio-io, safetensors, mp3enc) are header-only or need only
# vendored yyjson, so the ggml submodule is not needed (and nothing is fetched).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
OUT=/mayhem
INC="-I$SRC/src -I$SRC -I$SRC/vendor/yyjson -I$SRC/vendor/minimp3"
CXXSTD="-std=c++17 -O1"
B="$SRC/build/mayhem"
mkdir -p "$B"
# SanCov on every fuzzed TU: $SANITIZER_FLAGS carries no coverage flags and $LIB_FUZZING_ENGINE only
# applies at link, so without this the harness TUs (which #include the header-only parsers) and the
# project objects record 0 edges in Mayhem. Unconditional, also when SANITIZER_FLAGS is empty.
FUZZ_COV="-fsanitize=fuzzer-no-link"

# project objects, sanitized: yyjson (C) and request.cpp
$CC $SANITIZER_FLAGS $FUZZ_COV $DEBUG_FLAGS -O1 -c vendor/yyjson/yyjson.c -o "$B/yyjson.o"
$CXX $SANITIZER_FLAGS $FUZZ_COV $DEBUG_FLAGS $CXXSTD $INC -c src/request.cpp -o "$B/request.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$B/lsan_off.o"
$CC  $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"

# ggml-base (GGUF reader + tensor metadata), from the pinned ggml submodule commit cached in the image
# (the submodule is empty in the checkout). gguf.cpp is fuzzed, so it gets the fuzz flags; built out of
# tree under $B, never in the read-only deps dir.
: "${GGML_SRC:=/opt/toolchains/deps/ggml-9b044a1/src}"
GG="$B/ggml"; mkdir -p "$GG/gen"
sed -e 's/@GGML_VERSION@/1.2.0/; s/@GGML_BUILD_COMMIT@/9b044a1/; s/@GGML_VERSION_MAJOR@/1/; s/@GGML_VERSION_MINOR@/2/; s/@GGML_VERSION_PATCH@/0/' \
  "$GGML_SRC/src/ggml-version.h.in" > "$GG/gen/ggml-version.h.tmp"
cmp -s "$GG/gen/ggml-version.h.tmp" "$GG/gen/ggml-version.h" || mv "$GG/gen/ggml-version.h.tmp" "$GG/gen/ggml-version.h"
rm -f "$GG/gen/ggml-version.h.tmp"
GGINC="-I$GGML_SRC/include -I$GGML_SRC/src -I$GG/gen -D_GNU_SOURCE -D_XOPEN_SOURCE=600"
GGOBJS=()
for f in ggml.c ggml-alloc.c ggml-quants.c; do
  $CC $SANITIZER_FLAGS $FUZZ_COV $DEBUG_FLAGS -O1 -std=gnu11 $GGINC -c "$GGML_SRC/src/$f" -o "$GG/$f.o"
  GGOBJS+=("$GG/$f.o")
done
for f in ggml.cpp ggml-backend.cpp ggml-backend-meta.cpp ggml-opt.cpp ggml-threading.cpp gguf.cpp; do
  $CXX $SANITIZER_FLAGS $FUZZ_COV $DEBUG_FLAGS -O1 -std=c++17 $GGINC -c "$GGML_SRC/src/$f" -o "$GG/$f.o"
  GGOBJS+=("$GG/$f.o")
done
INC="$INC -I$GGML_SRC/include"

build_harness() {  # <name> <extra objects...>
  local n="$1"; shift
  $CXX $SANITIZER_FLAGS $FUZZ_COV $DEBUG_FLAGS $CXXSTD $INC -c "mayhem/$n/$n.cpp" -o "$B/$n.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$B/$n.o" "$@" "$B/lsan_off.o" -pthread -o "$OUT/$n"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$B/$n.o" "$B/standalone_main.o" "$@" "$B/lsan_off.o" $FUZZ_COV -pthread -o "$OUT/$n-standalone"
}
build_harness fuzz_request "$B/request.o" "$B/yyjson.o"
build_harness fuzz_audio_read
build_harness fuzz_safetensors
build_harness fuzz_mp3enc
build_harness fuzz_prompt
build_harness fuzz_gguf "${GGOBJS[@]}"

# functional test suite, project's NORMAL flags (no sanitizers)
$CC -O2 -c vendor/yyjson/yyjson.c -o "$B/yyjson_n.o"
$CXX -O2 $COVERAGE_FLAGS $CXXSTD $INC mayhem/selftest.cpp src/request.cpp "$B/yyjson_n.o" -pthread -o "$OUT/mayhem-selftest"
