#!/usr/bin/env bash
#
# mayhem/build.sh — build JSBSim's fuzz harnesses and the functional-test CLI.
#
#  1. build-fuzz/:  libJSBSim.a + libAeromatic++.a with $SANITIZER_FLAGS $DEBUG_FLAGS and
#                   -fsanitize=fuzzer-no-link (coverage), then each mayhem/harnesses/fuzz_*.cpp
#                   linked twice: /mayhem/<name> (libFuzzer) and /mayhem/<name>-standalone.
#  2. build-tests/: everything upstream's CI builds, with the project's normal flags: the JSBSim CLI,
#                   aeromatic, the CxxTest unit tests and the Cython Python module its Python tests
#                   import. mayhem/test.sh runs them through ctest.
# Both build dirs match upstream's `build*` .gitignore entry. Re-runnable and offline (no fetches).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

COMMON_CMAKE=(-G Ninja -DBUILD_SHARED_LIBS=OFF -DBUILD_PYTHON_MODULE=OFF -DBUILD_DOCS=OFF
              -DBUILD_JULIA_PACKAGE=OFF -DBUILD_MATLAB_SFUNCTION=OFF)

# 1) Sanitized + coverage-instrumented library build.
FUZZ_FLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS"
cmake -S . -B build-fuzz "${COMMON_CMAKE[@]}" -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="$FUZZ_FLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_FLAGS -O1"
cmake --build build-fuzz -j"$MAYHEM_JOBS" --target libJSBSim Aeromatic++

LIBJSBSIM="$(find build-fuzz/src -maxdepth 1 -name 'libJSBSim.a' | head -1)"
LIBAERO=build-fuzz/utils/aeromatic++/libAeromatic++.a
[ -f "$LIBJSBSIM" ] && [ -f "$LIBAERO" ]

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build-fuzz/standalone_main.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build-fuzz/lsan_off.o

HFLAGS=(-std=c++17 -DJSBSIM_STATIC_LINK -Isrc -Ibuild-fuzz/src -Iutils/aeromatic++)
for h in model script engine thruster initfile planet aeromatic; do
  src="mayhem/harnesses/fuzz_$h.cpp"
  lib="$LIBJSBSIM"; [ "$h" = aeromatic ] && lib="$LIBAERO"
  $CXX $FUZZ_FLAGS "${HFLAGS[@]}" -c "$src" -o "build-fuzz/fuzz_$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build-fuzz/fuzz_$h.o" build-fuzz/lsan_off.o \
    "$lib" -lpthread -lm -o "$SRC/fuzz_$h"
  # The standalone reproducer has no libFuzzer runtime, so the SanCov hooks the
  # library was compiled with need their weak no-op definitions: link it with
  # -fsanitize=fuzzer-no-link too (same objects, no fuzzing main).
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link build-fuzz/standalone_main.o \
    "build-fuzz/fuzz_$h.o" build-fuzz/lsan_off.o "$lib" -lpthread -lm -o "$SRC/fuzz_$h-standalone"
done

# 2) Normal-flags build of upstream's test suite (and the CLI tools mayhem/test.sh also checks).
#    The later -DBUILD_PYTHON_MODULE=ON overrides COMMON_CMAKE's OFF; CxxTest is found from apt.
cmake -S . -B build-tests "${COMMON_CMAKE[@]}" -DBUILD_PYTHON_MODULE=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
grep -q '^CXXTEST_FOUND:.*=TRUE' build-tests/CMakeCache.txt || grep -q 'CXXTEST_INCLUDE_DIR:PATH=/' build-tests/CMakeCache.txt \
  || { echo "CxxTest not found: the unit tests would be skipped" >&2; exit 1; }
[ -f build-tests/tests/CTestTestfile.cmake ] \
  || { echo "Python test suite not configured (Cython/Python3 missing)" >&2; exit 1; }
cmake --build build-tests -j"$MAYHEM_JOBS"
