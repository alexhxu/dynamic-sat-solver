#!/usr/bin/env bash
# Build on this Mac WITHOUT cmake, for syntax checking only. Do not benchmark
# with this -- benchmark on GHC.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build-local

FLAGS=(-std=c++17 -O2 -w -Wno-reserved-user-defined-literal
       -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS
       -Ithird_party/minisat -Isrc)
MINISAT=(third_party/minisat/minisat/utils/Options.cc
         third_party/minisat/minisat/utils/System.cc
         third_party/minisat/minisat/core/Solver.cc
         third_party/minisat/minisat/simp/SimpSolver.cc)
CORE=(src/Clause.cpp src/Cube.cpp src/Worker.cpp src/Master.cpp src/Metrics.cpp)

clang++ "${FLAGS[@]}" "${MINISAT[@]}" "${CORE[@]}" src/main.cpp -lz -o build-local/dssolver
clang++ "${FLAGS[@]}" "${MINISAT[@]}" "${CORE[@]}" tests/test_interrupt.cpp -lz -o build-local/test_interrupt
echo "built build-local/dssolver and build-local/test_interrupt"
