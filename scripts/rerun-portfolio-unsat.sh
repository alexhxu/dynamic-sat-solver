#!/usr/bin/env bash
# Rerun the portfolio runs on the UNSAT formulas after the portfolio fix
# (UNSAT now stops at the first worker that proves it).
#
#   scripts/rerun-portfolio-unsat.sh <cnf-dir> [sweep.csv]
#
# Backs up the sweep CSV, drops its portfolio rows for the UNSAT formulas
# (countbitsrotate016 and schup-l2s-abp4-1-k31, 24 rows), and calls
# scripts/sweep.sh. sweep.sh skips every row that is still present, so it runs
# only the 24 missing portfolio trials (workers 1, 2, 4, 8 x 3 trials x 2
# formulas) and then rewrites the *_median.csv file. Rerunning this script after
# an interruption is safe: it only backs up and trims once.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR=${1:?usage: rerun-portfolio-unsat.sh <cnf-dir> [sweep.csv]}
OUT=${2:-$ROOT/results/sweep.csv}
BACKUP=${OUT%.csv}_before_portfolio_fix.csv

if [ ! -s "$OUT" ]; then
  echo "missing $OUT" >&2
  exit 1
fi

if [ ! -e "$BACKUP" ]; then
  cp "$OUT" "$BACKUP"
  awk -F '\t' 'NR==1 || !($3=="portfolio" && $2=="UNSAT")' "$BACKUP" > "$OUT"
  echo "backed up to $BACKUP"
  echo "removed $(( $(wc -l < "$BACKUP") - $(wc -l < "$OUT") )) portfolio UNSAT rows from $OUT"
else
  echo "backup exists, resuming without trimming again"
fi

exec "$ROOT/scripts/sweep.sh" "$DIR" "$OUT"
