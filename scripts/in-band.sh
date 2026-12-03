#!/usr/bin/env bash
# Pick the instances worth re-timing: solved (not timed out), and roughly inside
# the target band. The band is widened on both sides because phase-1 times are
# noisy -- phase 2 decides what is really in range.
#
#   scripts/in-band.sh <triage.tsv> <cnf-dir> [lo-sec] [hi-sec]
set -euo pipefail
TSV=$1; DIR=$2; LO=${3:-10}; HI=${4:-180}

awk -F'\t' -v dir="$DIR" -v lo="$LO" -v hi="$HI" '
  NR > 1 && ($2 == "SAT" || $2 == "UNSAT") && $3 >= lo/3 && $3 <= hi*1.5 {
    print dir "/" $1
  }' "$TSV"
