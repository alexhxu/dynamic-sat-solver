#!/usr/bin/env bash
# PHASE 1 of benchmark selection: wide, parallel search for instances that stock
# MiniSat can solve at all inside the CPU cap.
#
# The times this prints are NOT trustworthy -- jobs are sharing the machine.
# They are only good enough to tell you which instances are worth re-timing
# properly in phase 2 (scripts/retime.sh).
#
#   scripts/triage.sh <solver> <cnf-dir> <cpu-cap-sec> <parallel-jobs>
set -u
SOLVER=$1; DIR=$2; CAP=${3:-200}; JOBS=${4:-6}

run_one() {
  local cnf=$1 solver=$2 cap=$3 t0 t1 rc status
  t0=$(date +%s.%N)
  "$solver" "-cpu-lim=$cap" "$cnf" >/dev/null 2>&1
  rc=$?
  t1=$(date +%s.%N)
  # MiniSat exit codes: 10 = SAT, 20 = UNSAT, 0 = INDETERMINATE (hit the cap).
  case $rc in 10) status=SAT ;; 20) status=UNSAT ;; 0) status=TIMEOUT ;; *) status=ERROR_$rc ;; esac
  printf '%s\t%s\t%s\n' "$(basename "$cnf")" "$status" \
    "$(awk -v a="$t0" -v b="$t1" 'BEGIN{printf "%.2f", b-a}')"
}
export -f run_one

printf 'instance\tstatus\trough_wall_sec\n'
find "$DIR" -maxdepth 1 \( -name '*.cnf' -o -name '*.cnf.gz' \) -print0 \
  | xargs -0 -P "$JOBS" -I{} bash -c 'run_one "$@"' _ {} "$SOLVER" "$CAP"
