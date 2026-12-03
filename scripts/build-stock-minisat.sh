#!/usr/bin/env bash
# Build the stock MiniSat baseline binary (./minisat).
#
# This builds minisat/core/Main.cc -- the CORE solver, no preprocessing. That
# matters: minisat/simp/Main.cc runs SatELite variable elimination first and can
# change runtimes by an order of magnitude. Our dssolver uses Minisat::Solver,
# the core engine, so the core binary is the only honest baseline.
set -euo pipefail
cd "$(dirname "$0")/.."

CXX=${CXX:-g++}
"$CXX" -std=c++17 -O2 -w -Wno-reserved-user-defined-literal \
  -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS -Ithird_party/minisat \
  third_party/minisat/minisat/utils/Options.cc \
  third_party/minisat/minisat/utils/System.cc \
  third_party/minisat/minisat/core/Solver.cc \
  third_party/minisat/minisat/core/Main.cc \
  -lz -o minisat
echo "built ./minisat  ($("$CXX" --version | head -1))"
