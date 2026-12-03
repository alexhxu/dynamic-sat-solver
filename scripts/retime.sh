#!/usr/bin/env bash
# PHASE 2 of benchmark selection: the numbers you actually report.
#
# Run this ALONE on a quiet GHC machine (check with `make quiet` first). One
# instance at a time, pinned to a single core, repeated, median reported.
#
#   scripts/retime.sh <solver> <reps> <list-file>
# where <list-file> has one CNF path per line (see scripts/in-band.sh).
set -u
SOLVER=$1; REPS=$2; LIST=$3
PIN=""; command -v taskset >/dev/null && PIN="taskset -c 3"   # no-op off Linux

# Competition archives often ship .cnf.gz; MiniSat reads plain and gzip (not xz).
read_cnf() {
  if [ "${1%.gz}" != "$1" ]; then gzip -dc "$1"; else cat "$1"; fi
}

printf 'instance\tstatus\tvars\tclauses\tcpu_min\tcpu_median\tcpu_max\tparse_sec\thost\n'
while IFS= read -r cnf; do
  [ -n "$cnf" ] || continue
  [ -f "$cnf" ] || { echo "missing: $cnf" >&2; continue; }

  hdr=$(read_cnf "$cnf" | grep -m1 '^p cnf')
  vars=$(awk '{print $3}' <<<"$hdr"); cls=$(awk '{print $4}' <<<"$hdr")

  times=(); status=UNKNOWN; parse=""
  for ((r = 0; r < REPS; r++)); do
    out=$($PIN "$SOLVER" -cpu-lim=600 "$cnf" 2>&1); rc=$?
    case $rc in 10) status=SAT ;; 20) status=UNSAT ;; 0) status=TIMEOUT ;; esac
    times+=( "$(grep 'CPU time' <<<"$out" | awk '{print $4}')" )
    # MiniSat's CPU time INCLUDES parsing; dssolver's wall_seconds does not.
    # Record parse time so the two baselines can be compared fairly.
    parse=$(grep 'Parse time' <<<"$out" | awk '{print $4}')
  done

  sorted=$(printf '%s\n' "${times[@]}" | sort -g)
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$(basename "$cnf")" "$status" "$vars" "$cls" \
    "$(head -1 <<<"$sorted")" \
    "$(sed -n "$(( (REPS + 1) / 2 ))p" <<<"$sorted")" \
    "$(tail -1 <<<"$sorted")" "${parse:-NA}" "$(hostname -s)"
done < "$LIST"
